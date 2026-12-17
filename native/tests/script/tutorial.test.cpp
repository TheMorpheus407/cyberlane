// The complete scripts of docs/scripting/tutorial.md (the Lua blocks that start with "-- file: main.lua") run
// as written, each in a staged scene that gives it something to do. A script of the tutorial that halts, or
// that does not do what its station says, fails here.
#include <string>

#include "base/test.h"
#include "bots/builds.h"
#include "script/host.h"
#include "script/node.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {

namespace {
struct Outcome;
}
static base::Array<std::string> scripts();
static base::Ref<sim::ProgramDef> program(std::string build, std::string id);
static base::Ref<sim::Scene> stage();
static base::Ref<Outcome> fly(base::Ref<sim::Scene> s, std::string source, double windows, base::Opt<base::Fn<void(double)>> each = base::none);
static base::Set<std::string> types(base::Ref<Outcome> o);

static const std::string TUTORIAL = base::repoPath("docs/scripting/tutorial.md");

/** The complete scripts of the tutorial, in the order of the text. */
static base::Array<std::string> scripts() {
  std::string text = base::readTextFile(TUTORIAL);
  const base::Array<std::string> found;
  const base::RegExp fence(R"(```lua\n([\s\S]*?)```)", "g");
  while (const auto m = fence.exec(text)) {
    if (base::startsWith(*(*m)[1], "-- file: main.lua")) found.push(*(*m)[1]);
    text = base::slice(text, base::indexOf(text, *(*m)[0]) + base::length(*(*m)[0]));
  }
  return found;
}

static base::Ref<sim::ProgramDef> program(std::string build, std::string id) {
  const auto found = bots::BUILDS()[build]->opening.find([&](bots::Step s) {
    if (const auto p = s.tryAs<bots::StepProgram>()) return p->program->id == id;
    if (const auto p = s.tryAs<bots::StepReplace>()) return p->program->id == id;
    return false;
  });
  if (const auto p = (*found).tryAs<bots::StepReplace>()) return p->program;
  return (*found).as<bots::StepProgram>()->program;
}

/** Seat 0 in the lane with two line shots, an enemy Operative with a line shot of its own, and Drones. */
static base::Ref<sim::Scene> stage() {
  const auto s = sim::scene();
  sim::equip(s, 0, {program("poke", "needle"), program("poke", "lance"), bots::UPLINK()}, {{"weapon", 1}});
  sim::equip(s, 2, {program("poke", "needle"), program("zone", "mire")});
  sim::place(s, sim::operative(s, 0), 36, 20);
  sim::place(s, sim::operative(s, 1), 12, 18);
  sim::place(s, sim::operative(s, 2), 42, 20);
  sim::place(s, sim::operative(s, 3), 70, 22);
  sim::run(s, 3);
  return s;
}

namespace {
struct Outcome {
  base::Array<std::string> log;
  base::Array<sim::Command> sent;
};
CL_FIELDS(Outcome, log, sent);
}  // namespace

/** Runs a script for seat 0; `each` may act for the other seats before every window. */
static base::Ref<Outcome> fly(base::Ref<sim::Scene> s, std::string source, double windows, base::Opt<base::Fn<void(double)>> each) {
  const base::Array<std::string> log;
  const base::Array<sim::Command> sent;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, source, base::make<HostSetup>({.log = log}));
  test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
  for (double w = 0; w < windows; w++) {
    if (each) (*each)(w);
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
    for (const auto& cmd : result->commands) {
      sent.push(cmd);
      sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
  return base::make<Outcome>({.log = log, .sent = sent});
}

static base::Set<std::string> types(base::Ref<Outcome> o) {
  return base::Set<std::string>::from(o->sent.map([](sim::Command c) { return base::str(CL_GET(c, type)); }));
}

CL_TEST("tutorial: the text has eleven complete scripts") {
  test::equal(scripts().length(), 11);
}

CL_TEST("tutorial 0: the first script says where it stands") {
  const auto o = fly(stage(), scripts()[0], 60);
  test::match(o->log[0], "^seat 0 on team A, map Tiny$");
  test::match(o->log[1], R"(s: at 36, 20 with \d+ Integrity and \d+ Credits$)");
  test::equal(o->sent.length(), 0);
}

CL_TEST("tutorial 1: both orbwalkers shoot and walk, and the one from the library gives no attack time away") {
  const auto hp = [&](base::Ref<sim::Scene> s) {
    return sim::operative(s, 2)->hp;
  };
  const auto naive = stage();
  const double before = hp(naive);
  // Eight seconds: long enough for several shots, short enough that the target is still alive at the end.
  const auto first = fly(naive, scripts()[1], 80);
  test::ok(types(first).has("attack") && types(first).has("move"));
  const auto library = stage();
  const auto second = fly(library, scripts()[2], 80);
  test::ok(types(second).has("attack") && types(second).has("move"));
  const double lostNaive = before - hp(naive);
  const double lostLibrary = before - hp(library);
  test::ok(lostNaive > 0, "the first orbwalker hits");
  test::ok(lostLibrary >= lostNaive, base::cat("the library's orbwalker deals at least as much: ", lostLibrary, " against ", lostNaive));
}

CL_TEST("tutorial 2: the last-hit script takes the Drone that its shot will kill, and leaves the healthy one") {
  const auto s = stage();
  sim::place(s, sim::operative(s, 2), 66, 20);
  const auto low = sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 40, 19);
  const auto healthy = sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 40, 21);
  low->hp = 20;
  const double full = healthy->hp;
  const auto o = fly(s, scripts()[3], 40);
  test::ok(low->hp <= 0, "the low Drone is dead");
  test::equal(healthy->hp, full, "the healthy one was not shot");
  test::deepEqual(types(o).values().toArray(), base::Array<std::string>{"attack"});
  test::equal(s->world->players[0]->lastHits, 1);
}

CL_TEST("tutorial 3: the dodging script steps out of a line shot") {
  const auto s = stage();
  const auto me = sim::operative(s, 0);
  // From the far end of the shot's range: from six metres nobody walks out of it.
  sim::place(s, sim::operative(s, 2), 47.5, 20);
  const double before = me->hp;
  const auto o = fly(s, scripts()[4], 30, [&](double w) {
    if (w == 2) sim::submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", me->x}, {"y", me->y}});
  });
  test::ok(o->log.some([&](std::string l) { return base::includes(l, "stepping out of needle"); }), o->log.join(" | "));
  test::ok(types(o).has("move"));
  test::equal(me->hp, before, "the shot missed");
}

CL_TEST("tutorial 4: Programs are read from public builds, and line shots are led and cast") {
  const auto told = fly(stage(), scripts()[5], 3);
  test::equal(told->log.length(), 2, told->log.join(" | "));
  test::match(told->log[0], R"(^seat 2 has needle: active, needs point, reaches 13\.0 m, about \d+ damage, holds for 0\.0 s$)");
  test::match(told->log[1], "^seat 2 has mire: ");
  const auto s = stage();
  const double before = sim::operative(s, 2)->hp;
  const auto shots = fly(s, scripts()[6], 40);
  const auto casts = shots->sent.filter([&](sim::Command c) { return CL_GET(c, type) == sim::CommandTag::cast; });
  test::ok(casts.length() >= 2, "both line shots go out");
  test::ok(sim::operative(s, 2)->hp < before, "and one of them hits a standing target");
}

CL_TEST("tutorial 5: the shopping script asks for prices and buys the cheaper step") {
  const auto s = stage();
  sim::place(s, sim::operative(s, 0), 8, 20);
  s->world->players[0]->credits = 3000;
  const double price = sim::buildPlayerView(s->ctx, s->world, 0)->self->buildPrice;
  const auto o = fly(s, scripts()[7], 6);
  test::equal(o->log.length(), 5, o->log.join(" | "));
  for (const auto& line : o->log) test::match(line, R"(^one level of \w+ +costs +\d+ Credits now$)");
  test::deepEqual(types(o).values().toArray(), base::Array<std::string>{"commit"});
  test::ok(sim::buildPlayerView(s->ctx, s->world, 0)->self->buildPrice > price, "the build grew");
}

namespace {
struct BuysResult {
  base::Array<std::string> log;
  base::Record<double> augments;
};
CL_FIELDS(BuysResult, log, augments);
}  // namespace

CL_TEST("tutorial 5: the adaptive buyer answers the enemies' builds: Plating, Firewall, Control resilience") {
  const auto buys = [&](base::Array<base::Ref<sim::ProgramDef>> enemies) {
    const auto s = stage();
    for (const auto& seat : base::Array<double>{2, 3}) sim::equip(s, seat, enemies);
    sim::place(s, sim::operative(s, 0), 8, 20);
    s->world->players[0]->credits = 3000;
    const auto o = fly(s, scripts()[8], 4);
    test::deepEqual(types(o).values().toArray(), base::Array<std::string>{"commit"}, o->log.join(" | "));
    return base::make<BuysResult>({.log = o->log, .augments = s->world->players[0]->build->augments});
  };
  // Basic attacks only: Plating. Two line shots each: Firewall. A stun each: Control resilience first.
  const auto level = [&](base::Record<double> a, std::string id) {
    return a.get(id).orElse(0);
  };
  const auto basic = buys({});
  test::match(basic->log[0], R"(^0 Tech, 100 Kinetic, 0\.0 s held: plating for \d+$)");
  test::ok(level(basic->augments, "plating") >= 1 && level(basic->augments, "firewall") == 0, base::stringify(basic->augments));
  const auto shots = buys({program("poke", "needle"), program("poke", "lance")});
  test::match(shots->log[0], R"(^240 Tech, 100 Kinetic, 0\.0 s held: firewall for \d+$)");
  test::ok(level(shots->augments, "firewall") >= 1 && level(shots->augments, "plating") == 0, base::stringify(shots->augments));
  const auto stun = buys({program("burst", "lock")});
  test::match(stun->log[0], R"(1\.6 s held: resilience for \d+$)");
  test::ok(level(stun->augments, "resilience") >= 1, base::stringify(stun->augments));
}

CL_TEST("tutorial 6: the shortest bot, with the manifest from the text, plays without Programs") {
  const std::string text = base::readTextFile(TUTORIAL);
  const auto main = base::RegExp(R"(```lua\n(local pilot = require\("common\.pilot"\)[\s\S]*?)```)").exec(text);
  const auto manifest = base::RegExp(R"(```json\n(\{\s*"name": "bot-mine"[\s\S]*?)```)").exec(text);
  test::ok(main && manifest, "the text has the bot and its manifest");
  const auto common = loadScript("bot-baseline")->files;
  const auto s = stage();
  const base::Array<std::string> log;
  const auto files = common.asObject().clone();
  files.set("main.lua", *(*main)[1]);
  const auto host = createScriptHost(base::make<HostOptions>({
      .package = base::make<ScriptPackage>({.manifest = base::Json::parse(*(*manifest)[1]), .files = files}),
      .params = base::JsonObject{{"lane", "mid"}, {"role", "lane"}},
      .init = initFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0),
      .onLog = [&](std::string line) { log.push(line); },
  }));
  test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
  const double before = sim::operative(s, 2)->hp;
  const base::Set<std::string> sent;
  for (double w = 0; w < 100; w++) {
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
    for (const auto& cmd : result->commands) {
      sent.add(base::str(CL_GET(cmd, type)));
      sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
  test::ok(sent.has("attack"), sent.values().toArray().join(","));
  test::ok(sim::operative(s, 2)->hp < before, "it fights the Operative in its lane");
}

CL_TEST("tutorial 9: the key script waits for its key, then attacks the nearest enemy Operative") {
  const std::string text = base::readTextFile(TUTORIAL);
  const auto manifest = base::RegExp(R"(```json\n(\{\s*"name": "my-engage"[\s\S]*?)```)").exec(text);
  test::ok(manifest, "the text has the manifest with the key");
  const auto s = stage();
  const auto host = createScriptHost(base::make<HostOptions>({
      .package = base::make<ScriptPackage>({.manifest = base::Json::parse(*(*manifest)[1]), .files = base::JsonObject{{"main.lua", scripts()[9]}}}),
      .init = initFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0),
  }));
  const auto window = [&] {
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
    for (const auto& cmd : result->commands) sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
    return result->commands;
  };
  for (double w = 0; w < 5; w++) test::deepEqual(window(), base::Array<sim::Command>{});
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = true}));
  const double enemy = sim::buildPlayerView(s->ctx, s->world, 0)->players[2]->entityId;
  test::deepEqual(window(), base::Array<sim::Command>{base::make<sim::CommandAttack>({.target = enemy})});
}

CL_TEST("tutorial 10: the drawing script keeps one ring, marks the nearest enemy and says when it is in reach, and sends nothing") {
  const auto s = stage();
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, scripts()[10]);
  const base::Array<base::Array<std::string>> kinds;
  for (double w = 0; w < 3; w++) {
    const auto r = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
    test::equal(r->commands.length(), 0);
    kinds.push(
        r->draws.map([&](DrawOp d) { return d.visit([](const auto& op) { return base::cat(base::str(op->kind), ":", op->key.orElse("null")); }); }));
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
  test::deepEqual(kinds[2], base::Array<std::string>{"ring:range", "marker:target", "line:aim", "text:state"});
}

}  // namespace cl::script
