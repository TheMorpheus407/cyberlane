// native/net against a client that wants to harm the server: one that never reads, never ends, never finishes what it
// began, or sends more than anybody has a use for. Whatever it does, the server holds a bounded amount for it, for a
// bounded time, and the others are served meanwhile.
#include <algorithm>
#include <ctime>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

#include "base/test.h"
#include "net/http.h"
#include "net/loop.h"
#include "net/stream.h"
#include "net/websocket.h"
#include "tests/net/helpers.h"

namespace cl::net {

namespace {

constexpr std::string_view HEALTH_REQUEST = "GET /healthz HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";

/** The processor time this process has used. std::clock() counts the time on the wall on Windows. */
double cpuMs() {
#ifdef _WIN32
  FILETIME created{}, ended{}, kernel{}, user{};
  GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user);
  const auto ms = [](const FILETIME& t) {
    return (static_cast<double>(t.dwHighDateTime) * 4294967296.0 + static_cast<double>(t.dwLowDateTime)) / 10000.0;
  };
  return ms(kernel) + ms(user);
#else
  return static_cast<double>(std::clock()) * 1000.0 / static_cast<double>(CLOCKS_PER_SEC);
#endif
}

/** One masked frame of a client; the mask is zero, so that the payload goes out as it is. */
std::string clientFrame(int opcode, const std::string& payload) {
  std::string frame(1, static_cast<char>(0x80 | opcode));
  frame.push_back(static_cast<char>(0x80 | payload.size()));
  return frame + std::string(4, '\0') + payload;
}

/** The payloads of the frames with this opcode in what a server sent after its handshake (short frames only). */
base::Array<std::string> serverFrames(const std::string& got, int opcode) {
  base::Array<std::string> payloads{};
  std::size_t at = got.find("\r\n\r\n") + 4;
  while (at + 2 <= got.size()) {
    const auto length = static_cast<std::size_t>(got[at + 1]);
    if ((got[at] & 0x0f) == opcode) payloads.push(got.substr(at + 2, length));
    at += 2 + length;
  }
  return payloads;
}

std::size_t countOf(const std::string& text, std::string_view part) {
  std::size_t n = 0;
  for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) n++;
  return n;
}

}  // namespace

// ---- WebSockets -------------------------------------------------------------------------------------------------------

CL_TEST("hostile: a client that never reads is dropped once too much waits for it") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  raw->reading = false;
  const auto ws = server.sockets[0];
  const std::string text(64 * 1024, 'x');
  double most = 0;
  for (int i = 0; i < 1024 && ws->readyState() == WebSocket::OPEN; i++) {
    ws->send(text);
    most = std::max(most, ws->bufferedAmount());
    runOnce(0);
  }
  test::equal(ws->readyState(), WebSocket::CLOSED);
  test::ok(most > DEFAULT_MAX_BUFFERED, "not before the limit");
  test::ok(most <= DEFAULT_MAX_BUFFERED + 64 * 1024 + 10, "never more than one frame above the limit (" + std::to_string(most) + " bytes)");
  test::ok(runUntil([&] { return server.closeCodes.length() == 1; }, 5000), "the server was told");
  test::equal(server.closeCodes[0], CLOSE_ABNORMAL);
  test::deepEqual(server.errors, base::Array<std::string>{"Too much output is waiting to be read"});
  raw->end();
}

CL_TEST("hostile: a slow client that reads in the end keeps its connection and gets everything") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  raw->reading = false;
  const auto ws = server.sockets[0];
  const std::string text(64 * 1024, 'x');
  std::size_t sent = raw->got.size();
  while (ws->bufferedAmount() < 1536.0 * 1024) {
    ws->send(text);
    sent += text.size() + 10;
    runOnce(0);
  }
  runFor(200);
  raw->reading = true;
  test::ok(runUntil([&] { return raw->got.size() == sent; }, 10000), "everything arrived");
  test::equal(ws->readyState(), WebSocket::OPEN);
  raw->end();
}

CL_TEST("hostile: many pings at once get one pong, to the latest") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  std::string pings;
  for (int i = 0; i < 10; i++) pings += clientFrame(0x9, "ping " + std::to_string(i));
  raw->send(pings);
  runFor(100);
  test::deepEqual(serverFrames(raw->got, 0xA), base::Array<std::string>{"ping 9"});
  raw->send(clientFrame(0x9, "once more"));
  test::ok(runUntil([&] { return serverFrames(raw->got, 0xA).length() == 2; }, 5000), "the next one is answered as well");
  test::equal(server.sockets[0]->readyState(), WebSocket::OPEN);
  raw->end();
}

CL_TEST("hostile: a flood of pings or pongs whose sender reads is closed with 1008") {
  for (const int opcode : {0x9, 0xA}) {
    EchoServer server;
    server.start();
    const auto raw = RawClient::open(server.http);
    test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
    std::string block;
    for (int i = 0; i < 1000; i++) block += clientFrame(opcode, "");
    raw->send(block);
    test::ok(runUntil([&] { return server.closeCodes.length() == 1; }, 2000), "closed");
    test::ok(serverFrames(raw->got, 0xA).length() <= 1, "no flood of answers");
    test::deepEqual(serverFrames(raw->got, 0x8), base::Array<std::string>{std::string("\x03\xf0", 2)});
    test::deepEqual(server.errors, base::Array<std::string>{"Too many control frames"});
  }
}

CL_TEST("hostile: only the pong to the latest ping counts, and only once") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  raw->send(clientFrame(0xA, "") + clientFrame(0xA, "alive"));
  runFor(50);
  test::equal(server.pongs, 0.0, "nobody asked");
  server.sockets[0]->ping();
  test::ok(runUntil([&] { return serverFrames(raw->got, 0x9).length() == 1; }, 5000), "pinged");
  const std::string payload = serverFrames(raw->got, 0x9)[0];
  test::ok(payload.size() >= 8, "a payload nobody can guess");
  raw->send(clientFrame(0xA, "") + clientFrame(0xA, std::string(payload.size(), '\0')));
  runFor(50);
  test::equal(server.pongs, 0.0, "not the ping's payload");
  raw->send(clientFrame(0xA, payload) + clientFrame(0xA, payload));
  test::ok(runUntil([&] { return server.pongs > 0; }, 5000), "the answer counts");
  runFor(50);
  test::equal(server.pongs, 1.0);
  server.sockets[0]->ping();
  test::ok(runUntil([&] { return serverFrames(raw->got, 0x9).length() == 2; }, 5000), "pinged again");
  test::notEqual(serverFrames(raw->got, 0x9)[1], payload);
  raw->end();
}

CL_TEST("hostile: after a policy close no message arrives any more, and a client that stays is dropped") {
  EchoServer server;
  server.start();
  const auto raw = RawClient::open(server.http);
  raw->holding = true;
  test::ok(runUntil([&] { return raw->upgraded(); }, 5000), "upgraded");
  raw->send(clientFrame(0x1, "close-1008") + emptyFrames(100));
  const double start = now();
  const auto pump = setInterval([raw] { raw->send(emptyFrames(100)); }, 10);
  test::ok(runUntil([&] { return server.closeCodes.length() == 1; }, detail::Stream::LINGER_TIMEOUT + 2000), "dropped");
  clearInterval(pump);
  test::ok(now() - start >= detail::Stream::LINGER_TIMEOUT - 100, "it had time to read the close frame");
  test::equal(server.empties, 0.0);
  test::deepEqual(serverFrames(raw->got, 0x8), base::Array<std::string>{std::string("\x03\xf0", 2) + "rate limit"});
  raw->end();
}

CL_TEST("hostile: a client closed by policy sees code and reason") {
  EchoServer server;
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  c.ws->send("close-1008");
  test::ok(runUntil([&] { return c.closed && server.closeCodes.length() == 1; }, 2000), "closed on both ends");
  test::equal(c.code, CLOSE_POLICY);
  test::equal(c.reason, std::string("rate limit"));
}

// ---- HTTP connections -------------------------------------------------------------------------------------------------

CL_TEST("hostile: a refused connection is dropped although the client never ends it") {
  EchoServer server;
  server.start();
  EchoServer full;
  full.refuseWith = "503";
  full.start();
  const auto noKey = RawClient::open(server.http, "GET /ws HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n");
  const auto broken = RawClient::open(server.http, "nonsense\r\n\r\n");
  const auto last = RawClient::open(server.http, "GET /healthz HTTP/1.1\r\nConnection: close\r\n\r\n");
  const auto refused = RawClient::open(full.http);
  for (const auto& raw : {noKey, broken, last, refused}) raw->holding = true;
  test::ok(runUntil([&] { return !noKey->got.empty() && !broken->got.empty() && !last->got.empty() && !refused->got.empty(); }, 2000), "answered");
  test::equal(noKey->got.substr(0, 13), std::string("HTTP/1.1 400 "));
  test::equal(broken->got.substr(0, 13), std::string("HTTP/1.1 400 "));
  test::equal(last->got.substr(0, 13), std::string("HTTP/1.1 200 "));
  test::equal(refused->got.substr(0, 13), std::string("HTTP/1.1 503 "));
  test::equal(server.http->connections(), 3.0);
  test::equal(full.http->connections(), 1.0);
  test::ok(runUntil([&] { return server.http->connections() == 0 && full.http->connections() == 0; }, detail::Stream::LINGER_TIMEOUT + 2000),
           "all dropped");
  for (const auto& raw : {noKey, broken, last, refused}) raw->end();
}

CL_TEST("hostile: a long last answer has the request's time to arrive, not only the time to end") {
  // More than the system's buffers of both ends take.
  const std::string answer(32 * 1024 * 1024, 'x');
  const auto ask = [&](double requestTimeout, double readsAfter) {
    EchoServer server(base::make<HttpServerOptions>({.requestTimeout = requestTimeout}));
    server.http->onRequest([&](base::Ref<HttpRequest> /*req*/, base::Ref<HttpResponse> res) { res->end(answer); });
    server.start();
    const auto raw = RawClient::open(server.http, "GET /long HTTP/1.1\r\nConnection: close\r\n\r\n");
    raw->reading = false;
    runFor(readsAfter);
    raw->reading = true;
    test::ok(runUntil([&] { return raw->ended; }, 10000), "ended");
    return raw->got.size();
  };
  test::ok(ask(30000, detail::Stream::LINGER_TIMEOUT + 500) > answer.size(), "a client that was slow to read gets all of it");
  test::ok(ask(1000, 1500) < answer.size(), "one slower than the server allows does not");
}

CL_TEST("hostile: an upgrade nobody decides on ends with the request's time") {
  const auto http = createServer(base::make<HttpServerOptions>({.requestTimeout = 200.0}));
  base::Ref<Upgrade> undecided;
  http->onUpgrade([&](base::Ref<HttpRequest> /*req*/, base::Ref<Upgrade> up) { undecided = up; });
  http->listen(0, "127.0.0.1");
  const auto raw = RawClient::open(http);
  test::ok(runUntil([&] { return raw->ended; }, 2000), "closed");
  test::ok(undecided, "it was asked");
  bool accepted = false;
  undecided->accept([&](base::Ref<WebSocket> /*ws*/) { accepted = true; });
  test::equal(accepted, false);
  http->close();
}

CL_TEST("hostile: a WebSocket leaves nothing behind in the HTTP server") {
  EchoServer server;
  server.start();
  Client a(server.url());
  Client b(server.url());
  test::ok(runUntil([&] { return a.opened && b.opened; }, 5000), "opened");
  test::equal(server.http->connections(), 0.0);
}

CL_TEST("hostile: connections that only hold a place make room for the next one") {
  EchoServer server(base::make<HttpServerOptions>({.maxConnections = 3.0}));
  server.start();
  base::Array<base::Ref<RawClient>> silent{};
  // Without a request, with half of one, and one that stays although it was refused.
  for (const std::string request : {"", "GET / HTTP/1.1\r\n", "nonsense\r\n\r\n"}) {
    silent.push(RawClient::open(server.http, request));
    silent[silent.length() - 1]->holding = true;
    test::ok(runUntil([&] { return server.http->connections() == silent.length(); }, 2000), "taken");
  }
  test::ok(runUntil([&] { return !silent[2]->got.empty(); }, 2000), "refused");
  // Three places are held at any time, and still everybody who asks for something is served.
  for (int i = 0; i < 10; i++) {
    test::equal(awaitFetch(server.httpUrl("/healthz"))->status, 200.0);
    silent.push(RawClient::open(server.http, ""));
    runFor(10);
    test::ok(server.http->connections() <= 3, "never more than the limit");
  }
  Client player(server.url());
  test::ok(runUntil([&] { return player.opened; }, 2000), "a player is let in");
  for (const auto& raw : silent) raw->end();
}

CL_TEST("hostile: requests that are being answered keep their places, and one more connection is closed at once") {
  const auto http = createServer(base::make<HttpServerOptions>({.maxConnections = 2.0}));
  base::Array<base::Ref<HttpResponse>> pending{};
  http->onRequest([&](base::Ref<HttpRequest> /*req*/, base::Ref<HttpResponse> res) { pending.push(res); });
  http->listen(0, "127.0.0.1");
  const auto first = RawClient::open(http, HEALTH_REQUEST);
  const auto second = RawClient::open(http, HEALTH_REQUEST);
  test::ok(runUntil([&] { return pending.length() == 2; }, 2000), "asked");
  const auto third = RawClient::open(http, HEALTH_REQUEST);
  test::ok(runUntil([&] { return third->ended; }, 2000), "closed");
  test::equal(third->got, std::string());
  for (const auto& res : pending) res->end("done");
  test::ok(runUntil([&] { return first->got.find("done") != std::string::npos && second->got.find("done") != std::string::npos; }, 2000), "answered");
  const auto fourth = RawClient::open(http, HEALTH_REQUEST);
  test::ok(runUntil([&] { return pending.length() == 3; }, 2000), "an idle one made room");
  pending.splice(0);
  for (const auto& raw : {first, second, fourth}) raw->end();
  http->close();
  http->closeAllConnections();
}

CL_TEST("hostile: the limit for one address; a WebSocket handed out does not count") {
  EchoServer server(base::make<HttpServerOptions>({.maxConnectionsPerAddress = 1.0}));
  server.start();
  Client c(server.url());
  test::ok(runUntil([&] { return c.opened; }, 5000), "opened");
  const auto silent = RawClient::open(server.http, "");
  test::ok(runUntil([&] { return server.http->connections() == 1; }, 2000), "taken");
  test::throws([&] { awaitFetch(server.httpUrl("/healthz")); }, "fetch");
  test::equal(silent->ended, false);
  silent->end();
  test::ok(runUntil([&] { return server.http->connections() == 0; }, 2000), "ended");
  test::equal(awaitFetch(server.httpUrl("/healthz"))->status, 200.0);
}

#ifndef _WIN32
CL_TEST("hostile: without a free descriptor the listener waits instead of spinning, and goes on afterwards") {
  EchoServer server;
  server.start();
  // The connections wait with the operating system until the loop runs; then no descriptor is left to take them.
  base::Array<base::Ref<RawClient>> waiting{};
  for (int i = 0; i < 4; i++) waiting.push(RawClient::open(server.http, HEALTH_REQUEST));
  rlimit before{};
  test::equal(getrlimit(RLIMIT_NOFILE, &before), 0);
  const int next = dup(0);
  test::ok(next >= 0, "a descriptor");
  close(next);
  rlimit none = before;
  none.rlim_cur = static_cast<rlim_t>(next);
  test::equal(setrlimit(RLIMIT_NOFILE, &none), 0);
  const double cpu = cpuMs();
  runFor(1000);
  const double used = cpuMs() - cpu;
  test::equal(setrlimit(RLIMIT_NOFILE, &before), 0);
  test::equal(server.http->connections(), 0.0);
  test::ok(used < 200, "the processor was not kept busy (" + std::to_string(used) + " ms of 1000)");
  test::ok(runUntil([&] { return waiting.every([](const base::Ref<RawClient>& raw) { return raw->got.find("ok\n") != std::string::npos; }); }, 2000),
           "all are served once there are descriptors again");
  for (const auto& raw : waiting) raw->end();
}
#endif

CL_TEST("hostile: headers that trickle in are cut off when the time for them is up") {
  const auto http = createServer(base::make<HttpServerOptions>({.headerTimeout = 300.0}));
  http->listen(0, "127.0.0.1");
  const auto raw = RawClient::open(http, "GET / HTTP/1.1\r\nX: ");
  const auto drip = setInterval([raw] { raw->send("x"); }, 20);
  test::ok(runUntil([&] { return raw->ended; }, 1500), "closed although a byte came every 20 ms");
  clearInterval(drip);
  http->close();
}

CL_TEST("hostile: a server that did not ask for bodies refuses them before they come") {
  EchoServer server(base::make<HttpServerOptions>({}));
  server.start();
  for (const std::string framing : {"Content-Length: 1", "Transfer-Encoding: chunked"}) {
    const auto raw = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\n" + framing + "\r\n\r\n");
    test::ok(runUntil([&] { return raw->ended; }, 2000), "closed: " + framing);
    test::equal(raw->got.substr(0, 13), std::string("HTTP/1.1 413 "), framing);
  }
  const auto none = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
  test::ok(runUntil([&] { return none->ended; }, 2000), "closed");
  test::equal(none->got.substr(0, 13), std::string("HTTP/1.1 201 "));
}

CL_TEST("hostile: request lines without a method or an address, too many headers, an unknown coding") {
  EchoServer server;
  server.start();
  std::string lines;
  for (int i = 0; i < 101; i++) lines += "a:\r\n";
  const base::Array<base::Array<std::string>> cases{
      {"  HTTP/\r\n\r\n", "400"},
      {" / HTTP/1.1\r\n\r\n", "400"},
      {"GET  HTTP/1.1\r\n\r\n", "400"},
      {"GET / HTTP/1.1\r\n" + lines + "\r\n", "431"},
      {"GET / HTTP/1.1\r\nX: " + std::string(17 * 1024, 'x') + "\r\n\r\n", "431"},
      {"POST / HTTP/1.1\r\nTransfer-Encoding: gzip\r\n\r\n", "501"},
  };
  for (const auto& c : cases) {
    const auto raw = RawClient::open(server.http, c[0]);
    test::ok(runUntil([&] { return raw->ended; }, 2000), "closed: " + c[0].substr(0, 40));
    test::equal(raw->got.substr(0, 13), "HTTP/1.1 " + c[1] + " ", c[0].substr(0, 40));
  }
}

CL_TEST("hostile: requests sent ahead are answered one after the other, in order") {
  EchoServer server;
  server.start();
  std::string requests;
  for (int i = 0; i < 2000; i++) requests += HEALTH_REQUEST;
  const auto raw = RawClient::open(server.http, requests + "GET /last HTTP/1.1\r\nConnection: close\r\n\r\n");
  test::ok(runUntil([&] { return raw->ended; }, 20000), "closed after the last");
  test::equal(static_cast<double>(countOf(raw->got, "HTTP/1.1 200 OK\r\n")), 2000.0);
  test::ok(raw->got.rfind("HTTP/1.1 404 ") > raw->got.rfind("HTTP/1.1 200 "), "the last answer is the last request's");
}

CL_TEST("hostile: a client that sends requests and never reads the answers is stopped and dropped") {
  EchoServer server(base::make<HttpServerOptions>({.keepAliveTimeout = 500.0}));
  server.start();
  std::string block;
  while (block.size() < 64 * 1024) block += HEALTH_REQUEST;
  const auto raw = RawClient::open(server.http, block);
  raw->reading = false;
  std::size_t sent = block.size();
  const auto pump = setInterval(
      [&] {
        while (raw->isOpen() && raw->buffered() < 4 * block.size()) {
          raw->send(block);
          sent += block.size();
        }
      },
      1);
  test::ok(runUntil([&] { return raw->ended; }, 20000), "dropped");
  clearInterval(pump);
  // What was taken is what the system's buffers hold and little more; a server without a limit takes all of it.
  test::ok(sent < 64 * 1024 * 1024, "the server stopped reading (" + std::to_string(sent) + " bytes sent)");
}

CL_TEST("hostile: bytes that trickle in after many small chunks or a long header cost no more than any others") {
  EchoServer server;
  server.start();
  std::string chunks;
  for (int i = 0; i < 200000; i++) chunks += "1\r\nx\r\n";
  const auto chunked = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n" + chunks);
  const auto blanks = RawClient::open(server.http, "POST /api/x HTTP/1.1\r\nX: " + std::string(16000, ' ') + "\r\nContent-Length: 200\r\n\r\n");
  test::ok(runUntil([&] { return chunked->buffered() == 0 && blanks->buffered() == 0; }, 20000), "sent");
  runFor(200);
  const double cpu = cpuMs();
  for (int i = 0; i < 200; i++) {
    chunked->send("1\r\nx\r\n");
    blanks->send("x");
    runFor(1);
  }
  const double used = cpuMs() - cpu;
  chunked->send("0\r\n\r\n");
  test::ok(runUntil([&] { return !chunked->got.empty() && !blanks->got.empty(); }, 5000), "answered");
  test::ok(chunked->got.find("{\"got\":200200}") != std::string::npos, "the body is whole");
  test::ok(blanks->got.find("{\"got\":200}") != std::string::npos, "the other one too");
  test::ok(used < 100, "200 small packets each took little time (" + std::to_string(used) + " ms together)");
  chunked->end();
  blanks->end();
}

CL_TEST("hostile: a chunked body in every way it can be cut into packets") {
  EchoServer server;
  server.start();
  const std::string request = "POST /api/x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n5;a=b\r\nhello\r\nA\r\n0123456789\r\n0\r\nT: 1\r\n\r\n" +
                              std::string(HEALTH_REQUEST);
  for (std::size_t size = 1; size < request.size(); size += 7) {
    const auto raw = RawClient::open(server.http, "");
    for (std::size_t at = 0; at < request.size(); at += size) {
      raw->send(request.substr(at, size));
      runOnce(0);
      runOnce(0);
    }
    test::ok(runUntil([&] { return raw->got.find("ok\n") != std::string::npos; }, 5000), "the request after it is read too");
    test::ok(raw->got.find("{\"got\":15}") != std::string::npos, "packets of " + std::to_string(size));
    raw->end();
  }
}

}  // namespace cl::net
