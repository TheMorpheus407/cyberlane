#include <string>

#include "base/test.h"
#include "protocol/messages.h"
#include "server/server.h"
#include "tests/server/helpers.h"

namespace cl::server {

static void quiet(std::string);
static void quiet(std::string) {}

CL_TEST("lobby: create, join by code, seats, host rights, mode change, start with bots on free seats") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "  Alice\a ");
    const auto welcome = a->last("welcome");
    test::equal(welcome["name"], "Alice");
    test::ok(welcome["modes"].asArray().some([](base::Json m) { return m["id"] == "4v4" && m["maps"].asArray().includes("district"); }));

    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; }, 5000, "room");
    const auto code = a->room ? a->room->code : "";
    test::match(code, "^[A-Z]{4}$");
    test::equal(a->room->isHost, true);
    test::equal(a->room->you, 0, "the creator sits down on the first seat");
    test::equal(a->room->seats.length(), 2);

    const auto b = connect(server->wsUrl, "Bob");
    b->send(json({{"t", "join"}, {"code", base::toLowerCase(code)}}));
    b->until([&] { return b->room != base::none; }, 5000, "join");
    test::equal(b->room->you, 1, "a joiner takes a free seat on the emptier team");
    test::equal(b->room->isHost, false);
    a->until(
        [&] {
          const auto human = a->room->seats[1]->human;
          return human && human->name == "Bob";
        },
        5000, "host sees Bob");

    b->send(json({{"t", "seat"}, {"seat", 0}}));
    b->until([&] { return b->errors().includes("seatTaken"); }, 5000, "seatTaken");
    b->send(json({{"t", "start"}}));
    b->until([&] { return b->errors().includes("notHost"); }, 5000, "notHost");
    b->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}}));
    b->until([&] { return b->errors().filter([](std::string e) { return e == "notHost"; }).length() == 2; }, 5000, "notHost for config");

    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "backstreet"}}));
    a->until([&] { return a->errors().includes("unknownMap"); }, 5000, "unknownMap");
    a->send(json({{"t", "config"}, {"mode", "9v9"}, {"map", "district"}}));
    a->until([&] { return a->errors().includes("unknownMode"); }, 5000, "unknownMode");
    a->send(json({{"t", "config"}, {"mode", "constructor"}, {"map", "district"}}));
    a->until([&] { return a->errors().filter([](std::string e) { return e == "unknownMode"; }).length() == 2; }, 5000,
             "prototype names are not modes");

    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room->mode == "4v4" && a->room->seats.length() == 8; }, 5000, "4v4");
    b->until([&] { return b->room->mode == "4v4"; }, 5000, "b sees 4v4");
    test::ok(a->room->you != base::none && b->room->you != base::none, "both keep a seat after the change");

    b->send(json({{"t", "seat"}, {"seat", 6}}));
    b->until([&] { return b->room->you == 6; }, 5000, "seat 6");
    b->send(json({{"t", "seat"}, {"seat", 8}}));
    b->until([&] { return b->errors().includes("badSeat"); }, 5000, "badSeat");

    const auto c = connect(server->wsUrl, "Carol");
    c->send(json({{"t", "join"}, {"code", "ZZZZ" == code ? "YYYY" : "ZZZZ"}}));
    c->until([&] { return c->errors().includes("unknownRoom"); }, 5000, "unknownRoom");

    a->send(json({{"t", "start"}}));
    a->until([&] { return a->start != base::none; }, 5000, "start");
    b->until([&] { return b->start != base::none; }, 5000, "start for b");
    test::equal(a->room->state, protocol::RoomInfoState::running);
    const auto start = a->start;
    test::ok(start);
    test::equal(start->seat, a->room->you);
    test::equal(start->windowTicks, 3);
    test::equal(start->map->id, "district");
    test::equal(start->roster.length(), 8);
    test::equal(start->roster.filter([](base::Ref<protocol::RosterEntry> r) { return r->bot == base::none; }).length(), 2);
    test::equal(start->roster[6]->name, "Bob");
    test::ok(!base::includes(a->last("start")["match"].stringify(), "\"seed\""), "the match seed (bot personas) is not public");
    a->until([&] { return a->views.length() >= 3; }, 5000, "views");
    test::equal(a->views[0]->seat, start->seat);

    a->send(json({{"t", "seat"}, {"seat", 3}}));
    a->until([&] { return a->errors().includes("notInLobby"); }, 5000, "no seat changes during a match");

    c->close();
    a->close();
    b->close();
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

/** Names of the bots in a roster, in the order of the seats. */
static base::Array<std::string> botNames(base::Ref<protocol::MatchStart> start);
static base::Array<std::string> botNames(base::Ref<protocol::MatchStart> start) {
  return start->roster.filter([](base::Ref<protocol::RosterEntry> r) { return r->bot != base::none; }).map([](base::Ref<protocol::RosterEntry> r) {
    return r->name;
  });
}

/** Starts a match with one human, bots on every other seat, and returns what the human is told at the start. */
static base::Ref<protocol::MatchStart> startAlone(base::Ref<RunningServer> server, std::string name, std::string mode, std::string map);
static base::Ref<protocol::MatchStart> startAlone(base::Ref<RunningServer> server, std::string name, std::string mode, std::string map) {
  const auto a = connect(server->wsUrl, name);
  a->send(json({{"t", "create"}, {"mode", mode}, {"map", map}}));
  a->until([&] { return a->room != base::none; }, 5000, "room");
  a->send(json({{"t", "start"}}));
  a->until([&] { return a->start != base::none; }, 5000, "start");
  const auto start = *a->start;
  a->close();
  return start;
}

CL_TEST("lobby: bots of the same role in one match have distinct names, a role that appears once keeps its plain name") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto names = botNames(startAlone(server, "Alice", "4v4", "district"));
    test::equal(names.length(), 7);
    test::equal(base::Set<std::string>::from(names).size(), 7, "every bot can be told from the others");
    test::equal(names[0], "laner bot", "the first bot of a role keeps the plain name");
    test::deepEqual(botNames(startAlone(server, "Alice", "1v1", "backstreet")), base::Array<std::string>{"laner bot"});
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("lobby: a bot does not take the name of a player") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto start = startAlone(server, "laner bot", "1v1", "backstreet");
    test::equal(start->roster[0]->name, "laner bot", "the player keeps their name");
    test::deepEqual(botNames(start), base::Array<std::string>{"laner bot 2"});
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("lobby: the bots keep their names for the whole match, also for a player who reconnects after another one left") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "laner bot");
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room != base::none; }, 5000, "room");
    const auto b = connect(server->wsUrl, "Bob");
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room != base::none; }, 5000, "join");
    a->send(json({{"t", "start"}}));
    b->until([&] { return b->start != base::none; }, 5000, "start");
    const auto names = botNames(*b->start);
    test::ok(!names.includes("laner bot"), "the player holds the plain name at the start");

    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); }, 5000, "a in no room");
    b->close();
    const auto again = connect(server->wsUrl, "Bob", b->token);
    again->until([&] { return again->start != base::none; }, 5000, "start after the reconnect");
    test::deepEqual(botNames(*again->start), names);
    again->close();
    a->close();
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("lobby: the host leaving hands the room on; the last member leaving closes it and its match") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "A");
    a->send(json({{"t", "create"}, {"mode", "2v2"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    const auto b = connect(server->wsUrl, "B");
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room != base::none; });
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); }, 5000, "a in no room");
    b->until([&] { return b->room->isHost; }, 5000, "b is host now");
    b->send(json({{"t", "start"}}));
    b->until([&] { return b->views.length() > 2; }, 5000, "b plays");
    test::equal(server->rooms().length(), 1);
    const auto match = server->rooms()[0]->match;
    test::ok(match && match->running);
    b->send(json({{"t", "leave"}}));
    b->until([&] { return !b->last("lobby").isUndefined(); }, 5000, "b in no room");
    sleep(20);
    test::equal(server->rooms().length(), 0);
    test::equal(match->running, false);
    test::equal(match->aborted, true);
    a->close();
    b->close();
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("lobby: a closed server is freed, with everything its rooms and connections held") {
  base::Ref<RunningServer> server = startServer(base::make<ServerOptions>({.port = 0, .log = quiet}));
  const base::WeakRef<RunningServer> weak = server;
  const auto a = connect(server->wsUrl, "A");
  a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
  a->until([&] { return a->room != base::none; });
  a->close();
  server->close();
  server = nullptr;
  // The connections' close events come from the loop.
  sleep(20);
  test::ok(!weak.alive(), "nothing holds the server once it is closed");
}

CL_TEST("lobby: figure choice per seat, bots in rotation, the same figure twice, invalid values refused") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto a = connect(server->wsUrl, "A");
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room != base::none; }, 5000, "room");
    // Before anyone chooses: every seat has a figure, all different, in the order of FIGURES.
    test::deepEqual(a->room->seats.map([](base::Ref<protocol::SeatInfo> s) { return s->figure; }), protocol::FIGURES().slice(0, 8));
    a->send(json({{"t", "figure"}, {"figure", "oma"}}));
    a->until([&] { return a->room->seats[0]->figure == protocol::FigureId::oma; }, 5000, "a plays OMA");
    // The free seats take the rotation without OMA.
    test::deepEqual(a->room->seats.slice(1).map([](base::Ref<protocol::SeatInfo> s) { return s->figure; }),
                    protocol::FIGURES().filter([](protocol::FigureId f) { return f != protocol::FigureId::oma; }).slice(0, 7));
    const auto b = connect(server->wsUrl, "B");
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room != base::none; }, 5000, "b joins");
    b->send(json({{"t", "figure"}, {"figure", "oma"}}));
    const auto bSeat = [&] {
      return b->room ? b->room->you.orElse(-1) : -1;
    };
    b->until(
        [&] {
          const auto seat = b->room->seats.get(bSeat());
          return seat && seat->figure == protocol::FigureId::oma;
        },
        5000, "b plays OMA too");
    test::equal(b->room->seats[0]->figure, protocol::FigureId::oma, "two players may play the same figure");
    // The figure follows the player to another seat.
    b->send(json({{"t", "seat"}, {"seat", 7}}));
    b->until([&] { return b->room->you == 7 && b->room->seats[7]->figure == protocol::FigureId::oma; }, 5000, "figure moves with the seat");
    // Invalid values are refused by the validator and change nothing.
    for (const auto& bad : base::Array<base::Json>{"LUX", "ledger", "constructor", "", 3, nullptr}) {
      b->send(json({{"t", "figure"}, {"figure", bad}}));
    }
    b->until([&] { return b->errors().filter([](std::string e) { return e == "badMessage"; }).length() == 6; }, 5000, "six refusals");
    test::equal(b->room->seats[7]->figure, protocol::FigureId::oma);
    // The roster of the match carries the figures; no changes while it runs.
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->start != base::none; }, 5000, "start");
    const auto roster = a->start ? a->start->roster : base::Array<base::Ref<protocol::RosterEntry>>{};
    test::equal(roster[0]->figure, protocol::FigureId::oma);
    test::equal(roster[7]->figure, protocol::FigureId::oma);
    test::equal(base::Set<protocol::FigureId>::from(roster.slice(1, 7).map([](base::Ref<protocol::RosterEntry> r) { return r->figure; })).size(), 6,
                "bots differ from each other");
    test::ok(roster.slice(1, 7).every([](base::Ref<protocol::RosterEntry> r) { return r->figure != protocol::FigureId::oma; }),
             "bots differ from the humans");
    a->send(json({{"t", "figure"}, {"figure", "lux"}}));
    a->until([&] { return a->errors().includes("notInLobby"); }, 5000, "no figure changes during a match");
    test::equal(a->room->seats[0]->figure, protocol::FigureId::oma);
    a->close();
    b->close();
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

CL_TEST("automation level: a free room allows scripts by default, the host sets the level, claims above it are refused, the start fixes both") {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = 5, .log = quiet}));
  try {
    const auto hash = [](std::string c) {
      return base::repeat(c, 64);
    };
    const auto a = connect(server->wsUrl, "Alice");
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room != base::none; }, 5000, "room");
    test::equal(base::str(a->room->automation), "full", "a free room of a scripted mode permits every script");
    const auto b = connect(server->wsUrl, "Bob");
    // A claim made before entering a room goes along, like the figure.
    b->send(json({{"t", "script"}, {"script", json({{"name", "bot-needle"}, {"level", "full"}, {"hash", hash("a")}})}}));
    b->send(json({{"t", "join"}, {"code", a->room ? a->room->code : ""}}));
    b->until([&] { return b->room != base::none; }, 5000, "b joins");
    const auto seatOf = [](base::Ref<TestClient> c) {
      return c->room ? c->room->you.orElse(-1) : -1;
    };
    a->until(
        [&] {
          const auto seat = a->room->seats.get(seatOf(b));
          return seat && seat->human && seat->human->script && seat->human->script->name == "bot-needle";
        },
        5000, "the room shows Bob's claim to everybody");
    test::deepEqual(base::toJson(a->room->seats[seatOf(b)]->human->script), json({{"name", "bot-needle"}, {"level", "full"}, {"hash", hash("a")}}));
    test::equal(a->room->seats[seatOf(a)]->human->script, base::none, "no claim, nothing shown");

    // Only the host sets the level.
    b->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}, {"automation", "human"}}));
    b->until([&] { return b->errors().includes("notHost"); }, 5000, "notHost");
    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}, {"automation", "noMovement"}}));
    b->until([&] { return base::str(b->room->automation) == "noMovement"; }, 5000, "level noMovement");
    test::equal(b->room->seats[seatOf(b)]->human->script, base::none, "a claim above the new level is no longer shown");

    // A claim above the level is refused and dropped; one within it is shown.
    b->send(json({{"t", "script"}, {"script", json({{"name", "bot-needle"}, {"level", "full"}, {"hash", hash("a")}})}}));
    b->until([&] { return b->errors().includes("scriptLevel"); }, 5000, "scriptLevel");
    b->send(json({{"t", "script"}, {"script", json({{"name", "assist-orbwalk"}, {"level", "noMovement"}, {"hash", hash("b")}})}}));
    a->until(
        [&] {
          const auto seat = a->room->seats.get(seatOf(b));
          return seat && seat->human && seat->human->script && seat->human->script->name == "assist-orbwalk";
        },
        5000, "claim within the level");
    a->send(json({{"t", "script"}, {"script", json({{"name", "assist-shop"}, {"level", "base"}, {"hash", hash("c")}})}}));
    a->until(
        [&] {
          const auto seat = a->room->seats.get(seatOf(a));
          return seat && seat->human && seat->human->script && seat->human->script->level == protocol::ScriptClaimLevel::base_;
        },
        5000, "a lower level fits too");
    a->send(json({{"t", "script"}, {"script", nullptr}}));
    a->until(
        [&] {
          const auto seat = a->room->seats.get(seatOf(a));
          return !seat || !seat->human || !seat->human->script;
        },
        5000, "withdrawn");

    // Malformed claims never reach the room.
    const base::Array<base::Json> bad{
        json({{"name", "Bot"}, {"level", "full"}, {"hash", hash("a")}}), json({{"name", "x"}, {"level", "human"}, {"hash", hash("a")}}),
        json({{"name", "x"}, {"level", "full"}, {"hash", "abc"}}), json({{"name", "x"}, {"level", "full"}, {"hash", hash("a")}, {"extra", 1}}), "x"};
    for (const auto& script : bad) b->send(json({{"t", "script"}, {"script", script}}));
    b->until([&] { return b->errors().filter([](std::string e) { return e == "badMessage"; }).length() == bad.length(); }, 5000, "malformed claims");
    test::equal(b->room->seats[seatOf(b)]->human->script->name, "assist-orbwalk");

    // In the human level nothing may be claimed; a mode change without a level brings the mode's own.
    a->send(json({{"t", "config"}, {"mode", "4v4-human"}, {"map", "district"}}));
    a->until([&] { return a->room->mode == "4v4-human"; }, 5000, "human mode");
    test::equal(base::str(a->room->automation), "human", "the human mode starts at the human level");
    b->send(json({{"t", "script"}, {"script", json({{"name", "assist-shop"}, {"level", "base"}, {"hash", hash("c")}})}}));
    b->until([&] { return b->errors().filter([](std::string e) { return e == "scriptLevel"; }).length() == 2; }, 5000,
             "no script at the human level");
    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}}));
    a->until([&] { return a->room->mode == "4v4" && base::str(a->room->automation) == "full"; }, 5000, "back to full with the mode");
    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}, {"automation", "noMovement"}}));
    a->until([&] { return base::str(a->room->automation) == "noMovement"; }, 5000, "noMovement again");
    b->send(json({{"t", "script"}, {"script", json({{"name", "assist-orbwalk"}, {"level", "noMovement"}, {"hash", hash("b")}})}}));
    a->until(
        [&] {
          const auto seat = a->room->seats.get(seatOf(b));
          return seat && seat->human && seat->human->script && seat->human->script->name == "assist-orbwalk";
        },
        5000, "claim again");

    // The start fixes level and claims: the match says them, and nothing changes while it runs.
    const auto bSeat = seatOf(b);
    a->send(json({{"t", "start"}}));
    a->until([&] { return a->start != base::none; }, 5000, "start");
    b->until([&] { return b->start != base::none; }, 5000, "start for b");
    test::equal(base::str(a->start->automation), "noMovement");
    test::deepEqual(base::toJson(a->start->roster[bSeat]->script), json({{"name", "assist-orbwalk"}, {"level", "noMovement"}, {"hash", hash("b")}}));
    test::equal(a->start->roster[seatOf(a)]->script, base::none);
    b->send(json({{"t", "script"}, {"script", nullptr}}));
    b->until([&] { return b->errors().includes("notInLobby"); }, 5000, "no claim changes during a match");
    a->send(json({{"t", "config"}, {"mode", "4v4"}, {"map", "district"}, {"automation", "full"}}));
    a->until([&] { return a->errors().includes("notInLobby"); }, 5000, "no level change during a match");
    test::equal(base::str(a->room->automation), "noMovement");
    test::equal(a->room->seats[bSeat]->human->script->name, "assist-orbwalk");

    // A room made with a level keeps it.
    const auto c = connect(server->wsUrl, "Carol");
    c->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}, {"automation", "base"}}));
    c->until([&] { return c->room != base::none; }, 5000, "room with a level");
    test::equal(base::str(c->room->automation), "base");
    a->close();
    b->close();
    c->close();
    sleep(50);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

}  // namespace cl::server
