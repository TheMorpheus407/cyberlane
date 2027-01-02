// WebSocket connections (RFC 6455) for both ends, with the behaviour of the `ws` package where the RFC leaves room:
// the close handshake, what is an error and with which close code, ping answered by pong, the close timeout.
#include "net/websocket.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

#include "net/detail.h"
#include "net/stream.h"

namespace cl::net {

namespace detail {

namespace {

constexpr std::string_view GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
constexpr std::size_t MAX_HANDSHAKE_BYTES = 16 * 1024;
/** Above this many unsent bytes a ping gets no pong: a peer that pings and never reads must not fill the memory. RFC 6455
 *  5.5.3 lets an endpoint answer only the latest of several pings; the next ping after the buffer drains is answered. */
constexpr std::size_t MAX_PONG_BACKLOG = 64 * 1024;
/** Pings and pongs one connection may send: this many at once, and this many a second after that. Above it the
 *  connection is closed with 1008. No listener sees the pings, so none can count them; a client that pings to keep its
 *  connection sends one every few seconds. */
constexpr double CONTROL_BURST = 100;
constexpr double CONTROL_PER_SECOND = 10;
constexpr std::size_t PING_PAYLOAD_BYTES = 8;

bool validCloseCode(int code) {
  return (code >= 1000 && code <= 1014 && code != 1004 && code != 1005 && code != 1006) || (code >= 3000 && code <= 4999);
}

class WebSocketImpl : public WebSocket, public Stream {
 public:
  WebSocketImpl(bool server, base::Ref<WebSocketOptions> options)
      : server_(server),
        maxPayload_(options->maxPayload.orElse(DEFAULT_MAX_PAYLOAD)),
        maxBuffered_(options->maxBufferedBytes.orElse(server ? DEFAULT_MAX_BUFFERED : std::numeric_limits<double>::infinity())) {}

  // ---- the two ways a connection starts ----

  /** Server side: the handshake was answered; the socket and what was read after it are handed over. */
  void adopt(Fd fd, std::string leftover, std::string remote) {
    state_ = OPEN;
    remote_ = std::move(remote);
    in_ = std::move(leftover);
    begin(fd, false);
    if (!in_.empty()) setImmediate([keep = base::self(this)] { keep->onInput(); });
  }

  /** Client side. */
  void open(const std::string& url, base::Ref<WebSocketOptions> options) {
    state_ = CONNECTING;
    const auto keep = base::self(this);
    base::Ref<Url> u;
    try {
      u = parseUrl(url);
    } catch (const base::Error& e) {
      failEarly(e.message());
      return;
    }
    if (u->scheme != "ws" && u->scheme != "wss") {
      failEarly("not a WebSocket address: " + url);
      return;
    }
    if (u->secure) {
      failEarly("wss:// needs TLS, which native/net does not have yet");
      return;
    }
    key_ = base64(randomBytes(16));
    std::string request = "GET " + u->path + " HTTP/1.1\r\nHost: " + hostHeader(u) +
                          "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key_ + "\r\nSec-WebSocket-Version: 13\r\n";
    if (options->headers.has()) {
      for (const auto& [name, value] : options->headers->entries()) request += name + ": " + value + "\r\n";
    }
    request += "\r\n";
    request_ = std::move(request);
    const double timeout = options->handshakeTimeout.orElse(DEFAULT_HANDSHAKE_TIMEOUT);
    handshakeTimer_ = setTimeout(
        [keep] {
          if (keep->state_ == CONNECTING) keep->abort("Opening handshake has timed out");
        },
        timeout);
    try {
      std::string address;
      const Fd fd = connectTcp(u->hostname, static_cast<int>(u->port), address);
      remote_ = address;
      begin(fd, true);
    } catch (const base::Error& e) {
      clearTimeout(handshakeTimer_);
      failEarly(e.message());
    }
  }

  // ---- WebSocket ----

  double readyState() override { return state_; }

  void send(const std::string& text) override {
    if (state_ != OPEN) return;
    sendFrame(0x1, text);
  }
  void sendBinary(const std::string& bytes) override {
    if (state_ != OPEN) return;
    sendFrame(0x2, bytes);
  }
  double bufferedAmount() override { return static_cast<double>(buffered()); }
  void ping() override {
    if (state_ != OPEN) return;
    pingPayload_ = randomBytes(PING_PAYLOAD_BYTES);
    sendFrame(0x9, pingPayload_);
  }

  void close(double code, const std::string& reason) override {
    if (state_ == CLOSED) return;
    if (state_ == CONNECTING) {
      abort("WebSocket was closed before the connection was established");
      return;
    }
    if (state_ == CLOSING) {
      if (closeSent_ && (closeReceived_ || receiverFailed_)) endAfterFlush();
      return;
    }
    state_ = CLOSING;
    // Whoever is thrown out for what it sends is not listened to any more.
    if (code == CLOSE_POLICY) receiverFailed_ = true;
    sendClose(static_cast<int>(code), reason);
  }

  void terminate() override {
    if (state_ == CLOSED) return;
    if (state_ == CONNECTING) {
      abort("WebSocket was closed before the connection was established");
      return;
    }
    state_ = CLOSING;
    destroy();
  }

  void onOpen(base::Fn<void()> fn) override { onOpen_ = std::move(fn); }
  void onMessage(base::Fn<void(std::string, bool)> fn) override { onMessage_ = std::move(fn); }
  void onPong(base::Fn<void()> fn) override { onPong_ = std::move(fn); }
  void onClose(base::Fn<void(double, std::string)> fn) override {
    if (const auto pending = pendingClose_.lock()) {
      *pending = std::move(fn);
    } else {
      onClose_ = std::move(fn);
    }
  }
  void onError(base::Fn<void(std::string)> fn) override { onError_ = std::move(fn); }
  std::string remoteAddress() override { return remote_; }

 protected:
  // ---- Stream ----

  void onConnected() override { write(request_); }

  void onConnectFailed(const std::string& why) override {
    clearTimeout(handshakeTimer_);
    emitError(why);
  }

  void onInput() override {
    const auto keep = base::self(this);
    if (state_ == CONNECTING) {
      if (!readHandshake()) return;
    }
    readFrames();
    answerPing();
    // After a broken frame, a policy close or the other side's close frame nothing more is taken: what comes is dropped,
    // and reading goes on until the other side ends.
    if (receiverFailed_ || closeReceived_) {
      in_.clear();
      inPos_ = 0;
    }
  }

  void onEndOfInput(bool /*broken*/) override {
    // Before the handshake was answered this is an error, as in `ws` (Node's "socket hang up").
    if (state_ == CONNECTING) {
      abort("socket hang up");
      return;
    }
    // The other side is gone or ended its side: the connection is over.
    destroy();
  }

  void onClosed() override {
    clearTimeout(closeTimer_);
    clearTimeout(handshakeTimer_);
    state_ = CLOSED;
    const double code = closeReceived_ ? receivedCode_ : CLOSE_ABNORMAL;
    const std::string reason = closeReceived_ ? receivedReason_ : "";
    // The listeners go now: they often hold what holds this socket, and a loop that stops before the close event
    // would leave the two holding each other. The close listener travels with the event, told from the loop, never
    // inside the call that closed (send, close, terminate), as `ws` does; one set or taken away meanwhile replaces it.
    onOpen_ = nullptr;
    onMessage_ = nullptr;
    onPong_ = nullptr;
    onError_ = nullptr;
    const auto pending = base::create<base::Fn<void(double, std::string)>>(std::exchange(onClose_, nullptr));
    pendingClose_ = pending;
    setImmediate([pending, code, reason] {
      const auto fn = std::exchange(*pending, nullptr);
      if (fn) fn(code, reason);
    });
  }

 private:
  // ---- the client's handshake ----

  bool readHandshake() {
    const std::size_t end = in_.find("\r\n\r\n");
    if (end == std::string::npos) {
      if (in_.size() > MAX_HANDSHAKE_BYTES) abort("the server's handshake answer is too long");
      return false;
    }
    const std::string head = in_.substr(0, end);
    in_.erase(0, end + 4);
    clearTimeout(handshakeTimer_);
    const std::size_t lineEnd = head.find("\r\n");
    const std::string status = head.substr(0, lineEnd);
    int code = 0;
    if (status.size() >= 12 && status.compare(0, 5, "HTTP/") == 0) code = std::atoi(status.c_str() + 9);
    base::Record<std::string> headers;
    std::size_t at = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
    while (at < head.size()) {
      std::size_t next = head.find("\r\n", at);
      if (next == std::string::npos) next = head.size();
      const std::string line = head.substr(at, next - at);
      const std::size_t colon = line.find(':');
      if (colon != std::string::npos) headers.set(lower(line.substr(0, colon)), std::string(trim(std::string_view(line).substr(colon + 1))));
      at = next + 2;
    }
    if (code != 101) {
      abort("Unexpected server response: " + std::to_string(code));
      return false;
    }
    if (lower(headers.get("upgrade").orElse("")) != "websocket") {
      abort("Invalid Upgrade header");
      return false;
    }
    if (headers.get("sec-websocket-accept").orElse("") != base64(sha1(key_ + std::string(GUID)))) {
      abort("Invalid Sec-WebSocket-Accept header");
      return false;
    }
    if (headers.has("sec-websocket-extensions")) {
      abort("Server sent a Sec-WebSocket-Extensions header but no extension was requested");
      return false;
    }
    if (headers.has("sec-websocket-protocol")) {
      abort("Server sent a subprotocol but none was requested");
      return false;
    }
    state_ = OPEN;
    const auto fn = onOpen_;
    if (fn) fn();
    return state_ == OPEN || state_ == CLOSING;
  }

  // ---- frames ----

  void readFrames() {
    while (!receiverFailed_ && !closeReceived_ && isOpen()) {
      const std::size_t pos = inPos_;
      const std::size_t avail = in_.size() - pos;
      if (avail < 2) break;
      const auto b0 = static_cast<unsigned char>(in_[pos]);
      const auto b1 = static_cast<unsigned char>(in_[pos + 1]);
      const bool fin = (b0 & 0x80) != 0;
      const int opcode = b0 & 0x0f;
      const bool masked = (b1 & 0x80) != 0;
      std::uint64_t length = b1 & 0x7f;
      std::size_t header = 2;
      if ((b0 & 0x70) != 0) return receiverFail(CLOSE_PROTOCOL_ERROR, "RSV1 must be clear");
      if (server_ && !masked) return receiverFail(CLOSE_PROTOCOL_ERROR, "MASK must be set");
      if (!server_ && masked) return receiverFail(CLOSE_PROTOCOL_ERROR, "MASK must be clear");
      const bool control = opcode >= 0x8;
      if (opcode != 0x0 && opcode != 0x1 && opcode != 0x2 && opcode != 0x8 && opcode != 0x9 && opcode != 0xA) {
        return receiverFail(CLOSE_PROTOCOL_ERROR, "Invalid opcode " + std::to_string(opcode));
      }
      if (control && (!fin || length > 125))
        return receiverFail(CLOSE_PROTOCOL_ERROR, control && !fin ? "FIN must be set" : "invalid payload length " + std::to_string(length));
      if (opcode == 0x0 && fragmentOpcode_ == 0) return receiverFail(CLOSE_PROTOCOL_ERROR, "invalid opcode 0");
      if ((opcode == 0x1 || opcode == 0x2) && fragmentOpcode_ != 0)
        return receiverFail(CLOSE_PROTOCOL_ERROR, "invalid opcode " + std::to_string(opcode));
      if (length == 126) {
        if (avail < 4) break;
        length = (static_cast<std::uint64_t>(static_cast<unsigned char>(in_[pos + 2])) << 8) | static_cast<unsigned char>(in_[pos + 3]);
        header = 4;
      } else if (length == 127) {
        if (avail < 10) break;
        length = 0;
        for (std::size_t i = 0; i < 8; i++) length = (length << 8) | static_cast<unsigned char>(in_[pos + 2 + i]);
        header = 10;
        if (length > 9007199254740991ULL) return receiverFail(CLOSE_TOO_BIG, "Unsupported WebSocket frame: payload length > 2^53 - 1");
      }
      if (!control && static_cast<double>(length) + static_cast<double>(fragment_.size()) > maxPayload_) {
        return receiverFail(CLOSE_TOO_BIG, "Max payload size exceeded");
      }
      if (masked) header += 4;
      if (avail < header + length) break;
      std::string payload = in_.substr(pos + header, static_cast<std::size_t>(length));
      if (masked) {
        const char* mask = in_.data() + pos + header - 4;
        for (std::size_t i = 0; i < payload.size(); i++) payload[i] = static_cast<char>(payload[i] ^ mask[i & 3]);
      }
      // What is taken is passed over before anything is told: a listener may run the loop again, which reads on from
      // inPos_.
      inPos_ = pos + header + static_cast<std::size_t>(length);
      if (control) {
        handleControl(opcode, payload);
        continue;
      }
      if (opcode != 0x0) fragmentOpcode_ = opcode;
      fragment_ += payload;
      if (!fin) continue;
      const bool binary = fragmentOpcode_ == 0x2;
      std::string message = std::move(fragment_);
      fragment_.clear();
      fragmentOpcode_ = 0;
      if (!binary && !validUtf8(message)) return receiverFail(CLOSE_INVALID_DATA, "Invalid UTF-8 sequence");
      if (state_ != OPEN && state_ != CLOSING) break;
      const auto fn = onMessage_;
      if (fn) fn(std::move(message), binary);
    }
    // The frames taken leave the buffer in one go, so that many small frames cost no more than one large one.
    in_.erase(0, inPos_);
    inPos_ = 0;
  }

  void handleControl(int opcode, const std::string& payload) {
    if (opcode != 0x8 && !takeControlToken()) return receiverFail(CLOSE_POLICY, "Too many control frames");
    if (opcode == 0x9) {
      pongDue_ = true;
      pongPayload_ = payload;
      return;
    }
    if (opcode == 0xA) {
      if (pingPayload_.empty() || payload != pingPayload_) return;
      pingPayload_.clear();
      const auto fn = onPong_;
      if (fn) fn();
      return;
    }
    // A close frame.
    int code = static_cast<int>(CLOSE_NO_STATUS);
    std::string reason;
    if (payload.size() == 1) return receiverFail(CLOSE_PROTOCOL_ERROR, "invalid payload length 1");
    if (payload.size() >= 2) {
      code = (static_cast<unsigned char>(payload[0]) << 8) | static_cast<unsigned char>(payload[1]);
      if (!validCloseCode(code)) return receiverFail(CLOSE_PROTOCOL_ERROR, "invalid status code " + std::to_string(code));
      reason = payload.substr(2);
      if (!validUtf8(reason)) return receiverFail(CLOSE_INVALID_DATA, "invalid UTF-8 sequence");
    }
    closeReceived_ = true;
    receivedCode_ = code;
    receivedReason_ = reason;
    if (closeSent_) {
      endAfterFlush();
      return;
    }
    state_ = CLOSING;
    sendClose(code == static_cast<int>(CLOSE_NO_STATUS) ? -1 : code, reason);
  }

  /** One pong for all pings of a read, to the latest of them (RFC 6455 5.5.3), however many there were. */
  void answerPing() {
    if (!pongDue_) return;
    pongDue_ = false;
    if (state_ == OPEN && buffered() <= MAX_PONG_BACKLOG) sendFrame(0xA, pongPayload_);
  }

  bool takeControlToken() {
    const double at = now();
    controlTokens_ = std::min(CONTROL_BURST, controlTokens_ + (at - controlRefilledAt_) / 1000 * CONTROL_PER_SECOND);
    controlRefilledAt_ = at;
    if (controlTokens_ < 1) return false;
    controlTokens_ -= 1;
    return true;
  }

  /** A broken frame: tell the listener, send a close frame with the code and take no more frames (as `ws`). */
  void receiverFail(double code, const std::string& message) {
    receiverFailed_ = true;
    if (state_ == OPEN) {
      state_ = CLOSING;
      sendClose(static_cast<int>(code), "");
    } else if (closeSent_) {
      endAfterFlush();
    }
    emitError(message);
  }

  void sendClose(int code, const std::string& reason) {
    std::string payload;
    if (code >= 0) {
      payload.push_back(static_cast<char>((code >> 8) & 0xff));
      payload.push_back(static_cast<char>(code & 0xff));
      payload += reason.substr(0, 123);
    }
    sendFrame(0x8, payload);
    closeSent_ = true;
    if (closeReceived_ || receiverFailed_) endAfterFlush();
    // Writing may have found the connection broken: then it is closed already, and nothing is left to wait for.
    if (isOpen() && !closeTimer_) {
      const auto keep = base::self(this);
      closeTimer_ = setTimeout([keep] { keep->destroy(); }, receiverFailed_ ? LINGER_TIMEOUT : CLOSE_TIMEOUT);
    }
  }

  void sendFrame(int opcode, const std::string& payload) {
    if (static_cast<double>(buffered()) > maxBuffered_) {
      state_ = CLOSING;
      emitError("Too much output is waiting to be read");
      destroy();
      return;
    }
    std::string frame;
    frame.push_back(static_cast<char>(0x80 | opcode));
    const std::size_t n = payload.size();
    const char maskBit = server_ ? 0 : static_cast<char>(0x80);
    if (n < 126) {
      frame.push_back(static_cast<char>(maskBit | static_cast<char>(n)));
    } else if (n < 65536) {
      frame.push_back(static_cast<char>(maskBit | 126));
      frame.push_back(static_cast<char>((n >> 8) & 0xff));
      frame.push_back(static_cast<char>(n & 0xff));
    } else {
      frame.push_back(static_cast<char>(maskBit | 127));
      for (int i = 7; i >= 0; i--) frame.push_back(static_cast<char>((static_cast<std::uint64_t>(n) >> (i * 8)) & 0xff));
    }
    if (server_) {
      frame += payload;
    } else {
      const std::string mask = randomBytes(4);
      frame += mask;
      const std::size_t start = frame.size();
      frame += payload;
      for (std::size_t i = 0; i < n; i++) frame[start + i] = static_cast<char>(frame[start + i] ^ mask[i & 3]);
    }
    write(frame);
  }

  // ---- ending ----

  /** The client's handshake failed or was given up: an error, then the close. */
  void abort(const std::string& message) {
    const auto keep = base::self(this);
    clearTimeout(handshakeTimer_);
    state_ = CLOSING;
    emitError(message);
    destroy();
  }

  /** A failure before there was any socket: both events come later, from the loop, as with a refused connection. */
  void failEarly(const std::string& message) {
    const auto keep = base::self(this);
    setImmediate([keep, message] {
      keep->state_ = CLOSING;
      keep->emitError(message);
      keep->destroy();
    });
  }

  void emitError(const std::string& message) {
    if (errorEmitted_) return;
    errorEmitted_ = true;
    const auto fn = onError_;
    if (fn) fn(message);
  }

  bool server_;
  double maxPayload_;
  double maxBuffered_;
  double state_ = CONNECTING;
  std::string key_;
  std::string request_;
  /** Where the next frame starts in `in_`. */
  std::size_t inPos_ = 0;
  std::string fragment_;
  int fragmentOpcode_ = 0;
  bool closeSent_ = false;
  bool closeReceived_ = false;
  bool receiverFailed_ = false;
  bool errorEmitted_ = false;
  /** What the pong to the latest ping of this end must carry; empty if none is awaited. */
  std::string pingPayload_;
  /** The latest ping of the other side waits for its pong until the bytes read are worked through. */
  bool pongDue_ = false;
  std::string pongPayload_;
  double controlTokens_ = CONTROL_BURST;
  double controlRefilledAt_ = now();
  double receivedCode_ = CLOSE_NO_STATUS;
  std::string receivedReason_;
  base::Ref<Timer> handshakeTimer_;
  base::Ref<Timer> closeTimer_;
  base::Fn<void()> onOpen_;
  base::Fn<void(std::string, bool)> onMessage_;
  base::Fn<void()> onPong_;
  base::Fn<void(double, std::string)> onClose_;
  base::Fn<void(std::string)> onError_;
  /** The close listener while the close event waits in the loop. */
  base::WeakRef<base::Fn<void(double, std::string)>> pendingClose_;
};

}  // namespace

base::Ref<WebSocket> adoptServerSocket(Fd fd, std::string leftover, std::string remote, base::Ref<WebSocketOptions> options) {
  const auto ws = base::create<WebSocketImpl>(true, options);
  ws->adopt(fd, std::move(leftover), std::move(remote));
  return ws;
}

std::string acceptKey(const std::string& key) {
  return base64(sha1(key + std::string(GUID)));
}

}  // namespace detail

base::Ref<WebSocket> connect(const std::string& url, base::Opt<base::Ref<WebSocketOptions>> options) {
  const auto opts = options.has() ? *options : base::make<WebSocketOptions>({});
  const auto ws = base::create<detail::WebSocketImpl>(false, opts);
  ws->open(url, opts);
  return ws;
}

}  // namespace cl::net
