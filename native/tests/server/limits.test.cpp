// The match server on a public address: what one address may use, what the machine can take on, what is ended because
// nobody uses it, what the operator sees of it, and how the server ends. A proxy in front is played by the header it
// would send: `at(server, address, name)` is a player whose address the proxy passed on.
#include <string>

#include "base/test.h"
#include "net/http.h"
#include "net/loop.h"
#include "server/callers.h"
#include "server/server.h"
#include "server/session.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {

static const std::string ANNA = "192.0.2.1";
static const std::string BEN = "192.0.2.2";

static base::Ref<ServerOptions> behindProxy(base::Ref<LimitsPatch> limits, base::Array<std::string> lines) {
  return base::make<ServerOptions>({.port = 0,
                                    .speed = 5,
                                    .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
                                    .limits = limits,
                                    .log = [lines](std::string line) { lines.push(line); },
                                    .trustProxy = true});
}

static base::Ref<TestClient> at(base::Ref<RunningServer> server, std::string address, std::string name = "Tester") {
  return connect(server->wsUrl, name, base::none, true, address);
}

/** A connection from this address that says nothing; whether it was let in. */
static base::Ref<TestClient> silent(base::Ref<RunningServer> server, std::string address) {
  const auto c = base::create<TestClient>(server->wsUrl, address);
  c->listen();
  c->until([&] { return c->closed || c->ws->readyState() == net::WebSocket::OPEN; }, 5000, "in or refused");
  return c;
}

static void create(base::Ref<TestClient> c, std::string mode = "1v1") {
  c->send(json({{"t", "create"}, {"mode", mode}, {"map", "backstreet"}}));
}

static void openRoom(base::Ref<TestClient> c, std::string mode = "1v1") {
  create(c, mode);
  c->until([&] { return c->room != base::none; }, 5000, "a room");
}

static void startMatch(base::Ref<TestClient> c) {
  c->send(json({{"t", "start"}}));
  c->until([&] { return c->views.length() > 0; }, 10000, "a match");
}

static std::string lastDetail(base::Ref<TestClient> c) {
  return c->last("error")["detail"].isString() ? c->last("error")["detail"].asString() : "";
}

/** Runs a test against a server and closes the server however the test ends. */
static void with(base::Ref<ServerOptions> options, base::Fn<void(base::Ref<RunningServer> server)> body) {
  const auto server = startServer(options);
  try {
    body(server);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("callers: an address counts as itself, an IPv6 address as its /64, anything else as none") {
  test::equal(addressGroup("192.0.2.1"), "192.0.2.1");
  test::equal(addressGroup(" 192.0.2.1:4711 "), "192.0.2.1");
  test::equal(addressGroup("::ffff:192.0.2.1"), "192.0.2.1");
  test::equal(addressGroup("::ffff:c000:201"), "192.0.2.1");
  test::equal(addressGroup("2001:db8:1:2:3:4:5:6"), "2001:db8:1:2::/64");
  test::equal(addressGroup("2001:DB8:1:2::9"), "2001:db8:1:2::/64");
  test::equal(addressGroup("[2001:db8:1:2::9]:4711"), "2001:db8:1:2::/64");
  test::equal(addressGroup("2001:db8::1"), "2001:db8:0:0::/64");
  test::equal(addressGroup("fe80::1%eth0"), "fe80:0:0:0::/64");
  test::equal(addressGroup("::1"), "::1");
  for (const auto& none : base::Array<std::string>{"", "unknown", "256.1.1.1", "1.2.3", "01.2.3.4", "1::2::3", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9",
                                                   "g::1", ":::", "[::1", "12345::", "1:2:3:4:5:6:7::8", base::repeat("1", 500)})
    test::equal(addressGroup(none), "", none);
  test::ok(isLoopback("127.0.0.1") && isLoopback("127.9.9.9") && isLoopback("::1") && isLoopback("::ffff:127.0.0.1"));
  test::ok(!isLoopback("192.0.2.1") && !isLoopback("::2") && !isLoopback("localhost.example"));
}

CL_TEST("callers: the caller is the proxy's entry only if the operator says there is a proxy") {
  const auto from = [](std::string forwarded, bool trust) {
    const auto req = base::make<net::HttpRequest>({.method = "GET", .url = "/ws", .headers = {}, .body = "", .remoteAddress = "127.0.0.1"});
    if (!forwarded.empty()) req->headers.set("x-forwarded-for", forwarded);
    return callerAddress(req, trust);
  };
  test::equal(from("192.0.2.1", false), "127.0.0.1");
  test::equal(from("192.0.2.1", true), "192.0.2.1");
  test::equal(from("198.51.100.7, 192.0.2.1", true), "192.0.2.1", "what the caller wrote itself stands before the proxy's entry");
  test::equal(from("", true), "127.0.0.1");
  test::equal(from("192.0.2.1, nonsense", true), "127.0.0.1", "never an entry the proxy did not write");
}

CL_TEST("limits: connections per address, by the proxy's word; others still get in") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.maxAddressConnections = 2}), lines), [&](auto server) {
    const auto a = silent(server, ANNA);
    const auto b = silent(server, "203.0.113.9, " + ANNA);
    const auto c = silent(server, "203.0.113.10, " + ANNA);
    test::ok(!a->closed && !b->closed, "two are let in");
    test::ok(c->closed, "the third is refused, whatever it claims to be");
    test::ok(!silent(server, BEN)->closed, "another address is let in");
    const auto v6 = silent(server, "2001:db8:1:2::1");
    const auto v6b = silent(server, "2001:db8:1:2::2");
    test::ok(!v6->closed && !v6b->closed && silent(server, "2001:db8:1:2:ffff::3")->closed, "one /64 is one address");
    a->ws->terminate();
    a->until([&] { return a->closed && !silent(server, ANNA)->closed; }, 5000, "a closed connection counts no more");
    test::equal(lines.filter([](const std::string& l) { return base::includes(l, "too many connections from " + ANNA); }).length(), 1,
                "one line, however many are refused");
  });
}

CL_TEST("limits: without --trust-proxy the header counts for nothing, and the operator is told") {
  const base::Array<std::string> lines;
  const auto options = behindProxy(base::make<LimitsPatch>({.maxAddressConnections = 1}), lines);
  options->trustProxy = false;
  with(options, [&](auto server) {
    const auto a = silent(server, ANNA);
    test::ok(!a->closed && silent(server, BEN)->closed, "both are the proxy's address");
    test::equal(lines.filter([](const std::string& l) { return base::includes(l, "--trust-proxy is not set"); }).length(), 1);
  });
}

CL_TEST("limits: a party of eight behind one address plays: together, and in rooms of their own") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({}), lines), [&](auto server) {
    const base::Array<base::Ref<TestClient>> party;
    for (double i = 0; i < 8; i++) party.push(at(server, ANNA, base::cat("P", i)));
    party[0]->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    party[0]->until([&] { return party[0]->room != base::none; });
    for (double i = 1; i < 8; i++) party[i]->send(json({{"t", "join"}, {"code", party[0]->room->code}}));
    for (const auto& p : party) p->until([&] { return p->room && p->room->you.has(); }, 5000, "a seat for everybody");
    party[0]->send(json({{"t", "start"}}));
    for (const auto& p : party) p->until([&] { return p->views.length() > 0; }, 20000, "everybody plays");
    // Everybody's connection drops and comes back at once.
    for (const auto& p : party) p->ws->terminate();
    for (double i = 0; i < 8; i++) {
      const auto back = connect(server->wsUrl, base::cat("P", i), party[i]->token, true, ANNA);
      back->until([&] { return back->start && back->start->seat == party[i]->start->seat; }, 10000, "the same seat");
      party.set(i, back);
    }
    for (const auto& p : party) p->send(json({{"t", "leave"}}));
    for (const auto& p : party) p->until([&] { return !p->last("lobby").isUndefined(); }, 5000, "out of the room");
    for (const auto& p : party) p->room = base::none;
    for (const auto& p : party) openRoom(p);
    for (const auto& p : party) startMatch(p);
    test::equal(server->rooms().length(), 8, "eight quick matches at once");
    for (const auto& p : party) test::deepEqual(p->errors(), base::Array<std::string>{});
  });
}

CL_TEST("limits: a connection that never says hello is closed; one that did stays") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.helloMs = 1000}), lines), [&](auto server) {
    const auto quiet = silent(server, ANNA);
    const auto wrong = silent(server, ANNA);
    wrong->send(json({{"t", "hello"}, {"v", 1}, {"name", "Old"}}));
    const auto player = at(server, ANNA);
    quiet->until([&] { return quiet->closed && wrong->closed; }, 5000, "both without a session are closed");
    test::equal(quiet->closeCode, 1008);
    sleep(1500);
    test::ok(!player->closed);
  });
}

CL_TEST("limits: connect, hello, disconnect in a loop does not fill the table of sessions") {
  const base::Array<std::string> lines;
  const auto limits = base::make<LimitsPatch>({.maxConnections = 6, .lobbyGraceMs = 100, .addressSessionsPerMinute = 8});
  with(behindProxy(limits, lines), [&](auto server) {
    for (double i = 0; i < 20; i++) {
      const auto c = silent(server, ANNA);
      c->send(json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", "x"}}));
      c->until([&] { return c->token != "" || c->errors().length() > 0; }, 5000, "an answer");
      test::equal(c->token != "", i < 8, base::cat("round ", i));
      if (i >= 8) test::deepEqual(c->errors(), base::Array<std::string>{"rateLimited"});
      c->close();
      c->until([&] { return c->closed; });
    }
    const auto other = at(server, BEN);
    sleep(300);
    test::equal(server->sessions(), 1, "another player got in, and the abandoned sessions are gone");
  });
}

CL_TEST("limits: a session without a room goes soon after its connection; a seat in a match waits") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.lobbyGraceMs = 100}), lines), [&](auto server) {
    const auto a = at(server, ANNA, "A");
    const auto b = at(server, BEN, "B");
    openRoom(a);
    startMatch(a);
    a->ws->terminate();
    b->ws->terminate();
    sleep(600);
    test::equal(server->sessions(), 1, "only the player of the match is kept");
    const auto back = connect(server->wsUrl, "A", a->token, true, ANNA);
    back->until([&] { return back->start && back->start->seat == a->start->seat; }, 5000, "the seat was kept");
  });
}

CL_TEST("limits: rooms per address") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.maxAddressRooms = 2}), lines), [&](auto server) {
    const auto a = at(server, ANNA);
    const auto b = at(server, ANNA);
    const auto c = at(server, ANNA);
    openRoom(a);
    openRoom(b);
    create(c);
    c->until([&] { return c->errors().includes("serverFull"); }, 5000, "the third room is refused");
    openRoom(at(server, BEN));
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); });
    openRoom(c);
  });
}

CL_TEST("limits: whoever tries out room codes is stopped, also before a code that fits") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.addressWrongCodesPerMinute = 5}), lines), [&](auto server) {
    const auto host = at(server, ANNA, "Host");
    openRoom(host);
    const auto guess = json({{"t", "join"}, {"code", host->room->code == "AAAA" ? "BBBB" : "AAAA"}});
    const auto thief = at(server, BEN);
    for (double i = 0; i < 10; i++) thief->send(guess);
    thief->until([&] { return thief->errors().length() == 10; }, 5000, "ten answers");
    test::deepEqual(thief->errors().slice(0, 6),
                    base::Array<std::string>{"unknownRoom", "unknownRoom", "unknownRoom", "unknownRoom", "unknownRoom", "rateLimited"});
    const auto again = at(server, BEN);
    again->send(json({{"t", "join"}, {"code", host->room->code}}));
    again->until([&] { return again->errors().length() == 1; }, 5000, "an answer");
    test::deepEqual(again->errors(), base::Array<std::string>{"rateLimited"}, "a new connection does not help");
    const auto friendly = at(server, "192.0.2.3");
    friendly->send(json({{"t", "join"}, {"code", host->room->code}}));
    friendly->until([&] { return friendly->room != base::none; }, 5000, "a friend elsewhere joins");
    test::equal(lines.filter([](const std::string& l) { return base::includes(l, "too many wrong room codes from " + BEN); }).length(), 1);
  });
}

CL_TEST("limits: a match beyond the capacity is refused with serverFull and starts once there is room") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.maxSeats = 6, .maxAddressSeats = 4}), lines), [&](auto server) {
    const auto a = at(server, ANNA);
    const auto b = at(server, ANNA);
    const auto c = at(server, ANNA);
    const auto d = at(server, BEN);
    const auto e = at(server, "192.0.2.3");
    for (const auto& p : {a, b, c, d, e}) openRoom(p);
    startMatch(a);
    startMatch(b);
    c->send(json({{"t", "start"}}));
    c->until([&] { return c->errors().includes("serverFull"); }, 5000, "the address has its share");
    test::ok(base::includes(lastDetail(c), "your address"), lastDetail(c));
    startMatch(d);
    e->send(json({{"t", "start"}}));
    e->until([&] { return e->errors().includes("serverFull"); }, 5000, "the server is full");
    test::ok(e->room->state == protocol::RoomInfoState::lobby, "the room stays");
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); });
    startMatch(e);
  });
}

CL_TEST("limits: messages that every member of a room is told about are bounded per address") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.addressRoomChangesPerMinute = 100}), lines), [&](auto server) {
    const auto a = at(server, ANNA);
    openRoom(a);
    for (double i = 0; i < 30; i++) a->send(json({{"t", "seat"}, {"seat", nullptr}}));
    a->flush();
    test::ok(a->count("room") > 1 && a->count("room") < 10, base::cat(a->count("room"), " broadcasts"));
    test::ok(a->errors().includes("rateLimited"));
  });
}

CL_TEST("idle: a room nobody uses is closed and its members are told; pings are no use, a choice is") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.idleRoomMs = 1500}), lines), [&](auto server) {
    const auto idle = at(server, ANNA);
    const auto busy = at(server, BEN);
    openRoom(idle);
    openRoom(busy);
    idle->until(
        [&] {
          idle->send(json({{"t", "ping"}, {"c", 1}}));
          busy->send(json({{"t", "figure"}, {"figure", "lux"}}));
          sleep(50);
          return !idle->last("lobby").isUndefined() && !idle->last("error").isUndefined();
        },
        5000, "the idle room is closed");
    test::ok(base::includes(lastDetail(idle), "The room was closed"), lastDetail(idle));
    test::ok(!idle->closed, "the player stays connected");
    test::equal(server->rooms().length(), 1);
    test::equal(server->rooms()[0]->code, busy->room->code);
  });
}

CL_TEST("idle: a match without a player who does anything is ended; the room stays") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.idleMatchMs = 1500}), lines), [&](auto server) {
    const auto idle = at(server, ANNA);
    const auto busy = at(server, BEN);
    openRoom(idle);
    openRoom(busy);
    startMatch(idle);
    startMatch(busy);
    idle->until(
        [&] {
          busy->cmd(json({{"type", "stop"}}));
          sleep(50);
          return idle->room && idle->room->state == protocol::RoomInfoState::lobby && !idle->last("error").isUndefined();
        },
        5000, "the idle match is ended");
    test::ok(base::includes(lastDetail(idle), "The match was ended"), lastDetail(idle));
    test::equal(server->rooms().filter([](base::Ref<Room> r) { return r->match.has(); }).length(), 1, "the other match goes on");
  });
}

CL_TEST("abuse: a flood is one line in the log, with the address") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({.maxDrops = 50}), lines), [&](auto server) {
    const auto evil = silent(server, ANNA);
    for (double i = 0; i < 5000; i++) evil->sendRaw("");
    evil->until([&] { return evil->closed; }, 10000, "the flooder is closed");
    test::equal(evil->closeCode, 1008);
    test::deepEqual(lines, base::Array<std::string>{base::cat("closing a connection from ", ANNA, " that keeps exceeding the message rate")});
  });
}

namespace {
/** A socket whose other end takes nothing. */
class StuckSocket : public net::WebSocket {
 public:
  double unsent = 0;
  double state = OPEN;
  double readyState() override { return state; }
  void send(const std::string& text) override { unsent += static_cast<double>(text.size()); }
  void sendBinary(const std::string& bytes) override { send(bytes); }
  double bufferedAmount() override { return unsent; }
  void ping() override {}
  void close(double /*code*/, const std::string& /*reason*/) override { state = CLOSING; }
  void terminate() override { state = CLOSED; }
  void onOpen(base::Fn<void()> /*fn*/) override {}
  void onMessage(base::Fn<void(std::string data, bool isBinary)> /*fn*/) override {}
  void onPong(base::Fn<void()> /*fn*/) override {}
  void onClose(base::Fn<void(double code, std::string reason)> /*fn*/) override {}
  void onError(base::Fn<void(std::string message)> /*fn*/) override {}
  std::string remoteAddress() override { return ANNA; }
};
}  // namespace

CL_TEST("abuse: a client that never reads is dropped before its answers fill the memory") {
  const auto stuck = base::create<StuckSocket>();
  const auto s = base::create<Session>("token", "Stuck");
  s->socket = base::Ref<net::WebSocket>(stuck);
  for (double i = 0; i < 200000 && stuck->state == net::WebSocket::OPEN; i++)
    s->send(base::make<protocol::ServerMessageError>({.code = protocol::ErrorCode::internal, .detail = "x"}));
  test::equal(stuck->state, net::WebSocket::CLOSED);
  test::ok(stuck->unsent < MAX_UNSENT_BYTES + 1000, base::cat(stuck->unsent, " bytes"));
}

CL_TEST("names: two members of a room never look the same") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({}), lines), [&](auto server) {
    const auto host = at(server, ANNA, "A name of 16 chr");
    openRoom(host, "2v2");
    const base::Array<base::Ref<TestClient>> others;
    for (double i = 0; i < 2; i++) {
      const auto c = at(server, BEN, "A name of 16 chr");
      c->send(json({{"t", "join"}, {"code", host->room->code}}));
      c->until([&] { return c->room != base::none; });
      others.push(c);
    }
    const auto names = [&] {
      return host->room->seats.filter([](auto s) { return s->human.has(); }).map([](auto s) { return s->human->name; }).slice().sort();
    };
    host->until([&] { return names().length() == 3; });
    test::deepEqual(names(), base::Array<std::string>{"A name of 16 (2)", "A name of 16 (3)", "A name of 16 chr"});
    test::equal(host->room->hostName, "A name of 16 chr");
    others[0]->send(json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", "Neo"}}));
    host->until([&] { return names().includes("Neo"); }, 5000, "a new name");
    host->send(json({{"t", "start"}}));
    host->until([&] { return host->start != base::none; });
    test::deepEqual(host->start->roster.filter([](auto e) { return !e->bot.has(); }).map([](auto e) { return e->name; }).slice().sort(),
                    base::Array<std::string>{"A name of 16 (3)", "A name of 16 chr", "Neo"}, "the same names in the match");
  });
}

CL_TEST("status: numbers for this machine, nothing for others, nobody's name") {
  const base::Array<std::string> lines;
  const auto options = behindProxy(base::make<LimitsPatch>({}), lines);
  with(options, [&](auto server) {
    const auto a = at(server, ANNA, "Annabella");
    openRoom(a);
    startMatch(a);
    const auto r = net::awaitFetch(server->httpUrl + "status");
    test::equal(r->status, 200);
    const auto status = base::Json::parse(r->body);
    test::equal(status["state"], "running");
    test::equal(status["connections"], 1);
    test::equal(status["rooms"], 1);
    test::equal(status["matches"], 1);
    test::equal(status["seats"], 2);
    test::equal(status["maxSeats"], 32);
    test::ok(status["lateTicks"].isNumber() && status["lateResets"].isNumber());
    test::ok(!base::includes(r->body, "Annabella") && !base::includes(r->body, ANNA) && !base::includes(r->body, a->room->code), r->body);
    const auto forwarded = base::make<net::FetchInit>({.headers = base::Record<std::string>{{"X-Forwarded-For", ANNA}}});
    test::equal(net::awaitFetch(server->httpUrl + "status", forwarded)->status, 404, "through the proxy");
    test::equal(net::awaitFetch(server->httpUrl + "healthz", forwarded)->body, "ok\n");
  });
  options->publicStatus = true;
  with(options, [&](auto server) {
    const auto forwarded = base::make<net::FetchInit>({.headers = base::Record<std::string>{{"X-Forwarded-For", ANNA}}});
    test::equal(net::awaitFetch(server->httpUrl + "status", forwarded)->status, 200);
  });
}

CL_TEST("status: a machine that is too slow for its matches says so, in the numbers and in the log") {
  const base::Array<std::string> lines;
  const auto clock = base::create<ManualClock>();
  const auto options = behindProxy(base::make<LimitsPatch>({.heartbeatMs = 1500}), lines);
  options->speed = 1;
  options->clock = clock;
  with(options, [&](auto server) {
    const auto numbers = [&] {
      return base::Json::parse(net::awaitFetch(server->httpUrl + "status")->body);
    };
    const auto a = at(server, ANNA);
    openRoom(a);
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running; }, 10000, "the clock");
    clock->advance(1000);
    test::equal(numbers()["lateTicks"], 0);
    clock->stall(1000);
    test::equal(numbers()["lateResets"], 1);
    test::ok(numbers()["lateTicks"].asNumber() >= 20, base::cat(numbers()["lateTicks"].asNumber(), " late ticks"));
    const auto said = [&] {
      return lines.filter([](const std::string& l) { return base::includes(l, "too slow for the matches running"); }).length();
    };
    a->until([&] { return said() == 1; }, 5000, "a line in the log");
    sleep(2000);
    test::equal(said(), 1, "once, not at every look");
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); });
    test::equal(numbers()["lateResets"], 1, "matches that ended still count");
  });
}

CL_TEST("shutdown: nothing new, running matches to their end, then everybody is told") {
  const base::Array<std::string> lines;
  with(behindProxy(base::make<LimitsPatch>({}), lines), [&](auto server) {
    const auto a = at(server, ANNA, "A");
    const auto b = at(server, BEN, "B");
    const auto c = at(server, "192.0.2.3", "C");
    openRoom(a);
    startMatch(a);
    openRoom(b);
    double done = 0;
    server->shutdown(60000, [&] { done++; });
    b->send(json({{"t", "start"}}));
    create(c);
    for (const auto& p : {b, c}) {
      p->until([&] { return p->errors().includes("serverFull"); }, 5000, "nothing new starts");
      test::ok(base::includes(lastDetail(p), "about to restart"), lastDetail(p));
    }
    const auto late = silent(server, "192.0.2.4");
    late->send(json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", "Late"}}));
    late->until([&] { return late->errors().includes("serverFull"); }, 5000, "no new player");
    test::equal(net::awaitFetch(server->httpUrl + "healthz")->status, 503);
    a->ws->terminate();
    const auto back = connect(server->wsUrl, "A", a->token, true, ANNA);
    back->until([&] { return back->start != base::none; }, 5000, "a player of the running match comes back");
    const auto before = back->views.length();
    back->until([&] { return back->views.length() > before + 3; }, 5000, "the match goes on");
    test::ok(!b->closed && done == 0);
    back->send(json({{"t", "leave"}}));
    back->until([&] { return back->closed && b->closed && c->closed; }, 5000, "the last match ended: everybody is let go");
    for (const auto& p : {back, b, c}) {
      test::equal(p->closeCode, 1001);
      test::ok(base::includes(p->closeReason, "restarting"), p->closeReason);
    }
    back->until([&] { return done == 1; }, 5000, "done");
  });
}

CL_TEST("shutdown: matches end when their time is over, or when it is asked for again") {
  for (const bool again : {false, true}) {
    const base::Array<std::string> lines;
    with(behindProxy(base::make<LimitsPatch>({}), lines), [&](auto server) {
      const auto a = at(server, ANNA, "A");
      openRoom(a);
      startMatch(a);
      bool done = false;
      const double started = base::nowMs();
      server->shutdown(again ? 60000 : 500, [&] { done = true; });
      sleep(200);
      test::ok(!a->closed && server->rooms()[0]->match.has(), "the match has its time");
      if (again) server->shutdown(60000, [] {});
      a->until([&] { return a->closed && done; }, 5000, "the end");
      test::ok(again || base::nowMs() - started >= 500);
      test::equal(a->closeCode, 1001);
      test::ok(!a->last("lobby").isUndefined(), "out of the room first, as when a host ends a game");
    });
  }
}

}  // namespace cl::server
