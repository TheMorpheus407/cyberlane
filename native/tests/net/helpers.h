// What the tests of native/net share: a server that echoes, a client that records, and one that writes bytes by hand.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#include "base/base.h"
#include "net/http.h"
#include "net/loop.h"
#include "net/stream.h"
#include "net/websocket.h"

namespace cl::net {

/**
 * A server on a free port whose WebSocket answers every text with the same text (an empty one is only counted). It takes
 * request bodies unless the test brings options of its own.
 */
struct EchoServer {
  base::Ref<HttpServer> http;
  base::Array<base::Ref<WebSocket>> sockets{};
  base::Array<double> closeCodes{};
  base::Array<std::string> errors{};
  double empties = 0;
  double pongs = 0;
  double maxPayload = DEFAULT_MAX_PAYLOAD;
  std::string refuseWith;

  explicit EchoServer(base::Ref<HttpServerOptions> options = base::make<HttpServerOptions>({.maxBodyBytes = 1024.0 * 1024}))
      : http(createServer(options)) {
    http->onRequest([](base::Ref<HttpRequest> req, base::Ref<HttpResponse> res) {
      if (req->url == "/healthz") {
        res->writeHead(200, {{"content-type", "text/plain"}});
        res->end("ok\n");
        return;
      }
      if (req->method == "POST") {
        res->writeHead(201, {{"content-type", "application/json"}});
        res->end("{\"got\":" + std::to_string(req->body.size()) + "}");
        return;
      }
      res->writeHead(404, {{"content-type", "text/plain"}});
      res->end("Cyberlane match server. WebSocket at /ws\n");
    });
  }

  void start() {
    http->onUpgrade([this](base::Ref<HttpRequest> req, base::Ref<Upgrade> up) {
      if (req->url != "/ws") {
        up->destroy();
        return;
      }
      if (!refuseWith.empty()) {
        up->refuse(std::stod(refuseWith));
        return;
      }
      up->accept(
          [this](base::Ref<WebSocket> ws) {
            sockets.push(ws);
            ws->onMessage([this, ws](std::string data, bool isBinary) {
              if (isBinary) {
                ws->sendBinary(data);
              } else if (data.empty()) {
                empties++;
              } else if (data == "close-4000") {
                ws->close(4000, "replaced by a new connection");
              } else if (data == "close-1008") {
                ws->close(CLOSE_POLICY, "rate limit");
              } else if (data == "terminate") {
                ws->terminate();
              } else {
                ws->send(data);
              }
            });
            ws->onError([this](std::string message) { errors.push(message); });
            ws->onPong([this] { pongs++; });
            ws->onClose([this](double code, std::string /*reason*/) { closeCodes.push(code); });
          },
          base::make<WebSocketOptions>({.maxPayload = maxPayload}));
    });
    http->listen(0, "127.0.0.1");
  }

  [[nodiscard]] std::string url() const { return "ws://127.0.0.1:" + std::to_string(static_cast<int>(http->port())) + "/ws"; }
  [[nodiscard]] std::string httpUrl(const std::string& path) const {
    return "http://127.0.0.1:" + std::to_string(static_cast<int>(http->port())) + path;
  }

  // Its sockets' close events come from the loop, after this object is gone: they forget it first.
  ~EchoServer() {
    http->close();
    http->closeAllConnections();
    for (const auto& ws : sockets) {
      ws->onMessage(nullptr);
      ws->onError(nullptr);
      ws->onPong(nullptr);
      ws->onClose(nullptr);
      ws->terminate();
    }
  }
};

/** A client that records what happens to it. */
struct Client {
  base::Ref<WebSocket> ws;
  bool opened = false;
  bool closed = false;
  double code = 0;
  std::string reason;
  base::Array<std::string> messages{};
  base::Array<std::string> errors{};
  double pongs = 0;

  explicit Client(const std::string& url) : ws(connect(url)) {
    ws->onOpen([this] { opened = true; });
    ws->onMessage([this](std::string data, bool isBinary) { messages.push(isBinary ? "bin:" + data : data); });
    ws->onError([this](std::string message) { errors.push(message); });
    ws->onPong([this] { pongs++; });
    ws->onClose([this](double c, std::string r) {
      closed = true;
      code = c;
      reason = std::move(r);
    });
  }
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  // The socket may outlive the test that made it (the loop holds it until it is closed): it forgets this object.
  ~Client() {
    ws->onOpen(nullptr);
    ws->onMessage(nullptr);
    ws->onError(nullptr);
    ws->onPong(nullptr);
    ws->onClose(nullptr);
    ws->terminate();
  }
};

inline constexpr std::string_view UPGRADE_REQUEST =
    "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";

/** A client that writes bytes by hand, what `connect` and `fetch` never send: a request, then whatever `send` gets. */
class RawClient : public detail::Stream {
 public:
  std::string got;
  bool ended = false;
  /** Off: the client stops reading, the server's answers pile up behind the system's buffers. */
  bool reading = true;
  /** On: when the server ends its side the client does not end its own, and the socket stays open. */
  bool holding = false;

  bool wantsRead() override { return reading && Stream::wantsRead(); }

  static base::Ref<RawClient> open(const base::Ref<HttpServer>& http, std::string_view request = UPGRADE_REQUEST) {
    const auto raw = base::create<RawClient>();
    std::string address;
    raw->begin(detail::connectTcp("127.0.0.1", static_cast<int>(http->port()), address), true);
    raw->write(request);
    return raw;
  }
  [[nodiscard]] bool upgraded() const { return got.find("HTTP/1.1 101") == 0 && got.find("\r\n\r\n") != std::string::npos; }
  void send(std::string_view bytes) { write(bytes); }
  void end() { destroy(); }
  /** Closes with a reset (RST) instead of an orderly end. */
  void reset() {
    linger hard{};
    hard.l_onoff = 1;
    hard.l_linger = 0;
#ifdef _WIN32
    setsockopt(static_cast<SOCKET>(fd()), SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&hard), sizeof hard);
#else
    setsockopt(static_cast<int>(fd()), SOL_SOCKET, SO_LINGER, &hard, sizeof hard);
#endif
    destroy();
  }

 protected:
  void onInput() override {
    got += in_;
    in_.clear();
  }
  void onEndOfInput(bool broken) override {
    if (!holding || broken) destroy();
  }
  void onClosed() override { ended = true; }
};

/** `n` masked text frames without payload, 6 bytes each: the smallest frames a client may send. */
inline std::string emptyFrames(std::size_t n) {
  std::string frames;
  for (std::size_t i = 0; i < n; i++) frames += std::string("\x81\x80\x11\x22\x33\x44", 6);
  return frames;
}

/** `n` masked pings with the largest payload a control frame may carry, 131 bytes each. */
inline std::string fullPings(std::size_t n) {
  const std::string ping = std::string("\x89\xfd\x11\x22\x33\x44", 6) + std::string(125, 'p');
  std::string frames;
  for (std::size_t i = 0; i < n; i++) frames += ping;
  return frames;
}

}  // namespace cl::net
