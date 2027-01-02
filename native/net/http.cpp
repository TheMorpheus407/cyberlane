// HTTP/1.1: the server (requests read whole, kept-alive connections, the upgrade to a WebSocket) and the client.
#include "net/http.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <utility>

#include "net/detail.h"
#include "net/stream.h"

namespace cl::net {

namespace detail {

namespace {

constexpr double DEFAULT_MAX_HEADER = 16 * 1024;
constexpr double DEFAULT_MAX_BODY = 0;
constexpr double DEFAULT_HEADER_TIMEOUT = 10000;
constexpr double DEFAULT_REQUEST_TIMEOUT = 30000;
constexpr double DEFAULT_KEEP_ALIVE = 5000;
constexpr double DEFAULT_MAX_CONNECTIONS = 256;
/** The most header lines either end takes. */
constexpr int MAX_HEADER_LINES = 100;
/** The longest chunk-size line, and the longest trailer section, either end takes. */
constexpr std::size_t MAX_CHUNK_LINE = 16 * 1024;
/** Connections the listener takes in one turn of the loop at most, so that a rush of them leaves the others time. */
constexpr int ACCEPTS_PER_TURN = 256;
/** How long the listener rests when there is no descriptor left for another connection: it stays readable meanwhile. */
constexpr double ACCEPT_PAUSE = 100;

/**
 * Splits a head (without the empty line) into its first line and its headers. Returns 0, or the status that refuses the
 * head: 400 if a line is malformed, 431 if there are too many.
 */
int parseHead(const std::string& head, std::string& first, base::Record<std::string> headers) {
  std::size_t lineEnd = head.find("\r\n");
  first = head.substr(0, lineEnd);
  std::size_t at = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
  for (int lines = 0; at < head.size(); lines++) {
    if (lines == MAX_HEADER_LINES) return 431;
    std::size_t next = head.find("\r\n", at);
    if (next == std::string::npos) next = head.size();
    const std::string line = head.substr(at, next - at);
    const std::size_t colon = line.find(':');
    if (colon == std::string::npos || colon == 0) return 400;
    const std::string name = lower(line.substr(0, colon));
    if (name.find_first_of(" \t") != std::string::npos) return 400;
    const std::string value(trim(std::string_view(line).substr(colon + 1)));
    const auto previous = headers.get(name);
    headers.set(name, previous.has() ? *previous + ", " + value : value);
    at = next + 2;
  }
  return 0;
}

/** A Content-Length value: digits only (no sign, exponent, hexadecimal or second value); false if it is anything else. */
bool parseLength(const std::string& text, double& length) {
  if (text.empty()) return false;
  length = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    length = length * 10 + (c - '0');
  }
  return true;
}

/**
 * A body framed by chunked transfer coding, read as it arrives: what is read leaves the input, so that every byte is
 * looked at once and only the body itself is kept.
 */
class ChunkedBody {
 public:
  /**
   * Takes what it can from the front of `in`. Returns 1 when the body is complete (what follows it stays in `in`), 0 if
   * more bytes are needed, -1 if it is malformed (a chunk-size line or the trailers longer than MAX_CHUNK_LINE
   * included), -2 if it is larger than `limit`.
   */
  int read(std::string& in, double limit) {
    std::size_t at = 0;
    const int result = take(in, at, limit);
    in.erase(0, at);
    return result;
  }
  std::string body;

 private:
  enum class Next { size, data, dataEnd, trailer };

  int take(const std::string& in, std::size_t& at, double limit) {
    for (;;) {
      if (next_ == Next::data) {
        const std::size_t n = std::min(left_, in.size() - at);
        body.append(in, at, n);
        at += n;
        left_ -= n;
        if (left_ > 0) return 0;
        next_ = Next::dataEnd;
      }
      if (next_ == Next::dataEnd) {
        if (in.size() - at < 2) return 0;
        if (in.compare(at, 2, "\r\n") != 0) return -1;
        at += 2;
        next_ = Next::size;
      }
      const std::size_t lineEnd = in.find("\r\n", at);
      const std::size_t length = (lineEnd == std::string::npos ? in.size() : lineEnd) - at;
      if (length + trailerBytes_ > MAX_CHUNK_LINE) return -1;
      if (lineEnd == std::string::npos) return 0;
      const std::size_t line = at;
      at = lineEnd + 2;
      if (next_ == Next::trailer) {
        // Trailers, then the empty line.
        if (length == 0) return 1;
        trailerBytes_ += length + 2;
        continue;
      }
      // Hexadecimal digits, then nothing, an extension (";name=value") or white space before one.
      double size = 0;
      std::size_t i = line;
      for (; i < lineEnd && std::isxdigit(static_cast<unsigned char>(in[i])) != 0; i++) {
        const int c = in[i];
        size = size * 16 + (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
      }
      if (i == line || (i < lineEnd && in[i] != ';' && in[i] != ' ' && in[i] != '\t')) return -1;
      if (static_cast<double>(body.size()) + size > limit) return -2;
      left_ = static_cast<std::size_t>(size);
      next_ = left_ == 0 ? Next::trailer : Next::data;
    }
  }

  Next next_ = Next::size;
  /** Bytes of the current chunk still to come. */
  std::size_t left_ = 0;
  std::size_t trailerBytes_ = 0;
};

class HttpServerImpl;

// ---- the server's connections -------------------------------------------------------------------------------------

class HttpConn : public Stream {
 public:
  HttpConn(base::Ref<HttpServerImpl> server, std::string remote);
  void start(Fd fd);
  /** The answer to the request in progress is complete. */
  void responded(bool keepAlive);
  /** The answer as bytes, written now. */
  void send(const std::string& bytes) { write(bytes); }
  /** Answers a broken request with `status` and closes. */
  void refuse(int status);
  void close() { destroy(); }
  /** Hands the socket and what was read after the request to a WebSocket; the server forgets this connection. */
  Fd takeSocket(std::string& leftover);
  [[nodiscard]] const std::string& remote() const { return remote_; }
  /** The server waits for the other side: for a request to arrive whole, or for the end after the last answer. */
  [[nodiscard]] bool waits() const { return !busy_ || finished_; }
  /**
   * Nothing is read while a request is being answered, while the other side leaves an answer unread, or while bytes of
   * the next request wait: requests sent ahead stay with the operating system, which stops the sender.
   */
  bool wantsRead() override { return !busy_ && buffered() == 0 && !(idle_ && !in_.empty()) && Stream::wantsRead(); }

 protected:
  void onInput() override;
  void onDrained() override;
  void onClosed() override;

 private:
  /** Reads the request line and the headers into `req_`; false if they are not complete or were refused. */
  bool readHead();
  /** Reads the body `req_` announced; false if it is not complete or was refused. */
  bool readBody();
  /** Writes what is queued and ends. The other side has `requestTimeout` to take it, and from then LINGER_TIMEOUT to end too. */
  void finish();
  void armTimer(double ms);

  base::Ref<HttpServerImpl> server_;
  bool busy_ = false;
  /** The last answer was written. */
  bool finished_ = false;
  /** Between two requests of a kept-alive connection: the next byte starts a request, and its one timer. */
  bool idle_ = false;
  /** Where the search for the end of the head goes on. */
  std::size_t headSearched_ = 0;
  /** The request whose head was read, until its body is complete. */
  base::Ref<HttpRequest> req_;
  bool keepAlive_ = false;
  bool chunked_ = false;
  ChunkedBody chunks_;
  double length_ = 0;
  /** One timer runs as long as the connection is open: every state it can be in ends. */
  base::Ref<Timer> timer_;
};

class HttpResponseImpl : public HttpResponse {
 public:
  HttpResponseImpl(base::Ref<HttpConn> conn, bool keepAlive, bool head) : conn_(std::move(conn)), keepAlive_(keepAlive), head_(head) {}
  void writeHead(double status, base::Record<std::string> headers) override {
    if (sent_) return;
    status_ = static_cast<int>(status);
    headers_ = std::move(headers);
    headSet_ = true;
  }
  void end(const std::string& body) override {
    if (sent_) return;
    sent_ = true;
    std::string out = "HTTP/1.1 " + std::to_string(status_) + " " + statusText(status_) + "\r\n";
    bool hasLength = false;
    if (headSet_) {
      for (const auto& [name, value] : headers_.entries()) {
        if (lower(name) == "content-length") hasLength = true;
        if (lower(name) == "connection") continue;
        out += name + ": " + value + "\r\n";
      }
    }
    if (!hasLength) out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    out += keepAlive_ ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n";
    if (!head_) out += body;
    if (conn_->isOpen()) {
      conn_->send(out);
      conn_->responded(keepAlive_);
    }
  }
  bool headersSent() override { return sent_; }

 private:
  base::Ref<HttpConn> conn_;
  bool keepAlive_;
  bool head_;
  int status_ = 200;
  base::Record<std::string> headers_;
  bool headSet_ = false;
  bool sent_ = false;
};

class UpgradeImpl : public Upgrade {
 public:
  UpgradeImpl(base::Ref<HttpConn> conn, base::Ref<HttpRequest> req) : conn_(std::move(conn)), req_(std::move(req)) {}

  void accept(base::Fn<void(base::Ref<WebSocket>)> onConnection, base::Opt<base::Ref<WebSocketOptions>> options) override {
    if (done_ || !conn_->isOpen()) return;
    done_ = true;
    const auto headers = req_->headers;
    const std::string key = headers.get("sec-websocket-key").orElse("");
    const std::string version = headers.get("sec-websocket-version").orElse("");
    bool validKey = key.size() == 24 && key.compare(22, 2, "==") == 0;
    for (std::size_t i = 0; validKey && i < 22; i++) {
      const char c = key[i];
      validKey = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
    }
    if (req_->method != "GET" || lower(headers.get("upgrade").orElse("")) != "websocket" || !validKey || (version != "13" && version != "8")) {
      std::string answer = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\nContent-Type: text/html\r\nContent-Length: 11\r\n";
      if (version != "13" && version != "8") answer += "Sec-WebSocket-Version: 13, 8\r\n";
      answer += "\r\nBad Request";
      conn_->send(answer);
      conn_->responded(false);
      return;
    }
    conn_->send("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acceptKey(key) +
                "\r\n\r\n");
    // The socket changes hands only with the 101 written whole: a connection that broke meanwhile, or that cannot take
    // the answer now, is closed instead of handed over.
    if (conn_->buffered() > 0) conn_->close();
    if (!conn_->isOpen()) return;
    std::string leftover;
    const std::string remote = conn_->remote();
    const Fd fd = conn_->takeSocket(leftover);
    const auto opts = options.has() ? *options : base::make<WebSocketOptions>({});
    const auto ws = adoptServerSocket(fd, std::move(leftover), remote, opts);
    onConnection(ws);
  }

  void refuse(double status) override {
    if (done_) return;
    done_ = true;
    const int code = static_cast<int>(status);
    conn_->send("HTTP/1.1 " + std::to_string(code) + " " + statusText(code) + "\r\nConnection: close\r\n\r\n");
    conn_->responded(false);
  }

  void destroy() override {
    if (done_) return;
    done_ = true;
    conn_->close();
  }

 private:
  base::Ref<HttpConn> conn_;
  base::Ref<HttpRequest> req_;
  bool done_ = false;
};

// ---- the server -------------------------------------------------------------------------------------------------------

class Listener : public Pollable {
 public:
  Listener(Fd fd, base::Fn<void(Fd, std::string)> accepted) : fd_(fd), accepted_(std::move(accepted)) {}
  ~Listener() override { closeSocket(fd_); }
  Fd fd() override { return fd_; }
  bool wantsWrite() override { return false; }
  bool wantsRead() override { return now() >= restsUntil_; }
  void ready(bool /*readable*/, bool /*writable*/, bool /*failed*/) override {
    for (int i = 0; i < ACCEPTS_PER_TURN; i++) {
      std::string address;
      const Fd conn = acceptTcp(fd_, address);
      if (conn == NO_FD) {
        if (outOfSockets()) rest();
        return;
      }
      accepted_(conn, address);
    }
  }

 private:
  /** The connections that wait keep the socket readable: without a rest the loop would turn without a pause. */
  void rest() {
    restsUntil_ = now() + ACCEPT_PAUSE;
    // The loop has to wake up for it.
    setTimeout([] {}, ACCEPT_PAUSE)->unref();
  }

  Fd fd_;
  double restsUntil_ = 0;
  base::Fn<void(Fd, std::string)> accepted_;
};

class HttpServerImpl : public HttpServer, public base::Self {
 public:
  explicit HttpServerImpl(base::Ref<HttpServerOptions> options)
      : maxHeader(options->maxHeaderBytes.orElse(DEFAULT_MAX_HEADER)),
        maxBody(options->maxBodyBytes.orElse(DEFAULT_MAX_BODY)),
        requestTimeout(options->requestTimeout.orElse(DEFAULT_REQUEST_TIMEOUT)),
        headerTimeout(std::min(options->headerTimeout.orElse(DEFAULT_HEADER_TIMEOUT), requestTimeout)),
        keepAliveTimeout(options->keepAliveTimeout.orElse(DEFAULT_KEEP_ALIVE)),
        maxConnections_(options->maxConnections.orElse(DEFAULT_MAX_CONNECTIONS)),
        maxPerAddress_(options->maxConnectionsPerAddress.orElse(std::numeric_limits<double>::infinity())) {}

  void onRequest(base::Fn<void(base::Ref<HttpRequest>, base::Ref<HttpResponse>)> fn) override { requestHandler = std::move(fn); }
  void onUpgrade(base::Fn<void(base::Ref<HttpRequest>, base::Ref<Upgrade>)> fn) override { upgradeHandler = std::move(fn); }

  void listen(double port, const std::string& host) override {
    if (listener_) base::fail("the server is listening already");
    int bound = 0;
    const Fd fd = listenTcp(host, static_cast<int>(port), bound);
    port_ = bound;
    const auto self = base::self(this);
    listener_ = base::create<Listener>(fd, [self](Fd conn, std::string address) {
      if (!self->admits(address) || !self->makeRoom()) {
        closeSocket(conn);
        return;
      }
      const auto c = base::create<HttpConn>(self, std::move(address));
      self->conns_.push_back(c);
      c->start(conn);
    });
    watch(listener_);
  }

  double port() override { return port_; }
  double connections() override { return static_cast<double>(conns_.size()); }

  void close() override {
    if (!listener_) return;
    unwatch(&*listener_);
    listener_ = nullptr;
  }

  void closeAllConnections() override {
    const auto conns = conns_;
    for (const auto& c : conns) c->close();
    conns_.clear();
  }

  void forget(HttpConn* conn) {
    for (std::size_t i = 0; i < conns_.size(); i++) {
      if (&*conns_[i] == conn) {
        conns_.erase(conns_.begin() + static_cast<std::ptrdiff_t>(i));
        return;
      }
    }
  }

  double maxHeader;
  double maxBody;
  double requestTimeout;
  double headerTimeout;
  double keepAliveTimeout;
  base::Fn<void(base::Ref<HttpRequest>, base::Ref<HttpResponse>)> requestHandler;
  base::Fn<void(base::Ref<HttpRequest>, base::Ref<Upgrade>)> upgradeHandler;

 private:
  /**
   * Makes room for one more connection if all places are taken: of those the server waits for, the oldest goes. A client
   * sends its request at once, so that connections that only hold a place keep nobody out. False if every place is
   * taken by a request that is being answered.
   */
  bool makeRoom() {
    if (static_cast<double>(conns_.size()) < maxConnections_) return true;
    // The oldest come first.
    const auto oldest = std::find_if(conns_.begin(), conns_.end(), [](const base::Ref<HttpConn>& c) { return c->waits(); });
    if (oldest == conns_.end()) return false;
    const base::Ref<HttpConn> conn = *oldest;
    conn->close();
    return true;
  }

  /** Whether one more connection from this address is within its limit. */
  [[nodiscard]] bool admits(const std::string& address) const {
    const auto same = std::count_if(conns_.begin(), conns_.end(), [&](const base::Ref<HttpConn>& c) { return c->remote() == address; });
    return static_cast<double>(same) < maxPerAddress_;
  }

  double maxConnections_;
  double maxPerAddress_;
  base::Ref<Listener> listener_;
  double port_ = 0;
  std::vector<base::Ref<HttpConn>> conns_;
};

HttpConn::HttpConn(base::Ref<HttpServerImpl> server, std::string remote) : server_(std::move(server)) {
  remote_ = std::move(remote);
}

void HttpConn::start(Fd fd) {
  begin(fd, false);
  armTimer(server_->headerTimeout);
}

Fd HttpConn::takeSocket(std::string& leftover) {
  leftover = std::move(in_);
  in_.clear();
  clearTimeout(timer_);
  server_->forget(this);
  return detach();
}

void HttpConn::armTimer(double ms) {
  clearTimeout(timer_);
  const auto keep = base::self(this);
  timer_ = setTimeout([keep] { keep->destroy(); }, ms);
  timer_->unref();
}

void HttpConn::refuse(int status) {
  write("HTTP/1.1 " + std::to_string(status) + " " + statusText(status) + "\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
  finish();
}

void HttpConn::finish() {
  busy_ = true;
  finished_ = true;
  if (!isOpen()) return;
  // A long answer over a slow line is still on its way: LINGER_TIMEOUT counts from when it is taken (`onDrained`).
  armTimer(buffered() > 0 ? server_->requestTimeout : LINGER_TIMEOUT);
  endAfterFlush();
}

void HttpConn::responded(bool keepAlive) {
  if (!keepAlive) {
    finish();
    return;
  }
  if (!isOpen()) return;
  busy_ = false;
  idle_ = true;
  armTimer(server_->keepAliveTimeout);
  // The next request may be here already. It waits until this answer is taken (`onDrained`).
  if (!in_.empty() && buffered() == 0) {
    const auto keep = base::self(this);
    setImmediate([keep] {
      if (keep->isOpen()) keep->onInput();
    });
  }
}

void HttpConn::onDrained() {
  if (finished_) armTimer(LINGER_TIMEOUT);
  if (idle_ && !in_.empty()) onInput();
}

void HttpConn::onInput() {
  if (busy_) return;
  if (idle_) {
    idle_ = false;
    armTimer(server_->headerTimeout);
  }
  if (!req_ && !readHead()) return;
  const auto self = base::self(this);
  const auto headers = req_->headers;
  if (headers.has("upgrade") && hasToken(headers.get("connection").orElse(""), "upgrade")) {
    const auto req = std::exchange(req_, nullptr);
    busy_ = true;
    if (!server_->upgradeHandler) {
      destroy();
      return;
    }
    server_->upgradeHandler(req, base::create<UpgradeImpl>(self, req));
    return;
  }
  if (!readBody()) return;
  const auto req = std::exchange(req_, nullptr);
  busy_ = true;
  const auto res = base::create<HttpResponseImpl>(self, keepAlive_, req->method == "HEAD");
  if (!server_->requestHandler) {
    res->writeHead(404, {});
    res->end("");
    return;
  }
  server_->requestHandler(req, res);
}

bool HttpConn::readHead() {
  const std::size_t end = in_.find("\r\n\r\n", headSearched_);
  if (static_cast<double>(end == std::string::npos ? in_.size() : end) > server_->maxHeader) {
    refuse(431);
    return false;
  }
  if (end == std::string::npos) {
    headSearched_ = in_.size() < 3 ? 0 : in_.size() - 3;
    return false;
  }
  headSearched_ = 0;
  std::string first;
  const base::Record<std::string> headers;
  if (const int status = parseHead(in_.substr(0, end), first, headers); status != 0) {
    refuse(status);
    return false;
  }
  in_.erase(0, end + 4);
  const std::size_t sp1 = first.find(' ');
  const std::size_t sp2 = sp1 == std::string::npos ? std::string::npos : first.find(' ', sp1 + 1);
  if (sp1 == 0 || sp2 == std::string::npos || sp2 == sp1 + 1 || first.compare(sp2 + 1, 5, "HTTP/") != 0) {
    refuse(400);
    return false;
  }
  const std::string connection = headers.get("connection").orElse("");
  keepAlive_ = first.substr(sp2 + 1) == "HTTP/1.0" ? hasToken(connection, "keep-alive") : !hasToken(connection, "close");
  chunked_ = headers.has("transfer-encoding");
  chunks_ = ChunkedBody();
  length_ = 0;
  if (!chunked_ && headers.has("content-length") && !parseLength(*headers.get("content-length"), length_)) {
    refuse(400);
    return false;
  }
  if (length_ > server_->maxBody || (chunked_ && server_->maxBody <= 0)) {
    refuse(413);
    return false;
  }
  // A body in a coding this server does not read has no end it could find: what follows would be taken for a request.
  if (chunked_ && lower(*headers.get("transfer-encoding")) != "chunked") {
    refuse(501);
    return false;
  }
  req_ = base::make<HttpRequest>(
      {.method = first.substr(0, sp1), .url = first.substr(sp1 + 1, sp2 - sp1 - 1), .headers = headers, .body = "", .remoteAddress = remote_});
  armTimer(server_->requestTimeout);
  return true;
}

bool HttpConn::readBody() {
  if (chunked_) {
    const int r = chunks_.read(in_, server_->maxBody);
    if (r < 0) refuse(r == -2 ? 413 : 400);
    if (r <= 0) return false;
    req_->body = std::move(chunks_.body);
    return true;
  }
  if (static_cast<double>(in_.size()) < length_) return false;
  req_->body = in_.substr(0, static_cast<std::size_t>(length_));
  in_.erase(0, static_cast<std::size_t>(length_));
  return true;
}

void HttpConn::onClosed() {
  clearTimeout(timer_);
  server_->forget(this);
}

// ---- the client -------------------------------------------------------------------------------------------------------

class FetchConn : public Stream {
 public:
  FetchConn(base::Fn<void(base::Ref<FetchResponse>)> done, base::Fn<void(std::string)> failed) : done_(std::move(done)), failed_(std::move(failed)) {}

  void start(const std::string& url, base::Ref<FetchInit> init) {
    const auto keep = base::self(this);
    base::Ref<Url> u;
    try {
      u = parseUrl(url);
    } catch (const base::Error& e) {
      later(e.message());
      return;
    }
    if (u->scheme != "http" && u->scheme != "https") {
      later("not an http address: " + url);
      return;
    }
    if (u->secure) {
      later("https:// needs TLS, which native/net does not have yet");
      return;
    }
    const std::string method = init->method.orElse("GET");
    head_ = method == "HEAD";
    std::string request = method + " " + u->path + " HTTP/1.1\r\nHost: " + hostHeader(u) + "\r\nConnection: close\r\n";
    bool hasLength = false;
    if (init->headers.has()) {
      for (const auto& [name, value] : init->headers->entries()) {
        if (lower(name) == "content-length") hasLength = true;
        if (lower(name) == "connection" || lower(name) == "host") continue;
        request += name + ": " + value + "\r\n";
      }
    }
    const std::string body = init->body.orElse("");
    if (!hasLength && (init->body.has() || method == "POST" || method == "PUT")) request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    request += "\r\n" + body;
    request_ = std::move(request);
    timer_ = setTimeout([keep] { keep->finish(nullptr, "the request timed out"); }, init->timeoutMs.orElse(30000));
    try {
      std::string address;
      const Fd fd = connectTcp(u->hostname, static_cast<int>(u->port), address);
      remote_ = address;
      begin(fd, true);
    } catch (const base::Error& e) {
      finish(nullptr, e.message());
    }
  }

 protected:
  void onConnected() override { write(request_); }
  void onConnectFailed(const std::string& why) override { finish(nullptr, why); }
  void onInput() override { parse(false); }
  void onEndOfInput(bool broken) override {
    if (!broken) parse(true);
    finish(nullptr, broken ? "the connection broke" : "the connection closed before the answer was complete");
  }
  void onClosed() override { finish(nullptr, "the connection closed before the answer was complete"); }

 private:
  void later(const std::string& why) {
    const auto keep = base::self(this);
    setImmediate([keep, why] { keep->finish(nullptr, why); });
  }

  void parse(bool ended) {
    if (finished_) return;
    if (!response_) {
      const std::size_t end = in_.find("\r\n\r\n");
      if (end == std::string::npos) return;
      std::string first;
      const base::Record<std::string> headers;
      if (parseHead(in_.substr(0, end), first, headers) != 0 || first.compare(0, 5, "HTTP/") != 0 || first.size() < 12) {
        finish(nullptr, "a broken answer");
        return;
      }
      const double status = std::atoi(first.c_str() + 9);
      in_.erase(0, end + 4);
      if (status >= 100 && status < 200) return parse(ended);  // an interim answer
      response_ = base::make<FetchResponse>({.status = status, .ok = status >= 200 && status <= 299, .headers = headers, .body = ""});
    }
    const auto headers = response_->headers;
    if (head_ || response_->status == 204 || response_->status == 304) {
      finish(response_, "");
      return;
    }
    if (hasToken(headers.get("transfer-encoding").orElse(""), "chunked")) {
      const int r = chunks_.read(in_, 1e15);
      if (r < 0) {
        finish(nullptr, "a broken chunked answer");
      } else if (r > 0) {
        response_->body = std::move(chunks_.body);
        finish(response_, "");
      }
      return;
    }
    if (headers.has("content-length")) {
      double length = 0;
      if (!parseLength(*headers.get("content-length"), length)) {
        finish(nullptr, "a broken answer");
        return;
      }
      if (static_cast<double>(in_.size()) >= length) {
        response_->body = in_.substr(0, static_cast<std::size_t>(length));
        finish(response_, "");
      }
      return;
    }
    if (ended) {
      response_->body = std::move(in_);
      finish(response_, "");
    }
  }

  void finish(base::Ref<FetchResponse> response, const std::string& why) {
    if (finished_) return;
    finished_ = true;
    const auto keep = base::self(this);
    clearTimeout(timer_);
    destroy();
    if (response) {
      done_(response);
    } else {
      failed_(why);
    }
  }

  base::Fn<void(base::Ref<FetchResponse>)> done_;
  base::Fn<void(std::string)> failed_;
  std::string request_;
  bool head_ = false;
  bool finished_ = false;
  base::Ref<FetchResponse> response_;
  ChunkedBody chunks_;
  base::Ref<Timer> timer_;
};

}  // namespace

}  // namespace detail

base::Ref<HttpServer> createServer(base::Opt<base::Ref<HttpServerOptions>> options) {
  return base::create<detail::HttpServerImpl>(options.has() ? *options : base::make<HttpServerOptions>({}));
}

void fetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init, base::Fn<void(base::Ref<FetchResponse>)> done,
           base::Fn<void(std::string)> failed) {
  const auto conn = base::create<detail::FetchConn>(std::move(done), std::move(failed));
  conn->start(url, init.has() ? *init : base::make<FetchInit>({}));
}

base::Ref<FetchResponse> awaitFetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init) {
  base::Ref<FetchResponse> result;
  std::string error;
  bool done = false;
  fetch(
      url, init,
      [&](base::Ref<FetchResponse> r) {
        result = r;
        done = true;
      },
      [&](std::string why) {
        error = std::move(why);
        done = true;
      });
  const double limit = init.has() ? (*init)->timeoutMs.orElse(30000) : 30000;
  runUntil([&] { return done; }, limit + 1000);
  if (!done) base::fail("fetch " + url + ": no answer");
  if (!result) base::fail("fetch " + url + ": " + error);
  return result;
}

}  // namespace cl::net
