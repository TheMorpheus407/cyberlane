// A broken or hostile client: garbage, oversized frames, binary frames, made-up fields and handles, floods. The
// server must answer with errors or close that one connection, keep every other client playing, and keep a log
// that still replays.
#include <filesystem>
#include <stdexcept>
#include <string>

#include "base/test.h"
#include "league/content.h"
#include "league/log.h"
#include "league/replay.h"
#include "protocol/messages.h"
#include "server/server.h"
#include "tests/server/helpers.h"

namespace cl::server {

static std::filesystem::path tmpdir();
static std::string mkdtempSync(std::filesystem::path prefix);
static void rmSync(std::string path);
static void quiet(std::string);

static std::filesystem::path tmpdir() {
  return std::filesystem::temp_directory_path();
}

static std::string mkdtempSync(std::filesystem::path prefix) {
  for (double i = 0;; i++) {
    const auto path = base::cat(prefix.string(), i);
    if (std::filesystem::create_directory(path)) return path;
  }
}

static void rmSync(std::string path) {
  std::filesystem::remove_all(path);
}

static void quiet(std::string) {}

CL_TEST("robustness: garbage before and after hello gets errors, never a crash") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .log = quiet}));
  try {
    const auto c = base::create<TestClient>(server->wsUrl);
    c->listen();
    c->opened();
    c->send(json({{"t", "join"}, {"code", "ABCD"}}));
    c->sendRaw("{not json");
    c->sendRaw(std::string{'\0', '\1', '\2', '\3'}, true);
    c->sendRaw(base::repeat("x", protocol::MAX_CLIENT_MESSAGE_BYTES + 10));
    c->send(json({{"t", "hello"}, {"v", 99}, {"name", "x"}}));
    c->until([&] { return c->errors().length() >= 5; }, 5000, "five errors");
    test::deepEqual(c->errors().slice(0, 5), base::Array<std::string>{"helloFirst", "badJson", "binary", "tooLarge", "version"});
    c->send(json({{"t", "hello"},
                  {"v", protocol::PROTOCOL_VERSION},
                  {"name", "<img src=x onerror=alert(1)>" + base::fromCharCode(0) + base::fromCharCode(0x202e)}}));
    c->until([&] { return c->token != ""; });
    test::equal(c->last("welcome")["name"], "<img src=x onerr", "names are cut and stripped; the client renders them as text");
    const base::Array<base::Json> hostile{
        json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", "again"}}),
        json({{"t", "cmd"}, {"n", 1}, {"cmd", json({{"type", "stop"}})}}),
        json({{"t", "start"}}),
        json({{"t", "seat"}, {"seat", 1}}),
        json({{"t", "config"}, {"mode", "1v1"}, {"map", "backstreet"}}),
        json({{"t", "create"}, {"mode", "__proto__"}, {"map", "district"}}),
        json({{"t", "create"}, {"mode", "constructor"}, {"map", "district"}}),
        json({{"t", "create"}, {"mode", "4v4"}, {"map", "constructor"}}),
        json({{"t", "join"}, {"code", "AAAA"}}),
        json({{"t", "ping"}, {"c", 1}, {"extra", true}}),
        base::JsonArray{1, 2, 3},
        "hello",
        nullptr,
    };
    for (const auto& m : hostile) c->sendRaw(m.stringify());
    c->sendRaw(base::repeat("[", 2000) + base::repeat("]", 2000));
    c->send(json({{"t", "ping"}, {"c", 5}}));
    c->until([&] { return !c->last("pong").isUndefined(); }, 5000, "pong after the garbage");
    test::equal(c->closed, false, "the connection survives bad messages");
    for (const auto& code : base::Array<std::string>{"badMessage", "notInRoom", "unknownMode", "unknownMap", "unknownRoom"}) {
      test::ok(c->errors().includes(code), code);
    }
    test::equal(server->rooms().length(), 0);
    for (const auto& r : c->received) {
      test::ok(r->msg["t"] != "error" || !base::RegExp(R"(\.ts:\d|\n\s+at )").test(r->raw), "no stack traces in errors");
    }

    const auto big = base::create<TestClient>(server->wsUrl);
    big->listen();
    big->opened();
    big->sendRaw(base::repeat("y", 64 * 1024));
    big->until([&] { return big->closed; }, 5000, "an oversized frame closes the connection");
    test::equal(big->closeCode, 1009);
    c->send(json({{"t", "ping"}, {"c", 6}}));
    c->until([&] { return c->received.some([](auto r) { return r->msg["t"] == "pong" && r->msg["c"] == 6; }); }, 5000, "others are unaffected");
    c->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("robustness: hostile commands and floods in a running match; the match, the other client and the log are fine") {
  const auto logDir = mkdtempSync(tmpdir() / "cyberlane-robust-");
  const auto server = startServer(base::make<ServerOptions>({.port = 0,
                                                             .speed = 3,
                                                             .logDir = base::Null<std::string>(logDir),
                                                             .limits = base::make<LimitsPatch>({.maxDrops = 300, .reconnectGraceMs = 300}),
                                                             .log = quiet}));
  try {
    const auto good = connect(server->wsUrl, "Good");
    good->send(json({{"t", "create"}, {"mode", "2v2"}, {"map", "backstreet"}}));
    good->until([&] { return good->room != base::none; });
    const auto evil = connect(server->wsUrl, "Evil");
    evil->send(json({{"t", "join"}, {"code", good->room->code}}));
    evil->until([&] { return evil->room && evil->room->you != base::none; });
    good->send(json({{"t", "start"}}));
    evil->until([&] { return evil->views.length() > 2; }, 5000, "evil plays");

    const base::Array<base::Json> bad{
        json({{"type", "move"}, {"x", "1"}, {"y", 2}}),
        json({{"type", "move"}, {"x", 1e300}, {"y", 2}}),
        json({{"type", "attack"}, {"target", -1}}),
        json({{"type", "attack"}, {"target", 1.5}}),
        json({{"type", "commit"}, {"build", json({{"augments", base::Json::parse(R"({"__proto__": {"polluted": 1}})")}})}}),
        json({{"type", "commit"}, {"build", json({{"augments", json({{"weapon", 1e9}})}})}}),
        json({{"type", "commit"}, {"build", "everything"}}),
        json({{"type", "teleport"}, {"x", 0}, {"y", 0}}),
        json({{"type", "stop"}, {"seat", 0}}),
    };
    for (const auto& cmd : bad) evil->send(json({{"t", "cmd"}, {"n", 1}, {"cmd", cmd}}));
    // Well-formed but against the rules: the core refuses them with the same reason a missing target gets.
    evil->cmd(json({{"type", "attack"}, {"target", 2147483647}}));
    evil->cmd(json({{"type", "attack"}, {"target", evil->view() ? evil->view()->self->id : 1}}));
    evil->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({{"weapon", 30}, {"integrity", 30}})}})}}));
    evil->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({{"godMode", 1}})}})}}));
    evil->until([&] { return evil->errors().filter([](std::string e) { return e == "badCommand"; }).length() >= bad.length(); }, 5000,
                "badCommand errors");
    test::equal(json({})["polluted"], base::Json{}, "no prototype pollution");
    // Per window only the latest action and the latest transaction take effect: the attack on oneself and the
    // unknown Augment are the ones the core refuses.
    const auto reasons = [&] {
      return evil->views.flatMap([](auto v) {
        return v->events.flatMap([](sim::ViewEvent e) {
          const auto rejected = e.tryAs<sim::ViewEventRejected>();
          return rejected ? base::Array<std::string>{rejected->reason} : base::Array<std::string>{};
        });
      });
    };
    evil->until([&] { return reasons().includes("self") && reasons().includes("unknownAugment"); }, 5000, "rule refusals arrive as rejected events");

    // Flood: far more commands than a window takes and far more messages than the rate allows.
    for (double i = 0; i < 2000; i++) {
      evil->send(json({{"t", "cmd"}, {"n", 100 + i}, {"cmd", json({{"type", "move"}, {"x", 40 + base::mod(i, 50)}, {"y", 42}})}}));
    }
    evil->until([&] { return evil->closed; }, 10000, "the flooding connection is closed");
    test::equal(evil->closeCode, 1008);
    test::ok(evil->errors().includes("rateLimited"));
    const auto acked = evil->count("ack");
    test::ok(acked < 200, base::cat("only a bounded number of commands reached the match (", acked, ")"));

    const auto match = server->rooms()[0]->match;
    test::ok(match && match->running, "the match goes on");
    const auto before = good->views.length();
    good->until([&] { return good->views.length() > before + 5; }, 5000, "the other client keeps getting views");
    const auto n = good->cmd(json({{"type", "move"}, {"x", 50}, {"y", 42}}));
    good->until([&] { return good->received.some([&](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == n; }); }, 5000,
                "and its commands still work");
    test::ok(!good->views.concat(evil->views).some([](auto v) {
      return v->events.some([](sim::ViewEvent e) {
        const auto rejected = e.tryAs<sim::ViewEventRejected>();
        return rejected && rejected->reason == "tooManyCommands";
      });
    }),
             "the server's own limit keeps the core's buffer from overflowing");
    // The closed connection's session waits out its reconnect grace, then the last member leaves and the room
    // with its match closes.
    good->until([&] { return good->room && good->room->seats.every([](auto s) { return !s->human || s->human->name != "Evil"; }); }, 5000,
                "evil's session expires");
    good->send(json({{"t", "leave"}}));
    good->until([&] { return !good->last("lobby").isUndefined(); });
    sleep(20);
    test::equal(server->rooms().length(), 0);
    const auto files = base::readDir(logDir);
    test::equal(files.length(), 1);
    const auto replay = league::replayMatch(league::loadContent("backstreet", "2v2"), league::parseLog(base::readTextFile(logDir + "/" + files[0])));
    test::deepEqual(replay->problems, base::Array<std::string>{}, "the log of the abused match replays exactly");
    good->close();
  } catch (...) {
    server->close();
    rmSync(logDir);
    throw;
  }
  server->close();
  rmSync(logDir);
}

CL_TEST("robustness: connection and room limits hold") {
  const auto server = startServer(base::make<ServerOptions>(
      {.port = 0, .limits = base::make<LimitsPatch>({.maxConnections = 3, .maxRooms = 1, .maxMembersPerRoom = 2}), .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "a");
    const auto b = connect(server->wsUrl, "b");
    const auto c = connect(server->wsUrl, "c");
    const auto d = base::create<TestClient>(server->wsUrl);
    d->listen();
    d->until([&] { return d->closed; }, 5000, "fourth connection refused");
    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    b->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    b->until([&] { return b->errors().includes("serverFull"); }, 5000, "room limit");
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room != base::none; });
    c->send(json({{"t", "join"}, {"code", a->room->code}}));
    c->until([&] { return c->errors().includes("roomFull"); }, 5000, "member limit");
    a->close();
    b->close();
    c->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("robustness: a standard exception in a running match ends that match, never the server") {
  const base::Array<std::string> lines;
  double boundaries = 0;
  const auto hooks = base::make<ServerHooks>({.boundary = [&](base::Ref<Room> /*room*/, base::Ref<LiveMatch> /*match*/) {
    // The first boundary comes with the start; the second runs in the match's own loop.
    if (++boundaries == 2) throw std::length_error("vector too long");
  }});
  const auto server =
      startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .hooks = hooks, .log = [=](std::string line) { lines.push(line); }}));
  try {
    const auto a = connect(server->wsUrl, "A");
    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until(
        [&] {
          return lines.some(
              [](const std::string& l) { return base::includes(l, "match aborted by an internal error") && base::includes(l, "vector too long"); });
        },
        10000, "the match ends with the error in the log");
    a->flush();
    const auto b = connect(server->wsUrl, "B");
    test::notEqual(b->token, "", "the server still takes new players");
    a->close();
    b->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

}  // namespace cl::server
