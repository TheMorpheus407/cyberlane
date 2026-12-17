// Automation levels, assistance switches, the master pause and the priority of the hand: what the host passes
// on and what it holds back, and that the script is told.
#include "base/test.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {
using Strings = base::Array<std::string>;
using Level = AutomationLevel;

/** A script that tries one command of every kind in every window. */
static const std::string EVERYTHING = R"lua(
local cl = require("cyberlane")
function on_window(view)
  local foe = cl.enemies("operative")[1]
  local results = {}
  results.move = cl.move(view.self.x + 1, view.self.y)
  results.stop = cl.stop()
  results.attack_move = cl.attack_move(40, 20)
  if foe then results.attack = cl.attack(foe) end
  results.cast = cl.cast("pulse")
  results.cancel = cl.cancel()
  results.quote = cl.quote(cl.build())
  results.commit = cl.commit(cl.build())
  results.ping = cl.ping(40, 20, "danger")
  results.say = cl.say("hello")
  local names = {}
  for k, v in pairs(results) do names[#names + 1] = k .. "=" .. tostring(v) end
  table.sort(names)
  print(table.concat(names, " "))
end
function on_event(ev)
  if ev.type == "blocked" then print("blocked " .. ev.command .. " " .. ev.reason) end
end
)lua";

static Strings types(base::Array<sim::Command> commands) {
  return commands.map([](sim::Command c) { return base::str(CL_GET(c, type)); }).sort();
}

/** Seat 0 next to an enemy Operative, both in the middle of the lane. */
static base::Ref<sim::Scene> duel() {
  const auto s = sim::scene();
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 2), 40, 20);
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 20);
  run(s, 3);
  return s;
}

static base::Ref<SceneLike> sceneLike(base::Ref<sim::Scene> s) {
  return base::make<SceneLike>({.ctx = s->ctx, .world = s->world});
}

CL_TEST("levels: domains of commands and what each level permits") {
  const Strings commands{"move", "stop", "attackMove", "attack", "cast", "cancel", "quote", "commit", "ping", "say", "selfDestruct"};
  test::deepEqual(commands.map(domainOf),
                  base::Array<base::Null<Domain>>{Domain::movement, Domain::movement, Domain::movement, Domain::attack, Domain::programs,
                                                  Domain::programs, Domain::shop, Domain::shop, Domain::comms, Domain::comms, base::none});
  base::Record<std::string, Level> table{{Level::base_, ""}, {Level::noMovement, ""}, {Level::full, ""}};
  for (const auto level : {Level::base_, Level::noMovement, Level::full}) {
    const base::Array<Domain> domains{Domain::movement, Domain::attack, Domain::programs, Domain::shop, Domain::comms};
    table.set(level, domains.filter([&](Domain d) { return levelAllows(level, d); }).map([](Domain d) { return base::str(d); }).join(","));
  }
  test::deepEqual(
      table, base::Record<std::string, Level>{
                 {Level::base_, "shop"}, {Level::noMovement, "attack,programs,shop,comms"}, {Level::full, "movement,attack,programs,shop,comms"}});
  test::equal(modeLevel("human"), base::none);
  test::equal(modeLevel("scripted"), Level::full);
  test::equal(modeLevel("base"), Level::base_);
  test::equal(levelWithin(Level::full, Level::noMovement), false);
  test::equal(levelWithin(Level::base_, Level::noMovement), true);
  test::equal(levelWithin(Level::base_, base::none), false);
}

CL_TEST("levels: a full script may send everything") {
  const auto s = sceneLike(duel());
  const Strings log;
  const auto host = hostFor(s, 0, EVERYTHING, base::make<HostSetup>({.log = log}));
  const auto r = windowFor(s, host, 0);
  test::deepEqual(types(r->commands), Strings{"attack", "attackMove", "cancel", "cast", "commit", "move", "quote", "stop"});
  test::deepEqual(r->pings, base::Array<base::Ref<Ping>>{base::make<Ping>({.seat = 0, .x = 40, .y = 20, .kind = "danger"})});
  test::deepEqual(r->messages, base::Array<base::Ref<TeamMessage>>{base::make<TeamMessage>({.seat = 0, .text = "hello"})});
  test::equal(log[0], "attack=true attack_move=true cancel=true cast=true commit=true move=true ping=true quote=true say=true stop=true");
  test::equal(host->stats->blocked, 0);
}

CL_TEST("levels: a no-movement script cannot move, and is told so") {
  const auto s = sceneLike(duel());
  const Strings log;
  const auto host = hostFor(s, 0, EVERYTHING, base::make<HostSetup>({.level = Level::noMovement, .log = log}));
  const auto r = windowFor(s, host, 0);
  test::deepEqual(types(r->commands), Strings{"attack", "cancel", "cast", "commit", "quote"});
  test::equal(log[0], "attack=true attack_move=false cancel=true cast=true commit=true move=false ping=true quote=true say=true stop=false");
}

CL_TEST("levels: a base script can only shop") {
  const auto s = sceneLike(duel());
  const Strings log;
  const auto host = hostFor(s, 0, EVERYTHING, base::make<HostSetup>({.level = Level::base_, .log = log}));
  const auto r = windowFor(s, host, 0);
  test::deepEqual(types(r->commands), Strings{"commit", "quote"});
  test::deepEqual(r->pings, base::Array<base::Ref<Ping>>{});
  test::deepEqual(r->messages, base::Array<base::Ref<TeamMessage>>{});
  test::equal(log[0], "attack=false attack_move=false cancel=false cast=false commit=true move=false ping=false quote=true say=false stop=false");
}

CL_TEST("levels: the host decides, not the script's own check") {
  // A script that queues raw command tables, by returning them and by going around the API's precheck.
  const std::string raw = R"lua(
    local cl = require("cyberlane")
    function on_window(view)
      cl.send({ type = "selfDestruct" })
      return { { type = "move", x = 30, y = 20 }, { type = "commit", build = { augments = {}, programs = {} } }, "nonsense", { type = "attack" } }
    end
    function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end
  )lua";
  const auto s = duel();
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, raw, base::make<HostSetup>({.level = Level::base_, .log = log}));
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"commit"});
  run(s, 3);
  windowFor(sceneLike(s), host, 0);
  test::deepEqual(log.slice(0, 4).sort(), Strings{"?\tmalformed", "attack\tlevel", "move\tlevel", "selfDestruct\tmalformed"});
  // On a full script the same malformed attack is stopped by the structural check.
  const auto full = hostFor(sceneLike(s), 0, raw, base::make<HostSetup>({.level = Level::full}));
  test::deepEqual(types(windowFor(sceneLike(s), full, 0)->commands), Strings{"commit", "move"});
}

CL_TEST("levels: without movement, an attack is passed on only if the target is in range") {
  const auto s = duel();
  const std::string main = R"lua(
    local cl = require("cyberlane")
    function on_window() local foe = cl.enemies("operative")[1] if foe then cl.attack(foe) end end
    function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end
  )lua";
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, main, base::make<HostSetup>({.level = Level::noMovement, .log = log}));
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack"}, "4 m away, range 6 m");
  place(s, operative(s, 2), 46, 20);
  run(s, 3);
  test::deepEqual(windowFor(sceneLike(s), host, 0)->commands, base::Array<sim::Command>{}, "10 m away: the Operative would have to walk");
  run(s, 3);
  windowFor(sceneLike(s), host, 0);
  test::ok(log.includes("attack\twouldMove"));
}

CL_TEST("mode: a package that asks for more than the mode permits is refused") {
  const auto s = sim::scene();
  const auto options = [&](Level level, std::string modeAutomation) {
    return base::make<HostOptions>(
        {.package = packageOf("", base::make<HostSetup>({.level = level})), .init = initFor(sceneLike(s), 0), .modeAutomation = modeAutomation});
  };
  const auto refused = [&](Level level, std::string modeAutomation) -> std::string {
    try {
      createScriptHost(options(level, modeAutomation));
    } catch (const base::Error& err) {
      return err.message();
    }
    return "accepted";
  };
  test::match(refused(Level::full, "human"), "played by hand: no script may run");
  test::match(refused(Level::base_, "human"), "played by hand");
  test::match(refused(Level::full, "noMovement"), R"(permits scripts up to the level "noMovement".*asks for "full")");
  test::match(refused(Level::noMovement, "base"), R"(up to the level "base")");
  test::equal(createScriptHost(options(Level::base_, "noMovement"))->level, Level::base_);
  test::equal(createScriptHost(options(Level::full, "scripted"))->level, Level::full);
}

CL_TEST("switches: a domain that is switched off is dropped, the others go on") {
  const auto s = duel();
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, EVERYTHING, base::make<HostSetup>({.log = log}));
  host->setSwitch(SwitchDomain::movement, false);
  host->setSwitch(SwitchDomain::shop, false);
  const auto r = windowFor(sceneLike(s), host, 0);
  test::deepEqual(types(r->commands), Strings{"attack", "cancel", "cast"});
  test::equal(log[0], "attack=true attack_move=false cancel=true cast=true commit=false move=false ping=true quote=false say=true stop=false");
  test::deepEqual(host->controlState()->switches,
                  base::Record<bool, SwitchDomain>{
                      {SwitchDomain::movement, false}, {SwitchDomain::attack, true}, {SwitchDomain::programs, true}, {SwitchDomain::shop, false}});
  host->setSwitch(SwitchDomain::movement, true);
  host->setSwitch(SwitchDomain::attack, false);
  host->setSwitch(SwitchDomain::programs, false);
  run(s, 3);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attackMove", "move", "stop"});
  test::throws([&] { host->setSwitch(static_cast<SwitchDomain>(Domain::comms), false); }, "unknown assistance switch");
}

CL_TEST("pause: a paused script is not run and sends nothing; it goes on after the pause") {
  const auto s = duel();
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, R"(local n = 0 function on_window(view) n = n + 1 print(n) return { { type = "stop" } } end)",
                            base::make<HostSetup>({.log = log}));
  test::equal(windowFor(sceneLike(s), host, 0)->commands.length(), 1);
  host->setPaused(true);
  for (double i = 0; i < 5; i++) {
    run(s, 3);
    test::deepEqual(windowFor(sceneLike(s), host, 0)->commands, base::Array<sim::Command>{});
  }
  test::deepEqual(log, Strings{"1"}, "on_window did not run while paused");
  test::equal(host->controlState()->paused, true);
  host->setPaused(false);
  run(s, 3);
  test::equal(windowFor(sceneLike(s), host, 0)->commands.length(), 1);
  test::deepEqual(log, Strings{"1", "2"});
}

CL_TEST("hand: a manual command has priority in its domain for one second") {
  const auto s = duel();
  const std::string main = R"lua(
    local cl = require("cyberlane")
    function on_window(view)
      local foe = cl.enemies("operative")[1]
      cl.move(37, 20)
      if foe then cl.attack(foe) end
      cl.cast("pulse")
      cl.commit(cl.build())
    end
  )lua";
  const auto host = hostFor(sceneLike(s), 0, main);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack", "cast", "commit", "move"});
  const double tick0 = s->world->tick;
  host->noteManual(base::make<HandCommand>({.type = "move"}), tick0);
  double heldWindows = 0;
  for (;;) {
    run(s, 3);
    const auto got = types(windowFor(sceneLike(s), host, 0)->commands);
    if (got.includes("move")) {
      test::deepEqual(got, Strings{"attack", "cast", "commit", "move"});
      break;
    }
    test::deepEqual(got, Strings{"attack", "cast", "commit"});
    heldWindows++;
  }
  // 30 ticks at 3 ticks per window: the script's ninth window after the hand's command is still inside the second.
  test::equal(s->world->tick - tick0, 30, "the script is back exactly one second later");
  test::equal(heldWindows, 9);
  host->noteManual(base::make<HandCommand>({.type = "cast", .program = "other"}), s->world->tick);
  run(s, 3);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack", "cast", "commit", "move"});
  host->noteManual(base::make<HandCommand>({.type = "cast", .program = "pulse"}), s->world->tick);
  run(s, 9);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack", "commit", "move"},
                  "the cast is over; the hand's second for casts is not");
  host->noteManual(base::make<HandCommand>({.type = "commit"}), s->world->tick);
  run(s, 3);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack", "move"}, "manual commit holds hand.shop for one second");
  // Every further manual command starts the second anew.
  run(s, 30);
  host->noteManual(base::make<HandCommand>({.type = "attack"}), s->world->tick);
  run(s, 27);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"cast", "commit", "move"});
  run(s, 3);
  test::deepEqual(types(windowFor(sceneLike(s), host, 0)->commands), Strings{"attack", "cast", "commit", "move"});
}

CL_TEST("hand: active manual channel blocks script move, attack, and cancel for its full duration") {
  const auto s = duel();
  const auto uplink = base::make<sim::ProgramDef>({.id = "uplink", .root = base::Json::parse(R"({
    "block":"act.channel","seconds":3,"charges":{"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":40}]},
    "onComplete":[{"block":"mob.teleport","to":"base"}]})")});
  equip(s, 0, {uplink});
  place(s, operative(s, 2), 40, 20);
  const auto host = hostFor(sceneLike(s), 0, R"lua(local cl = require("cyberlane")
     function on_window(view)
       local foe = cl.enemies("operative")[1]
       cl.move(40, 22)
       if foe then cl.attack(foe) end
       cl.cancel()
     end)lua");
  // The hand casts the 3-second channel.
  submitCommand(s->ctx, s->world, 0, base::Json::parse(R"({"type":"cast","program":"uplink"})"));
  const double tick = s->world->tick;
  host->noteManual(base::make<HandCommand>({.type = "cast", .program = "uplink"}), tick);
  // Across the entire 3-second (90-tick) channel — well past 1 second — script move, attack, and cancel stay blocked.
  for (double w = 0; w < 29; w++) {
    run(s, 3);
    const auto view = buildPlayerView(s->ctx, s->world, 0);
    const auto got = host->onWindow(view)->commands;
    test::deepEqual(types(got), Strings{},
                    base::cat("window ", w, " (t=", view->tick, ") during 3 s manual channel must block script move/attack/cancel"));
  }
  // Once the channel finishes, the script resumes normally.
  run(s, 9);
  const auto afterView = buildPlayerView(s->ctx, s->world, 0);
  test::equal(afterView->self->casting, base::none, "@cyberlane/sim player view after the channel");
  test::ok(types(host->onWindow(afterView)->commands).includes("move"), "script movement resumes once manual channel completes");
}

CL_TEST("hand & noMovement: mobility Programs are blocked during manual movement and under noMovement tier") {
  const auto s = duel();
  const auto dash = base::make<sim::ProgramDef>({.id = "dash", .root = base::Json::parse(R"({
    "block":"act.active","charges":{"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":4}]},
    "do":[{"block":"mob.dash","distance":5,"speed":20}]})")});
  const auto bolt = base::make<sim::ProgramDef>({.id = "bolt", .root = base::Json::parse(R"({
    "block":"act.active","charges":{"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":4}]},
    "do":[{"block":"del.nova","radius":6,"effects":[{"block":"dmg.direct","amount":40}]}]})")});
  equip(s, 0, {dash, bolt});
  const std::string main = R"lua(
    local cl = require("cyberlane")
    function on_window()
      cl.cast("dash", { x = 50, y = 20 })
      cl.cast("bolt")
    end
  )lua";
  const auto programOrType = [](sim::Command c) {
    if (const auto cast = c.tryAs<sim::CommandCast>()) return cast->program;
    return base::str(CL_GET(c, type));
  };
  const auto noMoveHost = hostFor(sceneLike(s), 0, main, base::make<HostSetup>({.level = Level::noMovement}));
  const auto nmCmds = windowFor(sceneLike(s), noMoveHost, 0)->commands;
  test::deepEqual(nmCmds.map(programOrType), Strings{"bolt"}, "noMovement blocks mob.dash while allowing non-mobility casts");

  const auto fullHost = hostFor(sceneLike(s), 0, main, base::make<HostSetup>({.level = Level::full}));
  fullHost->noteManual(base::make<HandCommand>({.type = "move"}), s->world->tick);
  run(s, 3);
  const auto handCmds = windowFor(sceneLike(s), fullHost, 0)->commands;
  test::deepEqual(handCmds.map(programOrType), Strings{"bolt"}, "manual move blocks script mob.dash while allowing non-mobility casts");
}

CL_TEST("hand: the script can read its control state and manual movement blocks out-of-range chase attacks") {
  const auto s = duel();
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, R"lua(local cl = require("cyberlane")
     function on_window(view)
       local c = cl.control()
       print(c.level, c.paused, c.switches.movement, c.switches.shop, c.hand.movement > view.tick, (c.handPrograms["pulse"] or 0) > view.tick)
     end)lua",
                            base::make<HostSetup>({.level = Level::noMovement, .log = log}));
  windowFor(sceneLike(s), host, 0);
  host->setSwitch(SwitchDomain::shop, false);
  host->noteManual(base::make<HandCommand>({.type = "stop"}));
  host->noteManual(base::make<HandCommand>({.type = "cast", .program = "pulse"}));
  run(s, 3);
  windowFor(sceneLike(s), host, 0);
  test::deepEqual(log, Strings{"noMovement\tfalse\ttrue\ttrue\tfalse\tfalse", "noMovement\tfalse\ttrue\tfalse\ttrue\ttrue"});

  // At full automation, manual move blocks an out-of-range script attack (would hijack movement to chase) while allowing in-range attack.
  const Strings logFull;
  const auto fullHost = hostFor(sceneLike(s), 0, R"lua(local cl = require("cyberlane")
     function on_window() local foe = cl.enemies("operative")[1] if foe then cl.attack(foe) end end
     function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end)lua",
                                base::make<HostSetup>({.level = Level::full, .log = logFull}));
  place(s, operative(s, 2), 46, 20);  // 10 m away (> 6 m attackRange)
  run(s, 3);
  fullHost->noteManual(base::make<HandCommand>({.type = "move"}), s->world->tick);
  run(s, 3);
  test::deepEqual(windowFor(sceneLike(s), fullHost, 0)->commands, base::Array<sim::Command>{},
                  "out-of-range script attack blocked during manual movement priority");
  run(s, 3);
  windowFor(sceneLike(s), fullHost, 0);
  test::ok(logFull.includes("attack\thand"), base::cat("expected blocked attack hand, got ", logFull.join("|")));
  place(s, operative(s, 2), 40, 20);  // 4 m away (in range)
  run(s, 3);
  test::deepEqual(types(windowFor(sceneLike(s), fullHost, 0)->commands), Strings{"attack"},
                  "in-range script attack still allowed during manual movement priority");
}

CL_TEST("limits: at most one ping and one message per second, and no more than sixteen commands a window") {
  const auto s = duel();
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, R"lua(local cl = require("cyberlane")
     function on_window(view)
       cl.ping(1, 2) cl.ping(3, 4) cl.say(string.rep("x", 500)) cl.say("again")
       for i = 1, 20 do cl.move(30 + i, 20) end
     end
     function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end)lua",
                            base::make<HostSetup>({.log = log}));
  const auto r = windowFor(sceneLike(s), host, 0);
  test::equal(r->commands.length(), 16);
  test::equal(r->pings.length(), 1);
  test::equal(r->messages.length(), 1);
  test::equal(base::length(r->messages[0]->text), 200);
  run(s, 3);
  const auto r2 = windowFor(sceneLike(s), host, 0);
  test::equal(r2->pings.length() + r2->messages.length(), 0, "still inside the second");
  test::equal(log.filter([](const std::string& l) { return l == "move\ttooMany"; }).length(), 4);
  test::ok(log.includes("ping\ttooMany") && log.includes("say\ttooMany"));
}

CL_TEST("team channel: pings and messages reach a team mate's script as events") {
  const auto s = duel();
  const Strings log;
  const auto host =
      hostFor(sceneLike(s), 1,
              R"lua(function on_event(ev) if ev.type == "ping" or ev.type == "say" then print(ev.type, ev.seat, ev.x, ev.kind, ev.text) end end)lua",
              base::make<HostSetup>({.log = log}));
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::ping, .seat = 0, .x = 40, .y = 20, .kind = "danger"}));
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::say, .seat = 0, .text = "return os.exit() -- \"text is data\""}));
  windowFor(sceneLike(s), host, 1);
  test::deepEqual(log, Strings{"ping\t0\t40.0\tdanger\tnil", "say\t0\tnil\tnil\treturn os.exit() -- \"text is data\""});
  test::equal(host->haltReason(), base::none);
}

CL_TEST("commands of a script are checked by the rules core like a hand's") {
  const auto s = duel();
  // Out of range, no such Program, shopping outside the base: the core refuses, and the script reads why.
  const auto far = createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 60, 20);
  (void)far;
  const Strings log;
  const auto host = hostFor(sceneLike(s), 0, R"lua(local cl = require("cyberlane")
     function on_window(view)
       if view.window % 4 == 0 then cl.cast("nothing") cl.commit({ augments = { weapon = 1 }, programs = {} }) end
     end
     function on_event(ev) if ev.type == "rejected" then print(ev.command, ev.reason) end end)lua",
                            base::make<HostSetup>({.log = log}));
  for (double w = 0; w < 6; w++) {
    windowFor(sceneLike(s), host, 0);
    for (double i = 0; i < 3; i++) step(s->ctx, s->world);
  }
  test::ok(log.includes("cast\tunknownProgram"), log.join("|"));
  test::ok(log.some([](const std::string& l) { return base::startsWith(l, "commit\t"); }), log.join("|"));
  test::equal(s->world->players[0]->build->augments.get("weapon").orElse(0), 0, "nothing was bought outside the base");
}

}  // namespace cl::script
