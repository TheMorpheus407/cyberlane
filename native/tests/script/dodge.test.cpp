// Dodging, against the rules core itself. For every kind of threat and a sweep of distances, two things are
// measured in staged scenes: whether any walk at all gets the target out (an oracle that tries 64 directions,
// one scene each, with a plain move command at the first window that shows the threat), and whether the
// dodging script gets out. The script has to succeed exactly where the oracle says it is possible.
#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "script/host.h"
#include "script/node.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {

static base::Json QUICK() {
  static thread_local const base::Json value =
      base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}};
  return value;
}

static base::JsonArray HIT() {
  static thread_local const base::JsonArray value{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}};
  return value;
}

static base::Ref<sim::ProgramDef> active(std::string id, double castTime, base::JsonObject delivery) {
  return base::make<sim::ProgramDef>(
      {.id = id, .root = base::JsonObject{{"block", "act.active"}, {"castTime", castTime}, {"charges", QUICK()}, {"do", base::JsonArray{delivery}}}});
}

namespace {
struct CaseAimResult {
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(CaseAimResult, x, y);
struct Case {
  std::string name;
  base::Ref<sim::ProgramDef> program;
  /** Distances between caster and target that are tried, in metres. */
  base::Array<double> distances;
  /** Where the cast is aimed, given the target's position. */
  base::Fn<base::Ref<CaseAimResult>(double, double, double)> aim;
};
CL_FIELDS(Case, name, program, distances, aim);
}  // namespace

static base::Array<double> range(double from, double to, double step) {
  const base::Array<double> out{};
  for (double d = from; d <= to + 1e-9; d += step) out.push(base::round(d * 100) / 100);
  return out;
}

static base::Ref<CaseAimResult> AT_TARGET(double tx, double ty, double) {
  return base::make<CaseAimResult>({.x = tx, .y = ty});
}

static base::Array<base::Ref<Case>> CASES() {
  static thread_local const base::Array<base::Ref<Case>> value{
      base::make<Case>({.name = "a fast narrow shot (0.1 s wind-up, 26 m/s, 1.2 m wide)",
                        .program = active("needle", 0.1, {{"block", "del.line"}, {"range", 13}, {"width", 1.2}, {"speed", 26}, {"onHit", HIT()}}),
                        .distances = range(2, 11.5, 0.5),
                        .aim = AT_TARGET}),
      base::make<Case>({.name = "a slow wide shot (0.3 s wind-up, 12 m/s, 3 m wide)",
                        .program = active("boulder", 0.3, {{"block", "del.line"}, {"range", 13}, {"width", 3}, {"speed", 12}, {"onHit", HIT()}}),
                        .distances = range(2, 11.5, 0.5),
                        .aim = AT_TARGET}),
      base::make<Case>({.name = "a shot without wind-up (20 m/s, 2 m wide)",
                        .program = active("snap", 0, {{"block", "del.line"}, {"range", 13}, {"width", 2}, {"speed", 20}, {"onHit", HIT()}}),
                        .distances = range(2, 11.5, 0.5),
                        .aim = AT_TARGET}),
      base::make<Case>({.name = "an announced circle (0.2 to 1 s of delay, radius 2.5 m)",
                        // The delay grows with the "distance" of the case: 0.1 s per metre.
                        .program = active("mortar", 0, {{"block", "del.circle"}, {"range", 12}, {"radius", 2.5}, {"delay", 0}, {"effects", HIT()}}),
                        .distances = range(2, 10, 0.5),
                        .aim = AT_TARGET}),
      base::make<Case>({.name = "an area around the caster (0.5 s wind-up, radius 4 m)",
                        .program = active("burst", 0.5, {{"block", "del.nova"}, {"radius", 4}, {"effects", HIT()}}),
                        .distances = range(1, 4.5, 0.25),
                        .aim = [](double, double, double) { return base::make<CaseAimResult>({}); }}),
      base::make<Case>({.name = "a cone (0.4 s wind-up, 8 m, 60 degrees)",
                        .program = active("fan", 0.4, {{"block", "del.cone"}, {"range", 8}, {"angle", 60}, {"effects", HIT()}}),
                        .distances = range(1.5, 8.5, 0.5),
                        .aim = AT_TARGET}),
      base::make<Case>({.name = "a line area (0.35 s wind-up, 10 m long, 2.4 m wide)",
                        .program = active("beam", 0.35, {{"block", "del.line_area"}, {"range", 10}, {"width", 2.4}, {"effects", HIT()}}),
                        .distances = range(2, 10.5, 0.5),
                        .aim = AT_TARGET}),
  };
  return value;
}

/** The target (seat 0) at (38, 20) in the open lane; the caster (seat 2) `d` metres to its right. */
static base::Ref<sim::Scene> stage(base::Ref<Case> c, double d) {
  const auto s = sim::scene();
  auto program = c->program;
  if (program->id == "mortar") {
    program = base::deepClone(program);
    program->root["do"][0].asObject().set("delay", base::round(d * 10) / 100);
  }
  equip(s, 2, {program});
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 22);
  place(s, operative(s, 0), 36, 20);
  // The mortar's caster stands at a fixed 8 m; everything else at the distance of the case.
  place(s, operative(s, 2), 36 + (program->id == "mortar" ? 8 : d), 20);
  run(s, 3);
  return s;
}

static bool threatVisible(base::Ref<sim::PlayerView> view) {
  return view->zones.some([&](base::Ref<sim::ZoneView> z) { return base::str(z->team) != base::str(view->team); }) ||
         view->entities.some([&](base::Ref<sim::EntityView> e) {
           return base::str(e->team) != base::str(view->team) && ((e->kind == sim::EntityViewKind::projectile && e->subtype == "program") ||
                                                                  (e->kind == sim::EntityViewKind::operative && e->casting != base::none));
         });
}

/** Casts, lets `decide` answer every window for the target, and reports whether the target was hit. */
static bool playOut(base::Ref<Case> c, double d, base::Fn<base::Array<sim::Command>(base::Ref<sim::PlayerView>, base::Ref<sim::Scene>)> decide) {
  const auto s = stage(c, d);
  const auto me = operative(s, 0);
  const double before = me->hp;
  const auto aim = c->aim(me->x, me->y, d);
  test::ok(submitCommand(s->ctx, s->world, 2, base::toJson(base::make<sim::CommandCast>({.program = c->program->id, .x = aim->x, .y = aim->y}))),
           "the cast is accepted");
  for (double w = 0; w < 40; w++) {
    for (const auto& cmd : decide(buildPlayerView(s->ctx, s->world, 0), s)) submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    run(s, 3);
  }
  test::ok(s->world->players[2]->programs[0]->charges == 0, "the cast went through");
  return me->hp < before - 50;
}

/** True if some straight walk, started at the first window that shows the threat, avoids the hit. */
static bool possible(base::Ref<Case> c, double d) {
  for (double i = 0; i < 64; i++) {
    const double a = (i * base::inexact::PI) / 32;
    bool sent = false;
    const bool hit = playOut(c, d, [&](base::Ref<sim::PlayerView> view, base::Ref<sim::Scene>) -> base::Array<sim::Command> {
      if (sent || !threatVisible(view)) return {};
      sent = true;
      return {base::make<sim::CommandMove>({.x = view->self->x + base::inexact::cos(a) * 8, .y = view->self->y + base::inexact::sin(a) * 8})};
    });
    if (!hit) return true;
  }
  return false;
}

static base::Ref<ScriptPackage> DODGE() {
  static thread_local const auto value = loadScript("assist-dodge");
  return value;
}

CL_TESTS() {
  for (const auto& c : CASES()) {
    test::add(base::cat("dodge: ", c->name, ": the script gets out exactly where a way out exists"), [=] {
      const base::Array<std::string> report{};
      double dodged = 0;
      double unavoidable = 0;
      for (const double d : c->distances) {
        const bool oracle = possible(c, d);
        const auto s = stage(c, d);
        const auto host = createScriptHost(
            base::make<HostOptions>({.package = DODGE(), .init = initFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0)}));
        const bool hit = playOut(c, d, [&](base::Ref<sim::PlayerView> view, base::Ref<sim::Scene>) { return host->onWindow(view)->commands; });
        const auto reason = host->haltReason();
        test::equal(reason, base::none, reason ? (*reason)->detail : "");
        report.push(base::cat(d, " m: ", oracle ? "possible" : "impossible", ", script ", hit ? "hit" : "out"));
        if (oracle && !hit) dodged++;
        if (!oracle) unavoidable++;
        test::equal(!hit, oracle, base::cat(c->name, " at ", d, " m\n", report.join("\n")));
      }
      // The sweep has to cross the boundary, or it shows nothing.
      test::ok(dodged > 0 && unavoidable > 0,
               base::cat("the sweep covers both sides: ", dodged, " dodged, ", unavoidable, " unavoidable\n", report.join("\n")));
    });
  }
}

namespace {
struct TriedResult {
  bool moved;
  bool hit;
};
CL_FIELDS(TriedResult, moved, hit);
}  // namespace

CL_TEST("dodge: a hit that is not worth the walk is taken, and a channel is not given up for a scratch") {
  const auto weak = active("tickle", 0.3,
                           {{"block", "del.line"},
                            {"range", 13},
                            {"width", 1.2},
                            {"speed", 12},
                            {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 12}}}}});
  const auto strong = active("tickle", 0.3,
                             {{"block", "del.line"},
                              {"range", 13},
                              {"width", 1.2},
                              {"speed", 12},
                              {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}}}}});
  const auto stunning = active(
      "tickle", 0.3,
      {{"block", "del.line"},
       {"range", 13},
       {"width", 1.2},
       {"speed", 12},
       {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}, base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}}});
  const auto tried = [&](base::Ref<sim::ProgramDef> program, base::Opt<base::Json> params = base::none) {
    const auto c = base::make<Case>({.name = "t", .program = program, .distances = {}, .aim = AT_TARGET});
    const auto initial = stage(c, 9);
    const auto host = createScriptHost(base::make<HostOptions>(
        {.package = DODGE(), .params = params, .init = initFor(base::make<SceneLike>({.ctx = initial->ctx, .world = initial->world}), 0)}));
    bool moved = false;
    const bool hit = [&] {
      const auto s = stage(c, 9);
      const auto me = operative(s, 0);
      const double before = me->hp;
      submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", "tickle"}, {"x", me->x}, {"y", me->y}});
      for (double w = 0; w < 40; w++) {
        const auto cmds = host->onWindow(buildPlayerView(s->ctx, s->world, 0))->commands;
        if (cmds.length() > 0) moved = true;
        for (const auto& cmd : cmds) submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
        run(s, 3);
      }
      return me->hp < before - 1;
    }();
    return base::make<TriedResult>({.moved = moved, .hit = hit});
  };
  test::deepEqual(tried(weak), base::make<TriedResult>({.moved = false, .hit = true}), "12 points: below the default of 20, taken");
  test::deepEqual(tried(strong), base::make<TriedResult>({.moved = true, .hit = false}), "90 points: dodged");
  test::deepEqual(tried(stunning), base::make<TriedResult>({.moved = true, .hit = false}), "5 points and a one-second stun: dodged");
  test::deepEqual(tried(weak, base::Json(base::JsonObject{{"min_value", 5}})), base::make<TriedResult>({.moved = true, .hit = false}),
                  "the threshold is a parameter");
}

CL_TEST("dodge library: threats, positions, the hit test and the escape, on a staged shot") {
  const auto c = CASES()[1];
  const auto s = stage(c, 9);
  const auto me = operative(s, 0);
  submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", c->program->id}, {"x", me->x}, {"y", me->y}});
  run(s, 6);
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, R"lua(
    local dodge = require("cyberlane.dodge")
    local cl = require("cyberlane")
    local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end
    local dodger = dodge.new(cl.init)
    function on_window(view)
      local me = view.self
      T("dodge.threats", function()
        local list = dodge.threats(view)
        assert(#list == 1, "one threat, got " .. #list)
        local t = list[1]
        assert(t.kind == "windup" and t.shape == "strip" and t.program == "boulder" and t.def.id == "boulder")
        assert(t.half == 1.5 and math.abs(t.speed - 12 / 30) < 1e-9 and t.left == 13 and t.ux == -1)
      end)
      T("dodge.positions", function()
        local xs, ys = dodge.positions(view, nil)
        assert(xs[0] == me.x and xs[30] == me.x, "standing: no plan, no movement")
        xs, ys = dodge.positions(view, { x = me.x, y = me.y + 3 })
        assert(ys[3] == me.y, "nothing moves before the command window has passed")
        assert(math.abs(ys[4] - (me.y + 5 / 30)) < 1e-9, "then one step per tick")
        assert(math.abs(ys[40] - (me.y + 3)) < 1e-9, "and it stops at the goal")
        xs, ys = dodge.positions(view, { me.x + 1, me.y }, 10)
        assert(#xs == 10 and xs[10] > me.x, "a goal as a pair, a shorter horizon")
      end)
      T("dodge.hit_tick dodge.will_hit", function()
        local t = dodge.threats(view)[1]
        local stay = dodge.will_hit(view, t)
        assert(stay and stay > 10 and stay < 40, "standing still is hit, at tick " .. tostring(stay))
        assert(dodge.will_hit(view, t, { x = me.x, y = me.y + 4 }) == nil, "walking four metres to the side is not")
        assert(dodge.will_hit(view, t, { x = me.x - 4, y = me.y }) ~= nil, "walking away along the shot is")
        local xs, ys = dodge.positions(view, nil)
        assert(dodge.hit_tick(t, xs, ys, me.radius) == stay)
        assert(dodge.hit_tick(t, xs, ys, 0) >= stay, "a smaller body is hit no earlier")
      end)
      T("dodge.escape", function()
        local list = dodge.threats(view)
        local x, y, metres = dodge.escape(view, list)
        assert(x and math.abs(x - me.x) < 1.1 and math.abs(y - me.y) > 1.4, "sideways out of the path")
        assert(metres <= 2.5, "by the short way: " .. metres)
        assert(dodge.will_hit(view, list[1], { x = x, y = y }) == nil)
        local x2, y2 = dodge.escape(view, list, { toward = { x = me.x, y = me.y + 10 } })
        assert(y2 > me.y, "ties go toward the preferred side")
        local x3, y3 = dodge.escape(view, list, { toward = { x = me.x, y = me.y - 10 } })
        assert(y3 < me.y)
        local x4, y4 = dodge.escape(view, list, { blocked = function(px, py) return py > me.y end, toward = { x = me.x, y = me.y + 10 } })
        assert(y4 < me.y, "a refused side is not taken")
        assert(dodge.escape(view, list, { blocked = function() return true end }) == nil)
      end)
      T("dodge.value dodge.worth dodge.MARGIN dodge.HORIZON", function()
        local t = dodge.threats(view)[1]
        local v = dodge.value(view, t)
        assert(math.abs(v - 100 * 100 / 120) < 1e-9, "100 Tech damage against Firewall 20: " .. v)
        assert(dodge.value(view, { kind = "shot" }) == 80, "an unknown Program counts as 80")
        assert(dodge.worth(view, t, v) == true)
        assert(dodge.worth(view, t, 10) == false)
        assert(dodge.worth(view, t, 10, { min_value = 5 }) == true)
        -- A step aside is an attack not made: with attack_cost the hit has to cost more than that many of your
        -- own attacks deal (50 here).
        assert(dodge.worth(view, t, 60, { attack_cost = 1 }) == true, "more than one attack of 50")
        assert(dodge.worth(view, t, 40, { attack_cost = 1 }) == false, "less than one attack: taken")
        assert(dodge.worth(view, t, 40, { attack_cost = 0 }) == true, "off")
        assert(dodge.worth(view, t, 90, { attack_cost = 2 }) == false and dodge.worth(view, t, 110, { attack_cost = 2 }) == true)
        assert(dodge.worth(view, t, 700, { attack_cost = 10 }) == true, "what would kill is dodged whatever a step costs")
        assert(dodge.worth(view, t, 700) == true, "anything that would kill")
        assert(dodge.MARGIN == 0.1 and dodge.HORIZON == 90)
      end)
      T("dodge.new dodger:react dodger:blocks dodger:blocks_stop", function()
        local x, y, threat = dodger:react(view)
        assert(x and threat.program == "boulder")
        assert(dodger.reason == "dodging" and #dodger.threats == 1)
        assert(dodger:blocks(view, me.x - 3, me.y) == true, "a destination inside the path")
        assert(dodger:blocks(view, x, y) == false)
        assert(dodger:blocks_stop(view) == true, "an order to stand here is an order to be hit")
        local calm = dodge.new(cl.init, { worth = function() return false end })
        local nx, why = calm:react(view)
        assert(nx == nil and why == "not worth", "your own rule decides: " .. tostring(why))
        local held = dodge.new(cl.init)
        local copy = cl.copy(view)
        copy.self.rooted = true
        local hx, hwhy = held:react(copy)
        assert(hx == nil and hwhy == "held")
      end)
    end
  )lua",
                            base::make<HostSetup>({.log = log}));
  host->onWindow(buildPlayerView(s->ctx, s->world, 0));
  const auto reason = host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  test::deepEqual(log.filter([](std::string l) { return !base::startsWith(l, "ok "); }), base::Array<std::string>{});
  test::equal(log.length(), 6);
}

// ---- only what can touch an Operative is a threat (balance round 2) ----------------------------------------

/** A ground circle that leaves a zone: 30 Tech damage per pulse, six pulses in three seconds, on the given classes. */
static base::Ref<sim::ProgramDef> bog(base::Array<std::string> affects, double seconds = 3) {
  return active(
      "bog", 0,
      {{"block", "del.circle"},
       {"range", 12},
       {"radius", 2.5},
       {"delay", 0.3},
       {"atPoint", base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                    {"radius", 2.5},
                                                    {"seconds", seconds},
                                                    {"interval", 0.5},
                                                    {"affects", base::toJson(affects)},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}}}});
}

namespace {
struct WatchedResult {
  bool moved;
  double lost;
};
CL_FIELDS(WatchedResult, moved, lost);
}  // namespace

/** Casts the Program at the target, lets the dodging script answer, and reports whether it moved and what it lost. */
static base::Ref<WatchedResult> watched(base::Ref<sim::ProgramDef> program, base::Opt<base::Json> params = base::none) {
  const auto c = base::make<Case>({.name = "t", .program = program, .distances = {}, .aim = AT_TARGET});
  const auto initial = stage(c, 8);
  const auto host = createScriptHost(base::make<HostOptions>(
      {.package = DODGE(), .params = params, .init = initFor(base::make<SceneLike>({.ctx = initial->ctx, .world = initial->world}), 0)}));
  const auto s = stage(c, 8);
  const auto me = operative(s, 0);
  const double before = me->hp;
  test::ok(submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", program->id}, {"x", me->x}, {"y", me->y}}),
           "the cast is accepted");
  bool moved = false;
  for (double w = 0; w < 50; w++) {
    const auto cmds = host->onWindow(buildPlayerView(s->ctx, s->world, 0))->commands;
    if (cmds.length() > 0) moved = true;
    for (const auto& cmd : cmds) submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    run(s, 3);
  }
  const auto reason = host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  return base::make<WatchedResult>({.moved = moved, .lost = base::round(before - me->hp)});
}

namespace {
struct ThreatsSeenResult {
  double now;
  double legacy;
};
CL_FIELDS(ThreatsSeenResult, now, legacy);
}  // namespace

/** How many threats the library lists once the Program's zone lies on the target: as it reads now, and as it read before. */
static base::Ref<ThreatsSeenResult> threatsSeen(base::Ref<sim::ProgramDef> program) {
  const auto c = base::make<Case>({.name = "t", .program = program, .distances = {}, .aim = AT_TARGET});
  const auto s = stage(c, 8);
  const auto me = operative(s, 0);
  test::ok(submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", program->id}, {"x", me->x}, {"y", me->y}}));
  run(s, 15);
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, R"lua(local dodge = require("cyberlane.dodge")
function on_window(view) print(#dodge.threats(view) .. " " .. #dodge.threats(view, true)) end)lua",
                            base::make<HostSetup>({.log = log}));
  host->onWindow(buildPlayerView(s->ctx, s->world, 0));
  const auto reason = host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  const auto counts = base::split(log[0], " ").map([](std::string n) { return base::toNumber(n); });
  return base::make<ThreatsSeenResult>({.now = counts[0], .legacy = counts[1]});
}

CL_TEST("dodge: a zone, a shot and an announced hit that do not touch Operatives are no threat") {
  // The zone on Drones and camps only (a wave clear): nothing to leave, and nothing is lost by staying.
  test::deepEqual(watched(bog({"drone", "neutral"})), base::make<WatchedResult>({.moved = false, .lost = 0}));
  // The library as it was before it read the classes counted it as a threat (and a script that asked it kept
  // its attack back for as long as it stood in the zone).
  test::deepEqual(threatsSeen(bog({"drone", "neutral"})), base::make<ThreatsSeenResult>({.now = 0, .legacy = 1}));
  test::deepEqual(threatsSeen(bog({"operative", "drone", "neutral"})), base::make<ThreatsSeenResult>({.now = 1, .legacy = 1}));
  // The same zone on Operatives. A target that is told to leave when leaving saves a fifth of what it has does
  // leave, also when the zone lands before it can be out: the first pulse is lost, the other five of 25 are
  // not. Before, a target inside a zone that was there found no way out at all.
  const auto real = watched(bog({"operative", "drone", "neutral"}), base::Json(base::JsonObject{{"zone_share", 0.2}}));
  test::equal(real->moved, true);
  test::ok(real->lost >= 10 && real->lost <= 50, base::cat("left after at most two pulses (some of it has regenerated since): lost ", real->lost));
  // By default a zone is left only if it would take all that is left (dodge.ZONE_SHARE; measured in balance
  // round 2: leaving cost the example scripts more than it saved). 150 points of 600 are taken standing.
  const auto stays = watched(bog({"operative", "drone", "neutral"}));
  test::equal(stays->moved, false);
  test::ok(stays->lost >= 130, base::cat("stood through it: lost ", stays->lost));
  // The same zone at seven times the damage would kill: that one is left.
  const auto deadly = active(
      "bog", 0,
      {{"block", "del.circle"},
       {"range", 12},
       {"radius", 2.5},
       {"delay", 0.3},
       {"atPoint", base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                    {"radius", 2.5},
                                                    {"seconds", 3},
                                                    {"interval", 0.5},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 210}}}}}}}});
  const auto lived = watched(deadly);
  test::equal(lived->moved, true);
  test::ok(lived->lost < 600, base::cat("out before the last pulse: lost ", lived->lost));
  const auto frozen = watched(bog({"operative", "drone", "neutral"}), base::Json(base::JsonObject{{"legacy", true}}));
  test::equal(frozen->moved, false, "legacy: finds no way out of a zone it stands in");
  test::ok(frozen->lost >= 130, base::cat("and stands through all six pulses: lost ", frozen->lost));
  // A shot that passes through Operatives without touching them.
  const auto through = active("comb", 0.3,
                              {{"block", "del.line"},
                               {"range", 13},
                               {"width", 1.2},
                               {"speed", 12},
                               {"affects", base::JsonArray{"drone"}},
                               {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                               {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}}}}});
  test::deepEqual(watched(through), base::make<WatchedResult>({.moved = false, .lost = 0}));
  // An area around the caster on Drones only, announced by its wind-up.
  const auto sweep = active("sweep", 0.5,
                            {{"block", "del.nova"},
                             {"radius", 9},
                             {"affects", base::JsonArray{"drone", "neutral"}},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}}}}});
  test::deepEqual(watched(sweep), base::make<WatchedResult>({.moved = false, .lost = 0}));
  // A delivery that touches Operatives and carries nothing hostile for them (its zone is for Drones).
  const auto empty = active(
      "mark", 0,
      {{"block", "del.circle"},
       {"range", 12},
       {"radius", 2.5},
       {"delay", 0.3},
       {"effects", base::JsonArray{}},
       {"atPoint", base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                    {"radius", 2.5},
                                                    {"seconds", 3},
                                                    {"interval", 0.5},
                                                    {"affects", base::JsonArray{"drone"}},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}}}});
  test::deepEqual(watched(empty), base::make<WatchedResult>({.moved = false, .lost = 0}));
}

CL_TEST("dodge: a zone that is there is worth what leaving it saves") {
  const auto c = base::make<Case>({.name = "t", .program = bog({"operative", "drone", "neutral"}), .distances = {}, .aim = AT_TARGET});
  const auto s = stage(c, 8);
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, R"lua(
    local dodge = require("cyberlane.dodge")
    local programs = require("cyberlane.programs")
    local cl = require("cyberlane")
    local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end
    function on_window(view)
      local me = view.self
      local def = cl.player(2).build.programs[1]
      local node = programs.find(def, "wld.zone")
      local pulse = 30 * 100 / 120
      local function zone(left, dx)
        return { kind = "zone", shape = "circle", x = me.x + (dx or 0), y = me.y, radius = 2.5, from = 1, to = left, def = def, seat = 2, program = "bog", node = node }
      end
      T("a fresh zone around you: the pulses after the moment you can be out", function()
        -- Three metres to its edge at a sixth of a metre per tick, one command window first: out at tick 21.
        -- It pulses at ticks 0, 15, 30, 45, 60 and 75: four of the six are saved.
        local v = dodge.value(view, zone(90))
        assert(math.abs(v - 4 * pulse) < 1e-9, "got " .. v)
      end)
      T("dodge.ZONE_SHARE: a zone about to end is worth nothing, and nothing is never worth a step", function()
        assert(dodge.ZONE_SHARE == 1)
        assert(dodge.value(view, zone(20)) == 0)
        assert(dodge.worth(view, zone(20), 0, { min_value = 0 }) == false)
      end)
      T("a zone you stand in is left only if that saves a share of what you have; one you are not in is avoided for less", function()
        local v = dodge.value(view, zone(90))
        assert(dodge.worth(view, zone(90), v) == false, "100 of 600 points: stay, by default")
        assert(dodge.worth(view, zone(90), v, { zone_share = 0.1 }) == true, "a tenth is enough for a script that says so")
        assert(dodge.worth(view, zone(90), 700) == true, "what would kill is always left")
        assert(dodge.worth(view, zone(90, 6), 75) == true, "not walking in costs little: the ordinary threshold")
        assert(dodge.worth(view, zone(90, 6), 10) == false)
      end)
      T("a zone you are not in is worth half the pulses it has left: whoever walks in does not stay for all of it", function()
        assert(math.abs(dodge.value(view, zone(90, 6)) - 3 * pulse) < 1e-9)
        assert(math.abs(dodge.value(view, zone(40, 6)) - 1 * pulse) < 1e-9, "at 50 ticks of age the pulses at 60 and 75 are left: " .. dodge.value(view, zone(40, 6)))
      end)
      T("without the block it comes from, the old reading: half of the Program's pulses", function()
        local t = zone(90)
        t.node = nil
        assert(math.abs(dodge.value(view, t) - 3 * pulse) < 1e-9)
      end)
    end
  )lua",
                            base::make<HostSetup>({.log = log}));
  host->onWindow(buildPlayerView(s->ctx, s->world, 0));
  const auto reason = host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  test::deepEqual(log.filter([](std::string l) { return !base::startsWith(l, "ok "); }), base::Array<std::string>{});
  test::equal(log.length(), 5);
}

}  // namespace cl::script
