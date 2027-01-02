// What one player may cost the others on a server for strangers: its share of the one thread that plays every match,
// a second client in the other team, a room that changes just before the start; and what the operator reads of input
// that no hand produces. Addresses are played by the header a proxy would send (limits.test.cpp).
#include <string>

#include "base/test.h"
#include "client/game/actionGate.h"
#include "protocol/validate.h"
#include "server/hands.h"
#include "server/match.h"
#include "server/server.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {

namespace {

const std::string ANNA = "192.0.2.1";
const std::string BEN = "192.0.2.2";
const std::string CLEO = "192.0.2.3";

base::Ref<ServerOptions> strangers(base::Ref<LimitsPatch> limits, base::Array<std::string> lines) {
  return base::make<ServerOptions>({.port = 0,
                                    .speed = 5,
                                    .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
                                    .limits = limits,
                                    .seed = 5,
                                    .log = [lines](std::string line) { lines.push(line); },
                                    .trustProxy = true});
}

void with(base::Ref<ServerOptions> options, base::Fn<void(base::Ref<RunningServer> server)> body) {
  const auto server = startServer(options);
  try {
    body(server);
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
}

base::Ref<TestClient> at(base::Ref<RunningServer> server, std::string address, std::string name) {
  return connect(server->wsUrl, name, base::none, true, address);
}

base::Ref<TestClient> host(base::Ref<RunningServer> server, std::string address, std::string mode = "2v2") {
  const auto c = at(server, address, "Host");
  c->send(json({{"t", "create"}, {"mode", mode}, {"map", "backstreet"}}));
  c->until([&] { return c->room != base::none; }, 5000, "a room");
  return c;
}

base::Ref<TestClient> guest(base::Ref<RunningServer> server, base::Ref<TestClient> host, std::string address, std::string name) {
  const auto c = at(server, address, name);
  c->send(json({{"t", "join"}, {"code", host->room->code}}));
  c->until([&] { return c->room != base::none; }, 5000, "in the room");
  return c;
}

void sit(base::Ref<TestClient> c, base::Json seat) {
  c->send(json({{"t", "seat"}, {"seat", seat}}));
  c->flush();
}

std::string lastError(base::Ref<TestClient> c) {
  c->flush();
  return c->last("error")["code"].isString() ? c->last("error")["code"].asString() : "";
}

void start(base::Ref<TestClient> c) {
  c->send(json({{"t", "start"}}));
  c->flush();
}

/** A build of about 45 KB that passes the protocol's check; a message may carry 48. */
base::Json largeBuild() {
  base::JsonArray programs;
  for (double p = 0; p < 24; p++) {
    base::JsonArray effects;
    for (double i = 0; i < 50; i++) effects.push(json({{"block", "dmg.direct"}, {"amount", 40 + i}}));
    programs.push(json(
        {{"id", base::cat("p", p)},
         {"name", "Large"},
         {"root", json({{"block", "act.active"},
                        {"castTime", 0.1},
                        {"do", base::JsonArray{json({{"block", "del.line"}, {"range", 13}, {"width", 1}, {"speed", 26}, {"onHit", effects}})}}})}}));
  }
  return json({{"augments", json({})}, {"programs", programs}});
}

/** The answers to a client's commands: how many were taken, how many refused for their rate or size. */
double answers(base::Ref<TestClient> c, std::string t) {
  return c->received.filter([&](auto r) { return r->msg["t"] == t && r->msg["n"].isNumber(); }).length();
}

sim::Command attack() {
  return base::make<sim::CommandAttack>({.target = 1});
}

}  // namespace

CL_TEST("work: builds beyond a player's share are refused with the number of their command, the largest purchase is not") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({}), lines), [&](base::Ref<RunningServer> server) {
    const auto anna = host(server, ANNA, "1v1");
    const auto ben = host(server, BEN, "1v1");
    start(anna);
    start(ben);
    for (const auto& c : {anna, ben}) c->until([&] { return c->views.length() > 0; }, 10000, "a match");
    const auto build = largeBuild();
    const auto quote = json({{"type", "quote"}, {"build", build}});
    const double bytes = base::length(base::stringify(build));
    test::ok(bytes > 40000 && bytes < protocol::MAX_BUILD_MESSAGE_BYTES - 200, base::cat("a large build: ", bytes, " bytes"));

    // Quote and commit of the largest build, a purchase as the shop makes it: the commit after the quote's answer.
    ben->cmd(quote);
    ben->until([&] { return ben->answeredCommands() == 1; }, 10000, "an answer for Ben");
    sleep(200);
    ben->cmd(json({{"type", "commit"}, {"build", build}, {"quote", json({{"revision", 0}, {"cost", 1}})}}));
    ben->until([&] { return ben->answeredCommands() == 2; }, 10000, "answers for Ben");
    test::equal(answers(ben, "ack"), 2);

    // Twenty such quotes a second would keep the server busy for all of that second.
    base::Array<double> sent;
    for (double i = 0; i < 20; i++) sent.push(anna->cmd(quote));
    anna->until([&] { return anna->answeredCommands() == 20; }, 20000, "an answer to every command");
    test::ok(answers(anna, "ack") <= 4, base::cat(answers(anna, "ack"), " of 20 were priced"));
    const auto refused = anna->received.filter([](auto r) { return r->msg["t"] == "error"; });
    test::ok(refused.every([&](auto r) { return r->msg["code"] == "rateLimited" && sent.includes(r->msg["n"].asNumber()); }),
             "each with its number, so that the shop does not wait for it");
    test::equal(anna->closed, false);
    test::equal(lines.filter([](std::string l) { return base::includes(l, "too much data from"); }).length(), 1, "one line for the operator");

    // Ben, and Anna's own small orders after a moment, are served.
    test::deepEqual(ben->errors(), base::Array<std::string>{});
    sleep(300);
    const double n = anna->cmd(json({{"type", "stop"}}));
    anna->until([&] { return anna->received.some([&](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == n; }); }, 5000, "Anna plays on");
    anna->close();
    ben->close();
  });
}

CL_TEST("work: several connections of one address share one budget") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({}), lines), [&](base::Ref<RunningServer> server) {
    const auto quote = json({{"type", "quote"}, {"build", largeBuild()}});
    base::Array<base::Ref<TestClient>> party;
    for (double i = 0; i < 4; i++) party.push(at(server, ANNA, "Anna"));
    // Not even in a room: what costs is the reading.
    const auto read = [&] {
      double n = 0;
      for (const auto& c : party) n += c->received.filter([](auto r) { return r->msg["code"] == "notInRoom"; }).length();
      return n;
    };
    for (const auto& c : party)
      for (double i = 0; i < 2; i++) c->cmd(quote);
    for (const auto& c : party) c->until([&] { return c->answeredCommands() == 2; }, 10000, "answers");
    test::ok(read() >= 1 && read() <= 2, base::cat(read(), " of 8 were read: in one go one of the largest builds, not all an address has saved up"));
    for (double i = 0; i < 12; i++) {
      sleep(210);
      party[base::mod(i, 4)]->cmd(quote);
    }
    for (const auto& c : party) c->until([&] { return c->answeredCommands() == 5; }, 10000, "answers");
    test::ok(read() >= 5 && read() <= 9, base::cat(read(), " of 20 were read: 192 KB and what came back meanwhile"));
    const auto ben = at(server, BEN, "Ben");
    ben->cmd(quote);
    ben->until([&] { return ben->answeredCommands() == 1; }, 5000, "Ben's answer");
    test::equal(lastError(ben), "notInRoom", "another address has its own");
    for (const auto& c : party) c->close();
    ben->close();
  });
}

CL_TEST("one team per address: not against each other while others play, as they like among themselves") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({.addressOneTeam = true}), lines), [&](base::Ref<RunningServer> server) {
    const auto ben = host(server, BEN);
    const auto anna = guest(server, ben, ANNA, "Anna");
    test::equal(anna->room->you, 2, "the free team first");
    const auto second = guest(server, ben, ANNA, "Second");
    test::equal(second->room->you, 3, "Anna's second client goes to Anna's team, not to Ben's, which has as many players");
    sit(second, 1);
    test::equal(lastError(second), "badSeat");
    test::ok(base::includes(second->last("error")["detail"].asString(), "one address"), "and is told why");
    const auto third = guest(server, ben, ANNA, "Third");
    test::ok(!third->room->you.has(), "a third one watches: its team is full");
    start(ben);
    ben->until([&] { return ben->views.length() > 0; }, 10000, "the match");
    for (const auto& c : {ben, anna, second, third}) c->close();
  });
  with(strangers(base::make<LimitsPatch>({.addressOneTeam = true}), lines), [&](base::Ref<RunningServer> server) {
    // A family among itself, bots on the other seats.
    const auto mother = host(server, ANNA);
    const auto child = guest(server, mother, ANNA, "Child");
    test::equal(child->room->you, 2, "against each other");
    // A stranger sits down: now the two must play together, and the host reads it.
    const auto cleo = guest(server, mother, CLEO, "Cleo");
    test::ok(cleo->room->you.has());
    start(mother);
    test::equal(lastError(mother), "badSeat");
    test::ok(base::includes(mother->last("error")["detail"].asString(), "opposite teams"));
    sit(cleo, base::Json(nullptr));
    start(mother);
    mother->until([&] { return mother->views.length() > 0; }, 10000, "among themselves they play");
    for (const auto& c : {mother, child, cleo}) c->close();
  });
}

CL_TEST("one team per address: without the rule everybody sits where they like, and the log says so") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({}), lines), [&](base::Ref<RunningServer> server) {
    const auto ben = host(server, BEN);
    const auto anna = guest(server, ben, ANNA, "Anna");
    const auto second = guest(server, ben, ANNA, "Second");
    test::equal(second->room->you, 1, "as before: the team with fewer players");
    start(ben);
    ben->until([&] { return ben->views.length() > 0; }, 10000, "the match");
    const auto said = lines.filter([](std::string l) { return base::includes(l, "one address play in opposite teams"); });
    test::equal(said.length(), 1);
    test::ok(!base::includes(said[0], ANNA), "without the address");
    for (const auto& c : {ben, anna, second}) c->close();
  });
}

CL_TEST("one team per address: who comes back over the other team's address is let in, and the log says so once") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({.addressOneTeam = true}), lines), [&](base::Ref<RunningServer> server) {
    const auto ben = host(server, BEN);
    const auto anna = guest(server, ben, ANNA, "Anna");
    const auto cleo = guest(server, ben, CLEO, "Cleo");
    test::equal(anna->room->you, 2, "against Ben");
    start(ben);
    ben->until([&] { return ben->views.length() > 0; }, 10000, "the match");
    const auto said = [&] {
      return lines.filter([](std::string l) { return base::includes(l, "one address play in opposite teams"); });
    };
    const auto back = [&](const std::string& address) {
      const auto c = connect(server->wsUrl, "Anna", anna->token, true, address);
      c->until([&] { return c->views.length() > 0; }, 10000, "her match");
      test::equal(c->token, anna->token);
      test::equal(c->start->seat, 2, "on her seat");
      return c;
    };
    const auto phone = back("198.51.100.9");
    test::equal(said().length(), 0, "an address of her own is no remark");
    const auto shared = back(BEN);
    test::equal(said().length(), 1);
    test::ok(base::startsWith(said()[0], base::cat("room ", ben->room->code, ":")) && !base::includes(said()[0], BEN),
             "as at the start, without the address");
    const auto again = back(BEN);
    test::equal(said().length(), 1, "once a match");
    test::ok(!again->closed && !ben->closed && !cleo->closed, "nobody is thrown out");
    for (const auto& c : {ben, anna, cleo, phone, shared, again}) c->close();
  });
}

CL_TEST("start: after a change of what is played the others get a moment to see it") {
  const base::Array<std::string> lines;
  with(strangers(base::make<LimitsPatch>({.startDelayMs = 700}), lines), [&](base::Ref<RunningServer> server) {
    const auto ben = host(server, BEN);
    const auto config = [&](std::string automation) {
      ben->send(json({{"t", "config"}, {"mode", "2v2"}, {"map", "backstreet"}, {"automation", automation}}));
    };
    // Alone in the room there is nobody to wait for.
    config("base");
    const auto anna = guest(server, ben, ANNA, "Anna");
    config("full");
    start(ben);
    test::equal(lastError(ben), "rateLimited");
    test::ok(base::includes(ben->last("error")["detail"].asString(), "just changed"), "the host reads why");
    test::equal(anna->start, base::none);
    test::equal(anna->room->automation, protocol::AutomationLevelName::full, "Anna sees the change");
    // The same again is no change and starts no new wait.
    sleep(400);
    config("full");
    sleep(400);
    start(ben);
    ben->until([&] { return ben->views.length() > 0; }, 10000, "the match");
    ben->close();
    anna->close();
  });
}

CL_TEST("hands: input by hand is not remarked on, however fast, nor are held moves and the shop") {
  // Presses at random moments, as a hand's are; the seed is fixed. Windows of 100 ms, views on time.
  double random = 1;
  const auto next = [&] {
    random = base::mod(random * 48271, 2147483647);
    return random / 2147483647;
  };
  for (const double perSecond : {1.0, 3.0, 5.0, 7.0}) {
    HandWatch hand(100);
    double view = 0;
    double now = 0;
    // Twenty minutes, each press 40 % early or late.
    while (now < 1200000) {
      now += (1000 / perSecond) * (0.6 + 0.8 * next());
      while (view + 100 <= now) hand.seen(view += 100);
      test::equal(hand.ordered(attack(), now), "", base::cat(perSecond, " a second"));
    }
  }
  HandWatch held(100);
  for (double now = 0; now < 600000; now += 100) {
    held.seen(now);
    test::equal(held.ordered(base::make<sim::CommandMove>({.x = 1, .y = 1}), now + 5), "", "a held button sends moves by itself");
    test::equal(held.ordered(base::make<sim::CommandQuote>({}), now + 6), "", "prices are asked for by the shop");
  }
}

CL_TEST("hands: orders the game itself holds behind a cast are not taken for a script's") {
  // A player at the level "Human" who hammers his casts, and now and then an attack, five times a second, through the
  // gate of the game's client: nearly every order waits for the cast before it and leaves just after the window's end.
  double random = 7;
  const auto next = [&] {
    random = base::mod(random * 48271, 2147483647);
    return random / 2147483647;
  };
  constexpr double TICKS = 8;
  constexpr double WINDOW = TICKS * 1000 / 30;
  for (const double way : {5.0, 40.0, 130.0}) {
    HandWatch hand(WINDOW);
    client::ActionGate gate(TICKS);
    struct Sent {
      double n, at;
      client::ActionKind kind;
    };
    base::Array<Sent> travelling, acks;
    base::Opt<client::ActionKind> held;
    double n = 0, view = 0, pressed = 0, presses = 0, heldOrders = 0;
    // Ten minutes in steps of a millisecond; the game draws, and lets go of what it holds, every sixteen.
    for (double now = 0; now < 600000; now++) {
      if (view + WINDOW <= now) hand.seen(view += WINDOW);
      // What the client takes for the server's tick is as old as the way from there.
      const double est = base::max(0, now - way) * 30 / 1000;
      const auto send = [&](client::ActionKind kind) {
        gate.note(++n, kind, est);
        travelling.push({n, now + way, kind});
      };
      while (acks.length() > 0 && acks[0].at <= now) {
        const auto ack = *acks.shift();
        gate.ack(ack.n, base::floor((ack.at - way) / WINDOW));
      }
      if (held.has() && base::mod(now, 16) == 0 && !gate.castOpen(est)) {
        send(*held);
        held = base::none;
        heldOrders++;
      }
      if (now >= pressed) {
        pressed = now + 200 * (0.6 + 0.8 * next());
        const auto kind = base::mod(presses++, 5) < 4 ? client::ActionKind::cast : client::ActionKind::attack;
        if (gate.castOpen(est) || held.has())
          held = held.has() && *held == client::ActionKind::cast ? *held : kind;
        else
          send(kind);
      }
      while (travelling.length() > 0 && travelling[0].at <= now) {
        const auto order = *travelling.shift();
        acks.push({order.n, now + way, order.kind});
        const sim::Command cmd =
            order.kind == client::ActionKind::cast ? sim::Command(base::make<sim::CommandCast>({.program = "needle"})) : attack();
        test::equal(hand.ordered(cmd, now), "", base::cat("a way of ", way, " ms"));
      }
      if (base::mod(now, 1000) == 0) gate.prune(est);
    }
    test::ok(n > 1000 && heldOrders > n / 2, base::cat(heldOrders, " of ", n, " orders were held"));
  }
}

CL_TEST("hands: a script that casts all the time is found by the orders the game would not hold") {
  // After every second view a cast, and after the one between a stop or an attack-move, 30 to 45 ms after it came.
  for (const sim::Command& other :
       {sim::Command(base::make<sim::CommandStop>({})), sim::Command(base::make<sim::CommandAttackMove>({.x = 1, .y = 1}))}) {
    HandWatch hand(267);
    std::string said;
    for (double i = 1; i < 500 && said.empty(); i++) {
      hand.seen(i * 267);
      const double now = i * 267 + 30 + base::mod(i * 7, 15);
      said = hand.ordered(base::mod(i, 2) == 0 ? sim::Command(base::make<sim::CommandCast>({.program = "needle"})) : other, now);
    }
    test::match(said, "^200 of the last 200 orders came in the same quarter");
  }
}

CL_TEST("hands: a script that answers every view, or orders without pause, is remarked on once") {
  HandWatch answering(100);
  base::Array<std::string> said;
  for (double i = 0; i < 1000; i++) {
    // An order after every fifth view, over a line whose delay varies by 15 ms.
    if (i > 0) answering.seen(i * 100);
    if (base::mod(i, 5) == 4) {
      const auto odd = answering.ordered(attack(), i * 100 + 30 + base::mod(i * 7, 15));
      if (!odd.empty()) said.push(odd);
    }
  }
  test::deepEqual(said, base::Array<std::string>{"200 of the last 200 orders came in the same quarter of the time between two views"});

  HandWatch quick(100);
  said.setLength(0);
  double view = 0;
  for (double i = 0; i < 2000; i++) {
    const double now = i * 97 + 1;
    while (view + 100 <= now) quick.seen(view += 100);
    const auto odd = quick.ordered(attack(), now);
    if (!odd.empty()) said.push(odd);
  }
  test::equal(said.length(), 1);
}

CL_TEST("hands: over the connection, at a level for hands and at one for scripts; bots are nobody's hand") {
  for (const auto& [level, remarks] : base::Array<std::tuple<std::string, double>>{{"human", 1}, {"base", 1}, {"noMovement", 0}, {"full", 0}}) {
    const base::Array<std::string> lines;
    const auto options = strangers(base::make<LimitsPatch>({.messagesPerSecond = 1e6, .messageBurst = 1e6}), lines);
    const auto clock = base::create<ManualClock>();
    options->clock = clock;
    options->speed = 1;
    with(options, [&](base::Ref<RunningServer> server) {
      const auto c = at(server, ANNA, "Script");
      c->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}, {"automation", level}}));
      c->until([&] { return c->room != base::none; }, 5000, "a room");
      start(c);
      c->until([&] { return c->loading && c->loading->phase == protocol::MatchLoadingPhase::running; }, 10000, "the clock");
      // Answers every view as soon as it has it, as the game's own script host does.
      for (double window = 1; window <= 230; window++) {
        clock->advance(100);
        c->until([&] { return c->view() && (*c->view())->tick >= base::floor(window * 3) - 3; }, 10000, "the next view");
        c->cmd(json({{"type", "stop"}}));
        c->flush();
      }
      const auto said = lines.filter([](std::string l) { return base::includes(l, "as no hand does"); });
      test::equal(said.length(), remarks, level);
      if (said.length() > 0) test::ok(!base::includes(said[0], ANNA) && !base::includes(said[0], "Script"), "neither name nor address");
      c->close();
    });
  }
}

}  // namespace cl::server
