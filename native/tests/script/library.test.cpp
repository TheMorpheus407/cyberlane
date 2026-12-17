// The helper library, function by function. The tests are written in Lua and run through the host, so they
// exercise the library exactly as a script would use it. T(name, fn) runs one test; its name starts with the
// functions it covers, and test/reference.test.ts checks that every documented function is named somewhere.
#include <string>

#include "base/test.h"
#include "bots/builds.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/drones.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {

static base::Array<std::string> luaTests(base::Ref<sim::Scene> s, double seat, std::string startCode, std::string windowCode = "",
                                         double windows = 1);
static base::Ref<sim::Scene> kitScene(base::Array<base::Ref<sim::ProgramDef>> programs, base::Record<double> augments = {});
std::string luaTable(base::Json value);

static const std::string HARNESS = R"lua(
local function T(name, fn)
  local ok, err = pcall(fn)
  print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err))))
end
local function eq(a, b, what)
  if a ~= b then error((what or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a), 2) end
end
local function near(a, b, eps, what)
  if type(a) ~= "number" or math.abs(a - b) > (eps or 1e-6) then error((what or "value") .. ": expected about " .. tostring(b) .. ", got " .. tostring(a), 2) end
end
local function truthy(v, what) if not v then error((what or "value") .. " should hold", 2) end end
local function falsy(v, what) if v then error((what or "value") .. " should not hold", 2) end end
)lua";

/** Runs Lua tests. `windowCode` runs inside on_window (it sees `view`), `startCode` at load. Fails on any FAIL line. */
static base::Array<std::string> luaTests(base::Ref<sim::Scene> s, double seat, std::string startCode, std::string windowCode, double windows) {
  const base::Array<std::string> log;
  const auto main = base::cat(HARNESS, "\n", startCode, "\nlocal window_count = 0\nfunction on_window(view)\n  window_count = window_count + 1\n",
                              windowCode, "\nend");
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), seat, main,
                            base::make<HostSetup>({.limits = base::make<HostLimitsPatch>({.instructionsPerWindow = 20'000'000}), .log = log}));
  auto haltReason = host->haltReason();
  test::equal(haltReason, base::none, haltReason ? haltReason->detail : "");
  for (double w = 0; w < windows; w++) {
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, seat));
    haltReason = host->haltReason();
    test::equal(haltReason, base::none, haltReason ? haltReason->detail : "");
    for (const auto& cmd : result->commands) sim::send(s, seat, cmd);
    if (w + 1 < windows) sim::run(s, s->ctx->windowTicks);
  }
  const auto failed = log.filter([&](std::string l) { return !base::startsWith(l, "ok "); });
  test::deepEqual(failed, base::Array<std::string>{}, "Lua tests");
  test::ok(log.length() > 0, "at least one Lua test ran");
  return log;
}

CL_TEST("geometry") {
  const auto out = luaTests(sim::scene(), 0, R"lua(
    local geo = require("cyberlane.geometry")
    local cl = require("cyberlane")
    T("geometry.dist geometry.dist2 geometry.between geometry.gap", function()
      eq(geo.dist(0, 0, 3, 4), 5)
      eq(geo.dist2(0, 0, 3, 4), 25)
      eq(geo.between({ x = 1, y = 1 }, { x = 4, y = 5 }), 5)
      eq(geo.gap({ x = 0, y = 0 }, { x = 10, y = 0, radius = 1.5 }), 8.5, "centre to edge")
      eq(geo.gap({ x = 0, y = 0 }, { x = 10, y = 0 }), 10, "a point has no radius")
    end)
    T("geometry.normalize geometry.toward geometry.lerp geometry.perp geometry.dot geometry.cross", function()
      local ux, uy, len = geo.normalize(0, 5)
      eq(ux, 0) eq(uy, 1) eq(len, 5)
      local zx, zy, zl = geo.normalize(0, 0)
      eq(zx, 0) eq(zy, 0) eq(zl, 0)
      local x, y = geo.toward(0, 0, 10, 0, 3)
      eq(x, 3) eq(y, 0)
      x, y = geo.toward(0, 0, 10, 0, -2)
      eq(x, -2, "negative metres lead away")
      x, y = geo.toward(1, 1, 1, 1, 5)
      eq(x, 1, "no direction: stay")
      x, y = geo.lerp(0, 0, 10, 20, 0.25)
      eq(x, 2.5) eq(y, 5)
      local px, py = geo.perp(1, 0)
      eq(px, 0) eq(py, 1)
      eq(geo.dot(1, 2, 3, 4), 11)
      eq(geo.cross(1, 0, 0, 1), 1, "b to the left of a")
    end)
    T("geometry.project geometry.closest_on_segment geometry.dist_to_segment", function()
      local a, c = geo.project(5, 2, 0, 0, 1, 0)
      eq(a, 5) eq(c, 2)
      local x, y, t = geo.closest_on_segment(5, 3, 0, 0, 10, 0)
      eq(x, 5) eq(y, 0) eq(t, 0.5)
      x, y, t = geo.closest_on_segment(-4, 3, 0, 0, 10, 0)
      eq(x, 0) eq(t, 0, "clamped to the start")
      eq(geo.dist_to_segment(12, 0, 0, 0, 10, 0), 2)
      eq(geo.dist_to_segment(3, 3, 5, 5, 5, 5), geo.dist(3, 3, 5, 5), "a segment without length")
    end)
    T("geometry.in_circle geometry.in_strip geometry.in_cone", function()
      truthy(geo.in_circle(1, 1, 0, 0, 1.5))
      falsy(geo.in_circle(2, 2, 0, 0, 1.5))
      truthy(geo.in_strip(5, 0.9, 0, 0, 1, 0, 10, 1))
      falsy(geo.in_strip(5, 1.1, 0, 0, 1, 0, 10, 1), "beside the strip")
      falsy(geo.in_strip(11, 0, 0, 0, 1, 0, 10, 1), "beyond its end")
      falsy(geo.in_strip(-1, 0, 0, 0, 1, 0, 10, 1), "behind its start")
      truthy(geo.in_cone(5, 2, 0, 0, 1, 0, 10, 60))
      falsy(geo.in_cone(5, 4, 0, 0, 1, 0, 10, 60), "outside the angle")
      falsy(geo.in_cone(11, 0, 0, 0, 1, 0, 10, 60), "outside the range")
      truthy(geo.in_cone(0, 0, 0, 0, 1, 0, 10, 60), "the apex is inside")
    end)
    T("geometry.intercept", function()
      -- A target walking across at 5 m/s, a shot of 20 m/s from 10 m away.
      local x, y, t = geo.intercept(0, 0, 20, 10, 0, 0, 5)
      near(geo.dist(0, 0, x, y), 20 * t, 1e-9, "the shot is there when the target is")
      near(y, 5 * t, 1e-9)
      near(x, 10, 1e-9)
      local sx, sy, st = geo.intercept(0, 0, 20, 10, 0, 0, 0)
      eq(sx, 10) eq(st, 0.5, "a standing target")
      eq(geo.intercept(0, 0, 5, 10, 0, 20, 0), nil, "a target that runs away faster than the shot")
    end)
    T("geometry.walkable", function()
      local map = cl.init.map
      truthy(geo.walkable(map, 40, 20), "the middle of the lane")
      falsy(geo.walkable(map, 40, 30), "beside the lane")
      truthy(geo.walkable(map, 40, 25.9), "just inside the edge")
      falsy(geo.walkable(map, 40, 25.9, 0.5), "but not with half a metre of clearance")
      truthy(geo.walkable(map, 40, 6), "the alley")
    end)
    T("geometry.lane geometry.progress geometry.point_at geometry.lane_direction", function()
      local map = cl.init.map
      local a = geo.lane(map, "mid", "A")
      local b = geo.lane(map, "mid", "B")
      eq(a.id, "mid")
      eq(a.pts[1].x, 10, "team A starts at its own base")
      eq(b.pts[1].x, 70, "team B at the other")
      eq(a.length, 60)
      local s, off = geo.progress(a, 40, 23)
      eq(s, 30) eq(off, 3)
      eq((geo.progress(b, 40, 23)), 30)
      eq((geo.progress(b, 60, 20)), 10, "ten metres down the lane as team B sees it")
      local x, y = geo.point_at(a, 25)
      eq(x, 35) eq(y, 20)
      x = geo.point_at(a, 1000)
      eq(x, 70, "clamped to the end")
      local ux = geo.lane_direction(a, 30)
      eq(ux, 1)
      eq((geo.lane_direction(b, 30)), -1)
      eq(geo.lane(map, "nowhere", "A").id, "mid", "an unknown lane gives the first")
    end)
  )lua");
  test::equal(out.length(), 7);
}

static base::Ref<bots::StepProgram> NEEDLE() {
  static thread_local const auto value =
      bots::BUILDS()["poke"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "needle"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> LANCE() {
  static thread_local const auto value =
      bots::BUILDS()["poke"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "lance"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> LOCK() {
  static thread_local const auto value =
      bots::BUILDS()["burst"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "lock"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> MIRE() {
  static thread_local const auto value =
      bots::BUILDS()["zone"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "mire"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> PULSE() {
  static thread_local const auto value =
      bots::BUILDS()["zone"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "pulse"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> LUNGE() {
  static thread_local const auto value =
      bots::BUILDS()["assassin"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "lunge"; })
          ->as<bots::StepProgram>();
  return value;
}

static base::Ref<bots::StepProgram> STING() {
  static thread_local const auto value =
      bots::BUILDS()["onhit"]
          ->opening.find([](bots::Step s) { return s.is<bots::StepProgram>() && s.as<bots::StepProgram>()->program->id == "sting"; })
          ->as<bots::StepProgram>();
  return value;
}

/** Seat 0 at (36, 20) with a kit of Programs; an enemy Operative 5 m in front of it. */
static base::Ref<sim::Scene> kitScene(base::Array<base::Ref<sim::ProgramDef>> programs, base::Record<double> augments) {
  const auto s = sim::scene();
  sim::equip(s, 0, programs, augments);
  sim::place(s, sim::operative(s, 0), 36, 20);
  sim::place(s, sim::operative(s, 1), 14, 20);
  sim::place(s, sim::operative(s, 2), 41, 20);
  sim::place(s, sim::operative(s, 3), 68, 20);
  return s;
}

CL_TEST("programs: reading definitions") {
  const auto s = kitScene(
      {NEEDLE()->program, LANCE()->program, LOCK()->program, MIRE()->program, PULSE()->program, LUNGE()->program, STING()->program, bots::UPLINK()},
      {{"compute", 2}, {"weapon", 1}});
  luaTests(s, 0, R"lua(
    local programs = require("cyberlane.programs")
    local cl = require("cyberlane")
    )lua",
           R"lua(
    local def = function(id) return cl.program(id) end
    T("programs.amount", function()
      eq(programs.amount(40), 40)
      eq(programs.amount({ flat = 70, compute = 0.6 }, { compute = 40 }), 94)
      eq(programs.amount({ flat = 15, weaponPower = 0.6, maxIntegrity = 0.1 }, { weaponPower = 50, maxIntegrity = 600 }), 105)
      eq(programs.amount({ flat = 70, compute = 0.6 }), 70, "without stats the scaling parts count as 0")
      eq(programs.amount(nil), 0)
    end)
    T("programs.walk programs.find programs.find_all", function()
      local blocks = {}
      programs.walk(def("lance"), function(node, parent, slot) blocks[#blocks + 1] = node.block end)
      eq(table.concat(blocks, " "), "act.active del.line dmg.direct cc.slow hit.pierce act.charges rch.time res.cost")
      eq(programs.find(def("lance"), "cc.slow").pct, 0.3)
      eq(programs.find(def("lance"), "cc.stun"), nil)
      eq(#programs.find_all(def("lance"), "dmg.direct"), 1)
      eq(#programs.find_all(def("mire"), "del.circle"), 1)
    end)
    T("programs.kind programs.cast_time programs.cost programs.max_charges programs.recharge_seconds", function()
      eq(programs.kind(def("needle")), "active")
      eq(programs.kind(def("sting")), "passive")
      eq(programs.kind(def("uplink")), "channel")
      eq(programs.cast_time(def("needle")), 0.1)
      eq(programs.cast_time(def("lock")), 0)
      eq(programs.cast_time(def("uplink")), 4, "a channel's length")
      eq(programs.cost(def("needle")).bandwidth, 25)
      eq(programs.cost(def("lunge")).energy, 50)
      eq(programs.cost(def("sting")).bandwidth, 0)
      eq(programs.max_charges(def("needle")), 1)
      eq(programs.max_charges(def("sting")), 0)
      eq(programs.recharge_seconds(def("lance")), 9)
      eq(programs.recharge_seconds(def("sting")), nil)
    end)
    T("programs.deliveries programs.aim", function()
      local list = programs.deliveries(def("mire"))
      eq(#list, 1)
      eq(list[1].shape, "circle") eq(list[1].delay, 0.4) eq(list[1].hostile, true)
      eq(programs.deliveries(def("needle"))[1].shape, "line")
      eq(programs.deliveries(def("pulse"))[1].shape, "nova")
      eq(programs.deliveries(def("lock"))[1].shape, "enemy")
      eq(programs.deliveries(def("uplink"))[1], nil, "a teleport is no delivery")
      eq(programs.aim(def("needle")), "point")
      eq(programs.aim(def("mire")), "point")
      eq(programs.aim(def("lock")), "enemy")
      eq(programs.aim(def("lunge")), "enemy")
      eq(programs.aim(def("pulse")), "none")
      eq(programs.aim(def("uplink")), "none")
      local delayed = { id = "d", root = { block = "act.active", ["do"] = { { block = "del.delay", seconds = 1.5, ["then"] = { { block = "del.nova", radius = 4, effects = {} } } } } } }
      eq(programs.deliveries(delayed)[1].delay, 1.5, "a timer's delay is added")
      local dash = { id = "s", root = { block = "act.active", ["do"] = { { block = "mob.dash", distance = 7 } } } }
      eq(programs.aim(dash), "point")
      eq(programs.deliveries(dash)[1].shape, "dash")
    end)
    T("programs.range programs.cast_range", function()
      eq(programs.range(def("needle")), 13)
      eq(programs.range(def("mire")), 13.6, "cast range plus radius")
      eq(programs.cast_range(def("mire")), 11)
      eq(programs.range(def("pulse")), 3.5)
      eq(programs.cast_range(def("pulse")), 3.5)
      eq(programs.cast_range(def("lock")), 8)
      eq(programs.range(def("uplink")), 0)
    end)
    T("programs.stats", function()
      local mine = programs.stats(cl.player(0), cl.init.balance)
      eq(mine.compute, 40) eq(mine.weaponPower, 65) eq(mine.maxIntegrity, 600) eq(mine.plating, 20)
      local theirs = programs.stats(cl.player(2), cl.init.balance)
      eq(theirs.weaponPower, 50) eq(theirs.attacksPerSecond, 1) eq(theirs.moveSpeed, 5)
    end)
    T("programs.damage programs.control programs.describe", function()
      local stats = programs.stats(cl.player(0), cl.init.balance)
      eq(programs.damage(def("needle"), stats), 60 + 0.6 * 40)
      eq(programs.damage(def("needle")), 60)
      near(programs.damage(def("needle"), stats, { firewall = 20, plating = 0 }), 84 * 100 / 120, 1e-9, "Tech damage meets Firewall")
      near(programs.damage(def("lunge"), stats, { firewall = 0, plating = 100 }), (15 + 0.6 * 65) / 2, 1e-9, "Kinetic damage meets Plating")
      eq(programs.damage(def("lock"), stats), 10)
      near(programs.damage(def("mire"), stats), 3 * (8 + 0.1 * 40), 1e-9, "half of the six pulses of the zone")
      eq(programs.damage(def("uplink"), stats), 0)
      local c = programs.control(def("lock"))
      eq(c.stun, 0.8) eq(c.hold, 0.8) eq(c.slow, 0)
      c = programs.control(def("lance"))
      eq(c.slow, 0.3) eq(c.slowSeconds, 1.5) eq(c.hold, 0)
      eq(programs.control(def("pulse")).knockback, 2)
      local d = programs.describe(def("lance"), stats)
      eq(d.id, "lance") eq(d.kind, "active") eq(d.aim, "point") eq(d.castTime, 0.2) eq(d.range, 14)
      eq(d.cost.bandwidth, 45) eq(d.maxCharges, 1) eq(d.rechargeSeconds, 9) eq(d.damage, 60 + 0.5 * 40) eq(d.control.slow, 0.3)
      eq(#d.deliveries, 1)
    end)
    T("programs.touches programs.effect", function()
      local stats = programs.stats(cl.player(0), cl.init.balance)
      -- Classes: the list of the block, and the vocabulary's defaults for a definition written by hand.
      truthy(programs.touches(programs.find(def("lock"), "del.target_enemy"), "operative"))
      falsy(programs.touches(programs.find(def("lock"), "del.target_enemy"), "drone"), "the Lock names Operatives only")
      truthy(programs.touches({ block = "del.line" }, "drone"), "default: everything but structures")
      falsy(programs.touches({ block = "del.line" }, "structure"))
      falsy(programs.touches({ block = "del.global" }, "drone"), "default of a global effect: Operatives")
      truthy(programs.touches({ block = "del.attack" }, "structure"))
      truthy(programs.touches({ block = "wld.zone", affects = { "drone", "neutral" } }, "neutral"))
      falsy(programs.touches({ block = "wld.zone", affects = { "drone", "neutral" } }, "operative"))
      -- One hit of a shot: its damage and its control.
      local shot = programs.effect(programs.find(def("lance"), "del.line"), stats, nil, "operative")
      eq(shot.damage, 60 + 0.5 * 40) eq(shot.slow, 0.3) eq(shot.slowSeconds, 1.5) eq(shot.hold, 0) eq(shot.blocks, 2) eq(shot.zone, nil)
      eq(programs.effect(programs.find(def("lock"), "del.target_enemy"), stats, nil, "operative").hold, 0.8)
      eq(programs.effect(programs.find(def("lock"), "del.target_enemy"), stats, nil, "drone").blocks, 0, "nothing for a class it does not touch")
      -- A circle that leaves a zone: the hit itself carries nothing, the zone is kept apart, pulse by pulse.
      local circle = programs.effect(programs.find(def("mire"), "del.circle"), stats, nil, "operative")
      eq(circle.damage, 0) eq(circle.blocks, 0)
      near(circle.zone.damage, 8 + 0.1 * 40, 1e-9, "one pulse") eq(circle.zone.interval, 0.5) eq(circle.zone.seconds, 3) eq(circle.zone.slow, 0.3)
      local zone = programs.effect(programs.find(def("mire"), "wld.zone"), stats, { firewall = 100, plating = 0 }, "operative")
      near(zone.damage, (8 + 0.1 * 40) / 2, 1e-9, "one pulse against Firewall") eq(zone.interval, 0.5)
      -- The same zone on Drones only: nothing for an Operative, the wave clear for a Drone.
      local wave = cl.copy(def("mire"))
      programs.find(wave, "wld.zone").affects = { "drone", "neutral" }
      local on_me = programs.effect(programs.find(wave, "del.circle"), stats, nil, "operative")
      eq(on_me.blocks, 0) eq(on_me.zone, nil, "a zone that does not touch the class is not there for it")
      near(programs.effect(programs.find(wave, "del.circle"), stats, nil, "drone").zone.damage, 12, 1e-9)
      eq(programs.effect(programs.find(wave, "wld.zone"), stats, nil, "operative").blocks, 0)
      eq(programs.damage(wave, stats, nil, "operative"), 0, "programs.damage with a class")
      near(programs.damage(wave, stats, nil, "drone"), 3 * 12, 1e-9)
      near(programs.damage(wave, stats), 3 * 12, 1e-9, "without a class: whatever it touches")
    end)
    )lua");
}

CL_TEST("targeting") {
  const auto s = kitScene({}, {{"weapon", 2}});
  sim::equip(s, 2, {}, {{"plating", 3}, {"weapon", 1}, {"fireRate", 2}});
  sim::operative(s, 2)->hp = 300;
  sim::place(s, sim::operative(s, 2), 41, 20);
  sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 39, 22);
  sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::ranged, 44, 18)->hp = 50;
  sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::siege, 46, 20);
  sim::run(s, 1);
  luaTests(s, 0, R"lua(
    local targeting = require("cyberlane.targeting")
    local cl = require("cyberlane")
    )lua",
           R"lua(
    local me = view.self
    local drones = cl.enemies("drone")
    T("targeting.in_reach", function()
      eq(#drones, 3)
      local n = 0
      for i = 1, #drones do if targeting.in_reach(me, drones[i]) then n = n + 1 end end
      eq(n, 1, "only the melee Drone is inside 6 m")
      truthy(targeting.in_reach(me, { x = 43, y = 20, radius = 1 }), "centre to edge")
      falsy(targeting.in_reach(me, { x = 43.5, y = 20, radius = 1 }))
      truthy(targeting.in_reach(me, { x = 43.5, y = 20, radius = 1 }, 0.5))
    end)
    T("targeting.within targeting.count_near targeting.nearest targeting.lowest targeting.best", function()
      eq(#targeting.within(drones, me.x, me.y, 9), 2)
      eq(targeting.count_near(drones, me.x, me.y, 9), 2)
      eq(targeting.count_near(drones, me.x, me.y, 100), 3)
      local n, d = targeting.nearest(drones, me.x, me.y)
      eq(n.subtype, "melee") near(d, math.sqrt((n.x - me.x) ^ 2 + (n.y - me.y) ^ 2), 1e-9)
      eq((targeting.nearest({}, 0, 0)), nil)
      eq(targeting.lowest(drones).subtype, "ranged")
      eq(targeting.lowest({}), nil)
      local b, score = targeting.best(drones, function(u) if u.subtype ~= "siege" then return u.maxIntegrity end end)
      eq(b.subtype, "melee") eq(score, 300)
    end)
    T("targeting.time_to_kill", function()
      eq(targeting.time_to_kill(300, 100, 0, 100), 3)
      eq(targeting.time_to_kill(300, 100, 100, 100), 6, "a defence of 100 halves the damage")
      eq(targeting.time_to_kill(300, 0, 0, 100), math.huge)
    end)
    T("targeting.duel", function()
      local foe = cl.enemies("operative")[1]
      local kill, die = targeting.duel(view, foe)
      -- Mine: 80 damage a second against Plating 50. Theirs: 65 * 1.2 against my Plating 20.
      near(kill, foe.integrity / (80 * 100 / 150), 1e-9)
      near(die, 600 / (65 * 1.2 * 100 / 120), 1e-9)
      local kill2, die2 = targeting.duel(view, foe, 2, 3)
      near(kill2, kill / 2, 1e-9) near(die2, die / 3, 1e-9)
    end)
    T("targeting.focus", function()
      local foes = cl.enemies()
      eq(targeting.focus(view, foes).kind, "operative", "Drones are not focus targets")
      eq(targeting.focus(view, foes, { extra = -2 }), nil, "out of the narrowed reach")
      eq(targeting.focus(view, {}), nil)
      local two = { { id = 1, kind = "operative", x = me.x + 2, y = me.y, radius = 0.5, integrity = 500, shield = 0, disabled = false, rooted = false },
                    { id = 2, kind = "operative", x = me.x + 3, y = me.y, radius = 0.5, integrity = 600, shield = 0, disabled = true, rooted = false } }
      eq(targeting.focus(view, two).id, 2, "a stunned target counts as a third easier")
      two[2].disabled = false
      eq(targeting.focus(view, two).id, 1)
      eq(targeting.focus(view, two, { prefer = 2 }).id, 2)
    end)
    )lua");
}

CL_TEST("resources: charges and costs") {
  const auto s = kitScene({NEEDLE()->program, LANCE()->program, LUNGE()->program, STING()->program});
  const auto p = s->world->players[0];
  const auto state = [&](std::string id) {
    return *p->programs.find([&](base::Ref<sim::ProgramState> x) { return x->prog->id == id; });
  };
  state("lance")->charges = 0;
  state("lance")->fill = 0.25;
  sim::operative(s, 0)->bw = 60;
  sim::operative(s, 0)->en = 49;
  sim::operative(s, 0)->hp = 150;
  luaTests(s, 0, R"lua(local resources = require("cyberlane.resources"))lua", R"lua(
    T("resources.state resources.charges", function()
      eq(resources.state(view, "needle").charges, 1)
      eq(resources.state(view, "nothing"), nil)
      eq(resources.charges(view, "needle"), 1)
      eq(resources.charges(view, "lance"), 0)
      eq(resources.charges(view, "nothing"), 0)
    end)
    T("resources.affordable resources.ready resources.uses", function()
      truthy(resources.affordable(view, "needle"), "25 of 60 Bandwidth")
      falsy(resources.affordable(view, "lunge"), "50 Energy with 49")
      falsy(resources.affordable(view, "nothing"))
      truthy(resources.ready(view, "needle"))
      falsy(resources.ready(view, "lance"), "no charge")
      falsy(resources.ready(view, "lunge"), "no Energy")
      falsy(resources.ready(view, "nothing"))
      eq(resources.uses(view, "needle"), 1, "one charge")
      eq(resources.uses(view, "lance"), 0)
      eq(resources.uses(view, "lunge"), 0)
    end)
    T("resources.seconds_to_charge", function()
      eq(resources.seconds_to_charge(view, "needle"), 0)
      near(resources.seconds_to_charge(view, "lance"), 0.75 * 9, 1e-9)
      eq(resources.seconds_to_charge(view, "sting"), math.huge)
      eq(resources.seconds_to_charge(view, "nothing"), math.huge)
    end)
    T("resources.share resources.bandwidth_share resources.keeps", function()
      eq(resources.share(view), 0.25)
      eq(resources.bandwidth_share(view), 0.2)
      truthy(resources.keeps(view, "needle", 30), "60 - 25 leaves 35")
      falsy(resources.keeps(view, "needle", 40))
      falsy(resources.keeps(view, "lunge", 0), "cannot even pay it")
    end)
    )lua");
}

CL_TEST("track: memory across windows") {
  const auto s = kitScene({});
  sim::place(s, sim::operative(s, 2), 44, 20);
  sim::send(s, 2, base::make<sim::CommandMove>({.x = 44, .y = 26}));
  sim::run(s, 1);
  sim::hit(s, sim::operative(s, 0), 30, sim::operative(s, 2));
  sim::run(s, 2);
  luaTests(s, 0, R"lua(
    local track = require("cyberlane.track")
    local cl = require("cyberlane")
    local tracker = track.new(cl.init)
    T("track.new", function() eq(tracker:enemies_alive({ players = {}, team = "A" }), 0) end)
    )lua",
           R"lua(
    tracker:update(view)
    local foe = cl.enemies("operative")[1]
    if window_count == 1 then
      T("tracker:update tracker:velocity first sight", function()
        local vx, vy = tracker:velocity(foe)
        eq(vx, 0) eq(vy, 0, "nothing to compare with yet")
      end)
      T("tracker:hurt_within tracker:attacked_within", function()
        truthy(tracker:hurt_within(1))
        eq(tracker:attacked_within(1), foe.id)
      end)
    elseif window_count == 4 then
      T("tracker:velocity tracker:lead tracker:last_seen", function()
        local vx, vy = tracker:velocity(foe)
        near(vx, 0, 0.5) near(vy, 5, 0.1, "walking down at 5 m/s")
        local x, y = tracker:lead(foe, 0.5)
        near(x, foe.x + vx * 0.5, 1e-6) near(y, foe.y + vy * 0.5, 1e-6)
        local frozen = { id = foe.id, x = foe.x, y = foe.y, rooted = true }
        local fx, fy = tracker:lead(frozen, 0.5)
        eq(fy, foe.y, "a rooted unit stays where it is")
        eq(tracker:last_seen(foe.id).x, foe.x)
        eq(tracker:last_seen(99999), nil)
      end)
      T("tracker:aim", function()
        local me = view.self
        local x, y, t = tracker:aim(me, foe, 20, 0.2)
        local vx, vy = tracker:velocity(foe)
        -- The shot leaves 0.2 s from now and then meets the walking target.
        near(y, foe.y + vy * t, 1e-6)
        near(x, foe.x + vx * t, 1e-6)
        near(math.sqrt((x - me.x) ^ 2 + (y - me.y) ^ 2), 20 * (t - 0.2), 1e-6)
      end)
      T("tracker:is_down tracker:enemies_alive", function()
        falsy(tracker:is_down(2))
        eq(tracker:enemies_alive(view), 2)
        tracker:update({ tick = view.tick, entities = {}, self = view.self, events = { { type = "kill", tick = view.tick, victimSeat = 2, killerSeat = 0, assistSeats = {} } } })
        truthy(tracker:is_down(2), "the kill feed says so")
        eq(tracker:enemies_alive(view), 1)
        tracker.tick = view.tick + 8 * cl.init.tickRate + 1
        falsy(tracker:is_down(2), "8 s respawn in the first minute")
        tracker.tick = view.tick
      end)
      T("tracker:hurt_within later", function()
        falsy(tracker:attacked_within(0.1))
        truthy(tracker:hurt_within(5))
      end)
    end
    )lua",
           4);
}

CL_TEST("lasthit: published numbers and flight") {
  const auto s = kitScene({}, {{"weapon", 1}});
  sim::equip(s, 2, {}, {{"plating", 2}, {"firewall", 1}});
  sim::place(s, sim::operative(s, 2), 41, 20);
  sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::siege, 40, 17);
  sim::run(s, 1);
  luaTests(s, 0, R"lua(
    local lasthit = require("cyberlane.lasthit")
    local cl = require("cyberlane")
    )lua",
           R"lua(
    T("lasthit.mitigate lasthit.flight_steps", function()
      eq(lasthit.mitigate(100, 0, 100), 100)
      eq(lasthit.mitigate(100, 100, 100), 50)
      eq(lasthit.mitigate(100, -50, 100), 100, "a defence below zero counts as zero")
      eq(lasthit.flight_steps(5.5, 0.5, 25 / 30), 6)
      eq(lasthit.flight_steps(0.6, 0.5, 25 / 30), 1, "at least one step")
      eq(lasthit.flight_steps(5, 0.4, 0), 0, "melee lands at once")
    end)
    T("lasthit.defence lasthit.reward", function()
      local foe = cl.enemies("operative")[1]
      local siege = cl.enemies("drone")[1]
      truthy(foe, "the enemy Operative is in sight") truthy(siege, "the siege Drone is in sight")
      eq(lasthit.defence(cl.init, view, foe, "kinetic"), 40)
      eq(lasthit.defence(cl.init, view, foe, "tech"), 30)
      eq(lasthit.defence(cl.init, view, foe, "override"), 0)
      eq(lasthit.defence(cl.init, view, siege, "kinetic"), cl.init.balance.drones.types.siege.plating)
      eq(lasthit.reward(cl.init, siege), 45)
      eq(lasthit.reward(cl.init, foe), 0)
    end)
    )lua");
}

CL_TEST("shop: editing builds and comparing prices") {
  const auto s = kitScene({NEEDLE()->program}, {{"weapon", 1}});
  s->world->players[0]->credits = 900;
  luaTests(s, 0,
           base::cat(R"lua(
    local shop = require("cyberlane.shop")
    local cl = require("cyberlane")
    local LOCK = )lua",
                     luaTable(base::toJson(LOCK()->program)), R"lua(
    local LANCE = )lua",
                     luaTable(base::toJson(LANCE()->program)), R"lua(
    )lua"),
           R"lua(
    local build = cl.build()
    T("shop.with_augment shop.with_program shop.without_program shop.has_program", function()
      local a = shop.with_augment(build, "weapon")
      eq(a.augments.weapon, 2) eq(build.augments.weapon, 1, "the original is untouched")
      eq(shop.with_augment(build, "plating", 3).augments.plating, 3)
      local b = shop.with_program(build, LOCK)
      eq(#b.programs, 2) eq(#build.programs, 1)
      truthy(shop.has_program(b, "lock")) falsy(shop.has_program(build, "lock"))
      local again = shop.with_program(b, shop.tune(LOCK, "del.target_enemy", "range", 5))
      eq(#again.programs, 2, "the same id is replaced, not added")
      eq(again.programs[2].root["do"][1].range, 5)
      eq(#shop.without_program(b, "needle").programs, 1)
      eq(shop.without_program(b, "needle").programs[1].id, "lock")
    end)
    T("shop.tune", function()
      local shorter = shop.tune(LANCE, "del.line", "range", 9)
      eq(shorter.root["do"][1].range, 9) eq(LANCE.root["do"][1].range, 14, "a copy")
      eq(shop.tune(LANCE, "hit.pierce", "max", 2).root["do"][1].hit.max, 2, "blocks anywhere in the tree")
      falsy(pcall(shop.tune, LANCE, "del.cone", "range", 9), "a block the Program does not have")
    end)
    T("shop.cost", function()
      eq(shop.cost(view, build), 0, "what you own costs nothing")
      local more = shop.cost(view, shop.with_augment(build, "weapon"))
      truthy(more > 100, "one more level of weapon costs Credits")
      eq(more, cl.price(shop.with_augment(build, "weapon")) - view.self.buildPrice)
      eq(shop.cost(view, shop.without_program(build, "needle")), 0, "a smaller build costs nothing and pays nothing back")
      local none, reason = shop.cost(view, { augments = { weapon = 1000 }, programs = {} })
      eq(none, nil) truthy(reason)
    end)
    T("shop.cheapest", function()
      local a, b, c = shop.with_augment(build, "weapon"), shop.with_augment(build, "plating"), { augments = { nonsense = 1 }, programs = {} }
      local best, cost, index = shop.cheapest(view, { a, c, b })
      eq(index, 3, "plating is the cheaper Augment") eq(best, b) eq(cost, shop.cost(view, b))
      eq(shop.cheapest(view, { c }), nil)
    end)
    T("shop.prefer", function()
      -- The same shot as a skillshot and as the targeted variant: what does the certainty cost?
      local skill = { id = "bolt", root = { block = "act.active", castTime = 0.15, charges = { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = 10 } } },
        ["do"] = { { block = "del.line", range = 9, width = 0.8, speed = 18, affects = { "operative" }, onHit = { { block = "dmg.direct", amount = 60 } } } } } }
      local targeted = cl.copy(skill)
      targeted.root["do"] = { { block = "del.target_enemy", range = 9, affects = { "operative" }, effects = { { block = "dmg.direct", amount = 60 } } } }
      local base, better = shop.with_program(build, skill), shop.with_program(build, targeted)
      local extra = shop.cost(view, better) - shop.cost(view, base)
      truthy(extra > 0, "targeted delivery costs more than the skillshot")
      local pick, cost, which = shop.prefer(view, base, better, extra + 1)
      eq(which, "better") eq(pick, better) eq(cost, shop.cost(view, better))
      pick, cost, which = shop.prefer(view, base, better, extra - 1)
      eq(which, "base", "not if it costs more than the limit")
      eq(pick, base)
    end)
    T("shop.fit", function()
      -- Shrink the range of a piercing shot until the build is affordable.
      local tried = {}
      local function make(range)
        tried[#tried + 1] = range
        return shop.with_program(build, shop.tune(LANCE, "del.line", "range", range))
      end
      local full = shop.cost(view, make(14))
)lua"
           "      local short = shop.cost(view, make(6))\n"
           "      truthy(short < full, \"a shorter range is cheaper\")\n"
           "      tried = {}\n"
           "      local budget = (full + short) / 2\n"
           R"lua(      local fitted, range, cost = shop.fit(view, make, { 14, 12, 10, 8, 6 }, budget)
      truthy(fitted, "some range fits")
      truthy(range < 14 and cost <= budget)
      eq(tried[#tried], range, "it stops at the first value that fits")
      eq(shop.cost(view, make(tried[#tried - 1])) > budget, true, "and the value before did not")
      eq(shop.fit(view, make, { 14, 12 }, 1), nil)
    end)
    T("shop.refund shop.catalogue shop.apply_step", function()
      local cat = shop.catalogue(build)
      eq(#cat.stats, 23, "catalogue lists all 23 body stats")
      local next_b, st = shop.apply_step(build, "add:splitfire")
      truthy(next_b and st and st.cost > 0, "apply_step adds splitfire")
      local cheaper = shop.without_program(build, "needle")
      local ref = shop.refund(view, cheaper)
      truthy(ref and ref > 0, "removing needle computes a positive refund")
      eq(shop.refund(view, next_b), 0, "more expensive build gives 0 refund")
      local down = shop.with_augment(shop.with_augment(build, "attackRange", 2), "attackRange", -1)
      eq(down.augments.attackRange, 1, "negative levels step an Augment down")
    end)
    )lua");
}

CL_TEST("targeting and track: what each side could cast right now") {
  const auto s = kitScene({NEEDLE()->program, LOCK()->program});
  const auto spike = bots::BUILDS()["burst"]
                         ->opening.find([](bots::Step x) { return x.is<bots::StepProgram>() && x.as<bots::StepProgram>()->program->id == "spike"; })
                         ->as<bots::StepProgram>();
  sim::equip(s, 2, {spike->program});
  sim::place(s, sim::operative(s, 2), 41, 20);
  sim::run(s, 3);
  luaTests(s, 0, R"lua(
    local targeting = require("cyberlane.targeting")
    local track = require("cyberlane.track")
    local cl = require("cyberlane")
    local tracker = track.new(cl.init)
    )lua",
           R"lua(
    tracker:update(view)
    local foe = cl.enemies("operative")[1]
    local spike = cl.program("spike", 2)
    T("targeting.burst", function()
      -- Mine: Needle and Lock against Firewall 20. Theirs: Spike against mine.
      local target = { integrity = foe.integrity, maxIntegrity = foe.maxIntegrity, plating = 20, firewall = 20 }
      near(targeting.burst(view, 0, target), (60 + 10) * 100 / 120, 1e-9)
      near(targeting.burst(view, 2, view.self), 115 * 100 / 120, 1e-9)
      near(targeting.burst(view, 2, view.self, tracker), 115 * 100 / 120, 1e-9, "not seen cast: counted as ready")
      eq(targeting.burst(view, 9, view.self), 0, "no such seat")
    end)
    T("tracker:last_cast tracker:may_be_ready", function()
      eq(tracker:last_cast(2, "spike"), nil)
      truthy(tracker:may_be_ready(2, spike))
      tracker:update({ tick = view.tick, entities = {}, self = view.self, players = view.players,
        events = { { type = "cast", tick = view.tick, caster = foe.id, program = "spike", windup = 0, aim = "enemy", x = 0, y = 0 } } })
      eq(tracker:last_cast(2, "spike"), view.tick)
      falsy(tracker:may_be_ready(2, spike), "seen cast a moment ago, eight seconds of recharge")
      eq(targeting.burst(view, 2, view.self, tracker), 0, "so it does not count")
      tracker.tick = view.tick + 8 * cl.init.tickRate
      truthy(tracker:may_be_ready(2, spike), "eight seconds later it may be back")
      tracker.tick = view.tick
    end)
    T("targeting.duel with Programs", function()
      local plain_kill, plain_die = targeting.duel(view, foe)
      local kill, die = targeting.duel(view, foe, 1, 1, tracker)
      truthy(kill < plain_kill, "my burst shortens the kill")
      eq(die, plain_die, "theirs is known to be recharging")
      tracker.casts[2] = nil
      local kill2, die2 = targeting.duel(view, foe, 1, 1, tracker)
      truthy(die2 < plain_die, "theirs counts again once nothing is known")
    end)
    )lua");
}

/** A JSON value as a Lua table constructor. */
std::string luaTable(base::Json value) {
  if (value.isNullish()) return "nil";
  if (value.isString()) return value.stringify();
  if (value.typeOf() != "object") return base::str(value);
  if (value.isArray()) return base::cat("{ ", value.asArray().map(luaTable).join(", "), " }");
  const auto obj = value.asObject();
  return base::cat("{ ", obj.keys().map([&](std::string k) { return base::cat("[", base::stringify(k), "] = ", luaTable(obj[k])); }).join(", "),
                   " }");
}

}  // namespace cl::script
