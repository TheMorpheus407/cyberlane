// native/net against itself: timers and the loop, addresses, HTTP requests, WebSocket connections with every way they
// can end. The C++ ends against the TypeScript game are proven by native/tests/net/proof/ (README there).
#include <algorithm>
#include <ctime>
#include <string>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#include "base/test.h"
#include "net/http.h"
#include "net/loop.h"
#include "net/stream.h"
#include "net/url.h"
#include "net/websocket.h"

namespace cl::net {

namespace {

/** A server on a free port whose WebSocket answers every text with the same text (an empty one is only counted). */
struct EchoServer {
  base::Ref<HttpServer> http = createServer();
  base::Array<base::Ref<WebSocket>> sockets{};
  base::Array<double> closeCodes{};
  base::Array<std::string> errors{};
  double empties = 0;
  double maxPayload = DEFAULT_MAX_PAYLOAD;
  std::string refuseWith;

  EchoServer() {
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
              } else if (data == "terminate") {
                ws->terminate();
              } else {
                ws->send(data);
              }
            });
            ws->onError([this](std::string message) { errors.push(message); });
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

constexpr std::string_view UPGRADE_REQUEST =
    "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";

/** A client that writes bytes by hand, what `connect` and `fetch` never send: a request, then whatever `send` gets. */
class RawClient : public detail::Stream {
 public:
  std::string got;
  bool ended = false;
  /** Off: the client stops reading, the server's answers pile up behind the system's buffers. */
  bool reading = true;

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
  void onClosed() override { ended = true; }
};

/** `n` masked text frames without payload, 6 bytes each: the smallest frames a client may send. */
std::string emptyFrames(std::size_t n) {
  std::string frames;
  for (std::size_t i = 0; i < n; i++) frames += std::string("\x81\x80\x11\x22\x33\x44", 6);
  return frames;
}

/** `n` masked pings with the largest payload a control frame may carry, 131 bytes each. */
std::string fullPings(std::size_t n) {
  const std::string ping = std::string("\x89\xfd\x11\x22\x33\x44", 6) + std::string(125, 'p');
  std::string frames;
  for (std::size_t i = 0; i < n; i++) frames += ping;
  return frames;
}

}  // namespace

CL_TEST("addresses: schemes, default ports, IPv6, paths") {
  const auto a = parseUrl("ws://127.0.0.1:8787/ws");
  test::equal(a->scheme, std::string("ws"));
  test::equal(a->hostname, std::string("127.0.0.1"));
  test::equal(a->port, 8787.0);
  test::equal(a->path, std::string("/ws"));
  test::equal(parseUrl("wss://Play.Example.org/ws")->port, 443.0);
  test::equal(parseUrl("wss://Play.Example.org/ws")->hostname, std::string("play.example.org"));
  test::equal(parseUrl("http://[::1]:9000")->hostname, std::string("::1"));
  test::equal(parseUrl("http://[::1]:9000")->path, std::string("/"));
  test::equal(hostHeader(parseUrl("http://[::1]:9000/x")), std::string("[::1]:9000"));
  test::equal(hostHeader(parseUrl("http://host/x")), std::string("host"));
  test::equal(parseUrl("http://h/api/info?x=1#frag")->path, std::string("/api/info?x=1"));
  test::throws([] { parseUrl("ftp://h/"); }, "not a ws");
  test::throws([] { parseUrl("ws://user@h/"); }, "user info");
  test::throws([] { parseUrl("ws://h:99999/"); }, "bad port");
}

CL_TEST("timers: order, clearing, intervals, runUntil") {
  base::Array<std::string> order{};
  setTimeout([&] { order.push("b"); }, 20);
  setTimeout([&] { order.push("a"); }, 5);
  const auto never = setTimeout([&] { order.push("never"); }, 10);
  clearTimeout(never);
  setImmediate([&] { order.push("now"); });
  double ticks = 0;
  base::Ref<Timer> every;
  every = setInterval(
      [&] {
        ticks++;
        if (ticks == 3) clearInterval(every);
      },
      2);
  test::ok(runUntil([&] { return order.length() == 3 && ticks == 3; }, 2000), "the timers fired");
  test::deepEqual(order, base::Array<std::string>{"now", "a", "b"});
  test::ok(!never->active(), "a cleared timer is not active");
  test::equal(runUntil([] { return false; }, 30), false);
  const double t0 = now();
  runFor(25);
  test::ok(now() - t0 >= 24, "runFor waits");
}

CL_TEST("run: returns when nothing keeps it going; unref'd timers do not") {
  double fired = 0;
  setTimeout([&] { fired++; }, 5);
  const auto background = setTimeout([&] { fired += 100; }, 60000);
  background->unref();
  run();
  test::equal(fired, 1.0);
  clearTimeout(background);
}

CL_TEST("http: a request, a body, the default answer") {
  EchoServer server;
  server.start();
  const auto health = awaitFetch(server.httpUrl("/healthz"));
  test::equal(health->status, 200.0);
  test::equal(health->body, std::string("ok\n"));
  test::equal(health->headers.get("content-type").orElse(""), std::string("text/plain"));
  const auto posted = awaitFetch(server.httpUrl("/api/x"), base::make<FetchInit>({.method = std::string("POST"), .body = std::string(5000, 'x')}));
  test::equal(posted->status, 201.0);
  test::equal(posted->body, std::string("{\"got\":5000}"));
  const auto missing = awaitFetch(server.httpUrl("/nothing"));
  test::equal(missing->status, 404.0);
  test::equal(missing->ok, false);
  test::throws([&] { awaitFetch("http://127.0.0.1:1/"); }, "fetch");
}

CL_TEST("http: a Content-Length that is not plain digits is refused with 400") {
  EchoServer server;
  server.start();
  for (const std::string length : {"1e3", "0x10", "nan", "+5", "5, 5"}) {
    const auto raw = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " + length + "\r\n\r\n12345");
    test::ok(runUntil([&] { return raw->ended; }, 5000), "closed: " + length);
    test::equal(raw->got.substr(0, 13), std::string("HTTP/1.1 400 "), length);
  }
}

CL_TEST("http: an endless chunk-size line or trailer section is refused with 400") {
  EchoServer server;
  server.start();
  for (const std::string& body : {std::string(64 * 1024, '1'), "0\r\n" + std::string(8 * 1024, 'x') + "\r\n" + std::string(9 * 1024, 'y')}) {
    const auto raw = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\nHost: 127.0.0.1\r\nTransfer-Encoding: chunked\r\n\r\n");
    raw->send(body);
    test::ok(runUntil([&] { return raw->ended; }, 5000), "closed");
    test::equal(raw->got.substr(0, 13), std::string("HTTP/1.1 400 "));
  }
}

CL_TEST("http: a body that trickles in is cut off when the request's time is up") {
  const auto http = createServer(base::make<HttpServerOptions>({.requestTimeout = 300.0}));
  http->listen(0, "127.0.0.1");
  const auto raw = RawClient::open(http, "POST / HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 100\r\n\r\n");
  const auto drip = setInterval([raw] { raw->send("x"); }, 20);
  test::ok(runUntil([&] { return raw->ended; }, 1500), "closed although a byte came every 20 ms");
  clearInterval(drip);
  test::equal(raw->got, std::string());
  http->close();
}

CL_TEST("http: a reset during the upgrade hands out no WebSocket") {
  EchoServer server;
  server.start();
  // A kept-alive request first, so that the server has taken the connection; then the upgrade request and a reset
  // before the server read it, so that the 101 can no longer be written.
  const auto raw = RawClient::open(server.http, "GET /healthz HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
  test::ok(runUntil([&] { return raw->got.find("ok\n") != std::string::npos; }, 5000), "answered");
  raw->send(UPGRADE_REQUEST);
  raw->reset();
  runFor(100);
  test::equal(server.sockets.length(), 0.0);
}

CL_TEST("websocket: text and binary echo, ping, a normal close") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  test::equal(c.ws->readyState(), WebSocket::OPEN);
  c.ws->send("{\"t\":\"hello\",\"v\":9,\"name\":\"Björn​ Ünal\"}");
  c.ws->sendBinary(std::string("\0\1\2", 3));
  c.ws->ping();
  test::ok(runUntil([&] { return c.messages.length() == 2 && c.pongs == 1; }, 5000), "echoed");
  test::equal(c.messages[0], std::string("{\"t\":\"hello\",\"v\":9,\"name\":\"Björn​ Ünal\"}"));
  test::equal(c.messages[1], "bin:" + std::string("\0\1\2", 3));
  c.ws->close(1000, "bye");
  test::equal(c.ws->readyState(), WebSocket::CLOSING);
  test::ok(runUntil([&] { return c.closed && server.closeCodes.length() == 1; }, 5000), "closed on both ends");
  test::equal(c.code, 1000.0);
  test::equal(c.reason, std::string("bye"));
  test::equal(server.closeCodes[0], 1000.0);
  test::equal(c.ws->readyState(), WebSocket::CLOSED);
}

CL_TEST("websocket: the server closes with an application code") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->send("close-4000");
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::equal(c.code, 4000.0);
  test::equal(c.reason, std::string("replaced by a new connection"));
}

CL_TEST("websocket: terminate ends without a close frame") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->send("terminate");
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::equal(c.code, CLOSE_ABNORMAL);
}

CL_TEST("websocket: onClose comes from the loop, not from inside terminate") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->terminate();
  test::equal(c.ws->readyState(), WebSocket::CLOSED);
  test::equal(c.closed, false, "not yet, inside the call");
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::equal(c.code, CLOSE_ABNORMAL);
}

CL_TEST("websocket: a closed socket lets go of its listeners at once, also when the loop never runs again") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  auto held = base::create<bool>(false);
  const base::WeakRef<bool> weak = held;
  c.ws->onMessage([held](std::string /*data*/, bool /*isBinary*/) {});
  c.ws->onClose([held](double /*code*/, std::string /*reason*/) {});
  held = nullptr;
  c.ws->terminate();
  test::ok(weak.alive(), "the close listener waits with its event");
  c.ws->onClose(nullptr);
  test::ok(!weak.alive(), "no listener is left on the socket");
}

CL_TEST("websocket: a message above maxPayload closes with 1009") {
  EchoServer server;
  server.maxPayload = 56 * 1024;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->send(std::string(40 * 1024, 'a'));
  test::ok(runUntil([&] { return c.messages.length() == 1; }, 5000), "a message below the limit passes");
  c.ws->send(std::string(57 * 1024, 'a'));
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::equal(c.code, CLOSE_TOO_BIG);
  test::ok(runUntil([&] { return server.errors.length() == 1; }, 5000), "the server saw the error");
  test::equal(server.errors[0], std::string("Max payload size exceeded"));
}

CL_TEST("websocket: text that is not UTF-8 closes with 1007") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->send(std::string("\xff\xfe", 2));
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::equal(c.code, CLOSE_INVALID_DATA);
}

CL_TEST("websocket: large messages both ways, many connections") {
  EchoServer server;
  server.start();
  std::string big(3 * 1024 * 1024, 'q');
  for (std::size_t i = 0; i < big.size(); i += 997) big[i] = static_cast<char>('a' + (i % 26));
  Client one(server.url());
  test::ok(runUntil([&] { return one.opened; }, 5000), "opened");
  one.ws->send(big);
  test::ok(runUntil([&] { return one.messages.length() == 1; }, 20000), "echoed");
  test::ok(one.messages[0] == big, "the same 3 MiB came back");
  base::Array<base::Ref<WebSocket>> many{};
  double answered = 0;
  for (double i = 0; i < 60; i++) {
    const auto ws = connect(server.url());
    const std::string text = "message " + std::to_string(static_cast<int>(i));
    ws->onOpen([ws, text] { ws->send(text); });
    ws->onMessage([&answered, text](std::string data, bool /*isBinary*/) {
      if (data == text) answered++;
    });
    many.push(ws);
  }
  test::ok(runUntil([&] { return answered == 60; }, 20000), "sixty connections answered");
  for (const auto& ws : many) ws->close();
  test::ok(runUntil([&] { return server.closeCodes.length() == 60; }, 20000), "and closed");
}

CL_TEST("websocket: refused and failed connections end with an error and 1006") {
  EchoServer server;
  server.refuseWith = "403";
  server.start();
  Client refused(server.url());
  test::ok(runUntil([&] { return refused.closed; }, 5000), "closed");
  test::equal(refused.opened, false);
  test::equal(refused.code, CLOSE_ABNORMAL);
  test::deepEqual(refused.errors, base::Array<std::string>{"Unexpected server response: 403"});
  Client wrongPath("ws://127.0.0.1:" + std::to_string(static_cast<int>(server.http->port())) + "/other");
  test::ok(runUntil([&] { return wrongPath.closed; }, 5000), "closed");
  test::equal(wrongPath.errors.length(), 1.0);
  Client nobody("ws://127.0.0.1:1/ws");
  test::ok(runUntil([&] { return nobody.closed; }, 5000), "closed");
  test::equal(nobody.errors.length(), 1.0);
  Client secure("wss://127.0.0.1:1/ws");
  test::ok(runUntil([&] { return secure.closed; }, 5000), "closed");
  test::match(secure.errors[0], "TLS");
}

CL_TEST("websocket: closing while connecting") {
  EchoServer server;
  server.start();
  Client c(server.url());
  c.ws->close();
  test::ok(runUntil([&] { return c.closed; }, 5000), "closed");
  test::deepEqual(c.errors, base::Array<std::string>{"WebSocket was closed before the connection was established"});
}

CL_TEST("websocket: after a broken frame the connection closes as soon as the other side ends, without busy polling") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  const std::clock_t cpu = std::clock();
  // An unmasked text frame, which a client must not send, then a close frame that is not taken any more. The server
  // answers with 1002 and ends its side; the raw client ends on that.
  raw->send(std::string("\x81\x02hi", 4) + std::string("\x88\x82\0\0\0\0\x03\xe8", 8));
  test::ok(runUntil([&] { return server.closeCodes.length() == 1; }, 1000), "closed within a second");
  const double cpuMs = static_cast<double>(std::clock() - cpu) * 1000.0 / static_cast<double>(CLOCKS_PER_SEC);
  test::ok(cpuMs < 500, "the processor was not kept busy (" + std::to_string(cpuMs) + " ms)");
  test::ok(raw->got.find(std::string("\x88\x02\x03\xea", 4)) != std::string::npos, "the close frame said 1002");
  test::deepEqual(server.errors, base::Array<std::string>{"MASK must be set"});
  test::equal(server.closeCodes[0], CLOSE_ABNORMAL);
}

CL_TEST("websocket: a sender of tiny frames does not hold up another connection") {
  EchoServer server;
  server.start();
  const auto flood = RawClient::open(server.http);
  test::ok(runUntil([&] { return flood->upgraded(); }, 5000), "upgraded");
  // The flood keeps the system's buffers full: 64 KiB of 6-byte frames whenever less than 4 MiB wait to be sent.
  const std::string block = emptyFrames(64 * 1024 / 6);
  const auto pump = setInterval(
      [flood, block] {
        while (flood->isOpen() && flood->buffered() < 64 * block.size()) flood->send(block);
      },
      1);
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  double slowest = 0;
  double answers = 0;
  const double until = now() + 1000;
  while (now() < until) {
    const double sent = now();
    c.ws->send("probe " + std::to_string(static_cast<int>(answers)));
    test::ok(runUntil([&] { return c.messages.length() == answers + 1; }, 10000), "answered");
    answers++;
    slowest = std::max(slowest, now() - sent);
  }
  clearInterval(pump);
  test::ok(server.empties > 100000, "the tiny frames were taken meanwhile (" + std::to_string(server.empties) + ")");
  test::ok(slowest < 50, "every answer within 50 ms (the slowest took " + std::to_string(slowest) + " ms)");
  flood->end();
}

CL_TEST("websocket: a client that pings and never reads cannot fill the server's memory with pongs") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  raw->reading = false;
  // 32 MiB of pings, more than the system's buffers on both ends hold; then an empty text, counted once all are taken.
  const std::string block = fullPings(64 * 1024 / 131);
  std::size_t blocks = 32 * 1024 * 1024 / block.size();
  const auto pump = setInterval(
      [raw, block, &blocks] {
        while (raw->isOpen() && blocks > 0 && raw->buffered() < 4 * block.size()) {
          raw->send(block);
          if (--blocks == 0) raw->send(std::string("\x81\x80\x11\x22\x33\x44", 6));
        }
      },
      1);
  test::ok(runUntil([&] { return server.empties == 1; }, 60000), "the server took every ping");
  clearInterval(pump);
  test::equal(server.sockets.length(), 1.0);
  const double backlog = server.sockets[0]->bufferedAmount();
  test::ok(backlog <= 64 * 1024 + 131, "the unsent pongs stay bounded (" + std::to_string(backlog) + " bytes)");
  test::equal(server.sockets[0]->readyState(), 1.0);
  raw->end();
}

CL_TEST("websocket: after a slowdown the latest waiting ping is answered and messages go on") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded() && server.sockets.length() == 1; }, 5000), "upgraded");
  const auto ws = server.sockets[0];
  raw->reading = false;
  // More than the system's buffers on both ends hold, so that the server's own buffer stays above the pong limit.
  const std::string update(1024 * 1024, 'u');
  for (int i = 0; i < 32; i++) ws->sendBinary(update);
  test::ok(ws->bufferedAmount() > 1024 * 1024, "the connection is backed up");
  // Two pings, then an empty text, counted once both are taken.
  raw->send(std::string("\x89\x83\0\0\0\0old", 9) + std::string("\x89\x83\0\0\0\0new", 9) + emptyFrames(1));
  test::ok(runUntil([&] { return server.empties == 1; }, 5000), "the server took both pings");
  test::ok(ws->bufferedAmount() > 1024 * 1024, "the connection is still backed up");
  raw->reading = true;
  const std::string pong("\x8a\x03new", 5);
  test::ok(runUntil([&] { return raw->got.find(pong) != std::string::npos; }, 20000), "the latest ping is answered");
  test::ok(raw->got.find(std::string("\x8a\x03old", 5)) == std::string::npos, "the earlier ping is not");
  ws->send("next update");
  test::ok(runUntil([&] { return raw->got.ends_with("next update"); }, 5000), "messages go on");
  test::equal(raw->got.find(pong), raw->got.rfind(pong), "one pong for one ping");
  test::equal(ws->readyState(), WebSocket::OPEN);
  raw->end();
}

}  // namespace cl::net
