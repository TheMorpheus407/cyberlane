// The information boundary, seen from inside a script: two worlds that differ only in what the script's team
// cannot see must give the script identical observations, window after window. The observer below writes down
// everything it can get: the whole view, every event handed to on_event, and what the API's read functions
// answer. Its notes from the two worlds are compared as text.
#include "base/test.h"
#include "script/host.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {

namespace {
struct Watched;
}
static base::Ref<Watched> watch(base::Ref<sim::Scene> s, double seat);
static std::string observe(base::Ref<Watched> w, double seat);
static void tick(base::Ref<sim::Scene> s, double n);
static base::Ref<sim::Scene> fogScene();
static base::Ref<sim::ProgramDef> ZONE_SHOT();

const std::string OBSERVER = R"lua(
local cl = require("cyberlane")
local notes = {}
local function note(text) notes[#notes + 1] = text end

local function dump(v, seen)
  local t = type(v)
  if t == "table" then
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    local parts = {}
    for i = 1, #keys do parts[i] = tostring(keys[i]) .. "=" .. dump(v[keys[i]]) end
    return "{" .. table.concat(parts, ",") .. "}"
  elseif t == "number" then
    return string.format("%.6f", v)
  end
  return tostring(v)
end

function on_event(ev) note("event " .. dump(ev)) end

function on_window(view)
  note("view " .. dump(view))
  note("enemies " .. #cl.enemies() .. " allies " .. #cl.allies() .. " neutrals " .. #cl.neutrals() .. " shots " .. #cl.projectiles() .. " zones " .. #cl.zones())
  note("camps " .. dump(cl.camps()))
  note("score " .. dump(cl.score()))
  note("control " .. dump(cl.control()))
  for seat = 0, #view.players - 1 do note("build " .. seat .. " " .. dump(cl.build(seat))) end
  local text = table.concat(notes, "\n")
  notes = {}
  for i = 1, #text, 400 do print(string.sub(text, i, i + 399)) end
end
)lua";

namespace {
struct Watched {
  base::Ref<sim::Scene> scene;
  base::Ref<ScriptHost> host;
  base::Array<std::string> log;
};
CL_FIELDS(Watched, scene, host, log);
}  // namespace

static base::Ref<Watched> watch(base::Ref<sim::Scene> s, double seat) {
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), seat, OBSERVER,
                            base::make<HostSetup>({.limits = base::make<HostLimitsPatch>({.instructionsPerWindow = 50000000}), .log = log}));
  test::equal(host->haltReason(), base::none);
  return base::make<Watched>({.scene = s, .host = host, .log = log});
}

/** What the script wrote down in this window. */
static std::string observe(base::Ref<Watched> w, double seat) {
  w->log.setLength(0);
  const auto result = w->host->onWindow(sim::buildPlayerView(w->scene->ctx, w->scene->world, seat));
  const auto reason = w->host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  test::equal(result->log.length() < 200, true, "the notes fit into the log of a window");
  return w->log.join("");
}

static void tick(base::Ref<sim::Scene> s, double n) {
  for (double i = 0; i < n; i++) sim::step(s->ctx, s->world);
}

/** Team A watches the lane from x = 30; everything beyond about x = 44 is fog. Seat 3 is parked far away. */
static base::Ref<sim::Scene> fogScene() {
  const auto s = sim::scene();
  sim::place(s, sim::operative(s, 0), 30, 22);
  sim::place(s, sim::operative(s, 1), 26, 18);
  sim::place(s, sim::operative(s, 3), 72, 22);
  sim::place(s, sim::operative(s, 2), 60, 22);
  return s;
}

static base::Ref<sim::ProgramDef> ZONE_SHOT() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "mire",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges",
            base::JsonObject{
                {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 2}}}}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.circle"},
                      {"range", 11},
                      {"radius", 2.6},
                      {"delay", 0.4},
                      {"atPoint", base::JsonArray{base::JsonObject{
                                      {"block", "wld.zone"},
                                      {"radius", 2.6},
                                      {"seconds", 3},
                                      {"interval", 0.5},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 8}}}}}}}}}}}});
  return value;
}

CL_TEST("a script observes nothing of what happens in the fog") {
  const auto x = fogScene();
  const auto y = fogScene();
  // Both enemies own the same build (builds are public); what they do with it differs.
  for (const auto& s : base::Array<base::Ref<sim::Scene>>{x, y}) sim::equip(s, 2, {ZONE_SHOT()});
  // World y: the hidden enemy stands elsewhere, is hurt, is rich, and there is one more Drone in the fog.
  sim::place(y, sim::operative(y, 2), 66, 17);
  sim::operative(y, 2)->hp = 123;
  y->world->players[2]->credits = 4321;
  const auto a = watch(x, 0);
  const auto b = watch(y, 0);
  const auto a1 = watch(x, 1);
  const auto b1 = watch(y, 1);
  double compared = 0;
  for (double w = 0; w < 60; w++) {
    if (w == 5) sim::createDrone(y->ctx, y->world, 1, 0, sim::DroneType::ranged, 62, 20);
    // In world y only, the hidden Operative walks, casts zones into the fog and shoots its own Drone.
    if (base::mod(w, 10) == 0) sim::send(y, 2, base::make<sim::CommandMove>({.x = 58 + base::mod(w, 20), .y = 16 + base::mod(w, 3) * 4}));
    if (base::mod(w, 15) == 7) sim::send(y, 2, base::make<sim::CommandCast>({.program = "mire", .x = 64, .y = 20}));
    if (w == 30) sim::hit(y, sim::operative(y, 3), 200, sim::operative(y, 2));
    tick(x, 3);
    tick(y, 3);
    test::equal(observe(a, 0), observe(b, 0), base::cat("window ", w, ", seat 0"));
    test::equal(observe(a1, 1), observe(b1, 1), base::cat("window ", w, ", seat 1"));
    compared++;
  }
  test::equal(compared, 60);
  test::ok(base::length(a->log.join("")) > 2000, "the observer does write down the view");
  // The other team does see the difference, through the same observer.
  const auto c = watch(x, 2);
  const auto d = watch(y, 2);
  test::notEqual(observe(c, 2), observe(d, 2));
}

CL_TEST("a script sees an enemy exactly while its team sees it, with true values") {
  const auto s = fogScene();
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, R"lua(local cl = require("cyberlane")
     function on_window(view)
       local foes = cl.enemies("operative")
       if #foes == 0 then print("none") else print(#foes, foes[1].x, foes[1].y, foes[1].integrity, foes[1].seat, foes[1].targetId) end
     end)lua",
                            base::make<HostSetup>({.log = log}));
  const auto look = [&]() -> std::string {
    log.setLength(0);
    host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    return log[0];
  };
  test::equal(look(), "none");
  sim::place(s, sim::operative(s, 2), 42, 22);
  test::equal(look(), "1\t42.0\t22.0\t600.0\t2\tnil");
  sim::place(s, sim::operative(s, 2), 60, 22);
  test::equal(look(), "none", "gone again when it leaves");
}

CL_TEST("a departed unit and its nested tables are unreachable from the next view") {
  const auto s = fogScene();
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, R"lua(
    local cl = require("cyberlane")
    local departed, nested
    local function check(value, seen)
      if type(value) ~= "table" or seen[value] then return end
      seen[value] = true
      assert(value ~= departed and value ~= nested, "old entity reachable")
      assert(rawget(value, "private_marker") == nil, "old data reachable")
      for key, child in pairs(value) do check(key, seen); check(child, seen) end
      check(getmetatable(value), seen)
    end
    function on_window(view)
      local foes = cl.enemies("operative") -- populate the host's current index as well
      if not departed then
        assert(#foes == 1)
        departed = foes[1]
        nested = {private_marker = "retained by the script"}
        departed.private_marker = nested
        print("visible")
      else
        assert(#foes == 0 and cl.unit(departed.id) == nil)
        check(view, {})
        assert(departed.private_marker == nested, "retained snapshots remain valid")
        print("unreachable")
      end
    end)lua",
                            base::make<HostSetup>({.log = log}));
  sim::place(s, sim::operative(s, 2), 42, 22);
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  sim::place(s, sim::operative(s, 2), 60, 22);
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  const auto reason = host->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  test::deepEqual(log, base::Array<std::string>{"visible", "unreachable"});
}

CL_TEST("damage from the fog arrives without the attacker") {
  const auto s = fogScene();
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0,
                            R"lua(function on_event(ev) if ev.type == "damage" then print(ev.target, ev.attacker, ev.amount, ev.sourceKind) end end
     function on_window(view) end)lua",
                            base::make<HostSetup>({.log = log}));
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  tick(s, 1);
  sim::hit(s, sim::operative(s, 0), 50, sim::operative(s, 2));
  tick(s, 2);
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  const auto self = sim::buildPlayerView(s->ctx, s->world, 0)->self->id;
  test::deepEqual(log, base::Array<std::string>{base::cat(self, "\tnil\t50.0\tbasicAttack")});
}

CL_TEST("status events of the host are made from the view alone") {
  // An enemy carries a slow. In one world it walks into the fog and the slow ends there; in the other it walks
  // into the fog and keeps it. A script learns of neither, and it is told "removed" only while it can see.
  const auto SLOW = base::make<sim::ProgramDef>(
      {.id = "chill",
       .root = base::JsonObject{{"block", "act.active"},
                                {"charges", base::JsonObject{{"block", "act.charges"},
                                                             {"max", 1},
                                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 1}}}}}},
                                {"do", base::JsonArray{base::JsonObject{
                                           {"block", "del.target_enemy"},
                                           {"range", 20},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 10}}}}}}}}});
  const auto make = [&] {
    const auto s = fogScene();
    sim::place(s, sim::operative(s, 2), 40, 22);
    sim::equip(s, 0, {SLOW});
    return s;
  };
  const auto x = make();
  const auto y = make();
  const std::string script =
      R"lua(function on_event(ev) if ev.type == "status" then print(ev.change, ev.kind, ev.hostile, ev.value) end end function on_window() end)lua";
  const base::Array<base::Array<std::string>> logs{base::Array<std::string>{}, base::Array<std::string>{}};
  const base::Array<base::Ref<ScriptHost>> hosts{
      hostFor(base::make<SceneLike>({.ctx = x->ctx, .world = x->world}), 1, script, base::make<HostSetup>({.log = logs[0]})),
      hostFor(base::make<SceneLike>({.ctx = y->ctx, .world = y->world}), 1, script, base::make<HostSetup>({.log = logs[1]}))};
  const auto both = [&] {
    hosts[0]->onWindow(sim::buildPlayerView(x->ctx, x->world, 1));
    hosts[1]->onWindow(sim::buildPlayerView(y->ctx, y->world, 1));
  };
  both();
  for (const auto& s : base::Array<base::Ref<sim::Scene>>{x, y}) {
    const auto foe = sim::buildPlayerView(s->ctx, s->world, 0)->entities.find([](base::Ref<sim::EntityView> e) { return e->seat == 2; });
    sim::send(s, 0, base::make<sim::CommandCast>({.program = "chill", .target = foe ? base::Opt<double>((*foe)->id) : base::none}));
  }
  for (double w = 0; w < 4; w++) {
    tick(x, 3);
    tick(y, 3);
    both();
  }
  test::deepEqual(logs[0], base::Array<std::string>{"applied\tslow\ttrue\t0.5"});
  // Out of sight. In world y the slow is taken away while nobody of team A looks.
  for (const auto& s : base::Array<base::Ref<sim::Scene>>{x, y}) sim::place(s, sim::operative(s, 2), 62, 22);
  y->world->statuses.setLength(0);
  sim::operative(y, 2)->statusCount = 0;
  for (double w = 0; w < 4; w++) {
    tick(x, 3);
    tick(y, 3);
    both();
  }
  test::deepEqual(logs[0], base::Array<std::string>{"applied\tslow\ttrue\t0.5"}, "nothing is reported about a unit that left the view");
  test::deepEqual(logs[1], logs[0]);
  // Back in sight: the script now sees what is the case in each world.
  for (const auto& s : base::Array<base::Ref<sim::Scene>>{x, y}) sim::place(s, sim::operative(s, 2), 40, 22);
  both();
  test::deepEqual(logs[0], base::Array<std::string>{"applied\tslow\ttrue\t0.5", "applied\tslow\ttrue\t0.5"});
  test::deepEqual(logs[1], base::Array<std::string>{"applied\tslow\ttrue\t0.5"});
}

CL_TEST("the price preview answers from public content only") {
  // Two worlds in which the script's own situation differs (Credits, reservations, place): the preview is the
  // same, because it is the published price function and knows nothing about a match.
  const auto x = fogScene();
  const auto y = fogScene();
  y->world->players[0]->credits = 99999;
  y->world->players[2]->credits = 1;
  sim::place(y, sim::operative(y, 2), 64, 18);
  const std::string script = R"lua(
    local cl = require("cyberlane")
    function on_window(view)
      local b = cl.build()
      b.augments.weapon = 2
      b.programs[#b.programs + 1] = { id = "needle", root = { block = "act.active", castTime = 0.1,
        charges = { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = 5 } } },
        ["do"] = { { block = "del.line", range = 13, width = 1.2, speed = 26, onHit = { { block = "dmg.direct", amount = 70 } } } } } }
      local price = cl.price(b)
      local detail = cl.explain(b)
      print(price, detail.total, #detail.programs, cl.validate(b.programs[1]))
      local bad, why, errors = cl.price({ augments = { weapon = 2 }, programs = { { id = "x", root = { block = "del.laser" } } } })
      print(bad, why, #errors)
      local valid, errors = cl.validate({ id = "x", root = { block = "act.active" } })
      print(valid, type(errors) .. ": " .. table.concat(errors, "\n"))
    end)lua";
  const base::Array<base::Array<std::string>> logs{base::Array<std::string>{}, base::Array<std::string>{}};
  const auto hx = hostFor(base::make<SceneLike>({.ctx = x->ctx, .world = x->world}), 0, script, base::make<HostSetup>({.log = logs[0]}));
  const auto hy = hostFor(base::make<SceneLike>({.ctx = y->ctx, .world = y->world}), 0, script, base::make<HostSetup>({.log = logs[1]}));
  hx->onWindow(sim::buildPlayerView(x->ctx, x->world, 0));
  hy->onWindow(sim::buildPlayerView(y->ctx, y->world, 0));
  const auto reason = hx->haltReason();
  test::equal(reason, base::none, reason ? (*reason)->detail : "");
  test::deepEqual(logs[0], logs[1]);
  const auto fields = base::split(logs[0][0], "\t");
  const auto price = fields[0];
  const auto total = fields[1];
  const auto programs = fields[2];
  const auto valid = fields[3];
  test::ok(base::toNumber(price) > 500, logs[0][0]);
  test::equal(price, total);
  test::equal(programs, "1");
  test::equal(valid, "true");
  test::match(logs[0][1], R"(^nil\tinvalidProgram\t1$)");
  test::match(logs[0][2], "^false\ttable:");
}

CL_TEST("protocol v5 attackCharge, attack.extraTargets, and attackArc arrive cleanly in Lua with strict fog filtering") {
  // Two worlds: seat 2 is visible to seat 0; seat 3 is stealthed right beside seat 2 in world y and far away in world x.
  // In world y, seat 2 also holds partial private attackCharge fill (0.65); Lua on seat 0 must observe identical views & events!
  const auto mk = [&](bool stealthedNear) {
    const auto s = fogScene();
    sim::place(s, sim::operative(s, 0), 43, 22);
    sim::place(s, sim::operative(s, 2), 46, 22);
    sim::place(s, sim::operative(s, 3), 72, 22);  // starts in fog so casting stealth emits no visible cast event
    const auto split = base::make<sim::ProgramDef>(
        {.id = "sp",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                          {"affects", base::JsonArray{"operative", "drone"}},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "del.split"},
                                                          {"count", 2},
                                                          {"spread", 8},
                                                          {"share", 0.6},
                                                          {"speed", 0},
                                                          {"effects", base::JsonArray{base::JsonObject{
                                                                          {"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}}}}}}});

    const auto chain = base::make<sim::ProgramDef>(
        {.id = "ch",
         .root = base::JsonObject{
             {"block", "act.active"},
             {"charges",
              base::JsonObject{
                  {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 2}}}}}},
             {"do", base::JsonArray{base::JsonObject{
                        {"block", "del.target_enemy"},
                        {"range", 12},
                        {"effects",
                         base::JsonArray{base::JsonObject{
                             {"block", "del.chain"},
                             {"jumps", 2},
                             {"jumpRange", 8},
                             {"falloff", 1},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}}}}}}}});

    const auto arc = base::make<sim::ProgramDef>(
        {.id = "arc",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"charges",
              base::JsonObject{
                  {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 10}}}}}},
             {"trigger",
              base::JsonObject{{"block", "trg.on_attack_hit"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}, {"type", "override"}}}}}}}});

    const auto cloak = base::make<sim::ProgramDef>(
        {.id = "cloak",
         .root =
             base::JsonObject{{"block", "act.active"},
                              {"charges", base::JsonObject{{"block", "act.charges"},
                                                           {"max", 1},
                                                           {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 5}}}}}},
                              {"do", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}}}}});
    sim::equip(s, 0, {split, chain});
    sim::equip(s, 2, {arc}, {}, false);
    sim::equip(s, 3, {cloak});
    // The Drone stands: a marching one is pushed by the hidden body beside it and pushes the visible Operative in
    // turn, which is body contact and not what this test is about.
    sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 47.5, 22)->speed = 0;
    s->world->players[2]->programs[0]->charges = 0;
    s->world->players[2]->programs[0]->fill = stealthedNear ? 0.65 : 0.0;
    if (stealthedNear) sim::send(s, 3, base::make<sim::CommandCast>({.program = "cloak"}));
    tick(s, 3);
    if (stealthedNear) sim::place(s, sim::operative(s, 3), 47, 22);
    tick(s, 3);
    return s;
  };
  const auto x = mk(false);
  const auto y = mk(true);
  const auto wx = watch(x, 0);
  const auto wy = watch(y, 0);
  const auto v0x = sim::buildPlayerView(x->ctx, x->world, 0);
  const auto v0y = sim::buildPlayerView(y->ctx, y->world, 0);
  const auto foeX = *v0x->entities.find([](base::Ref<sim::EntityView> e) { return e->seat == 2; });
  const auto foeY = *v0y->entities.find([](base::Ref<sim::EntityView> e) { return e->seat == 2; });
  test::equal(foeX->attackCharge, 0);
  test::equal(foeY->attackCharge, 0);

  // Fire basic attack (split -> attack.extraTargets) and chain (-> attackArc) in both worlds; Lua observes identical dumps!
  sim::send(x, 0, base::make<sim::CommandAttack>({.target = foeX->id}));
  sim::send(y, 0, base::make<sim::CommandAttack>({.target = foeY->id}));
  std::string atkLogX = "";
  for (double w = 0; w < 3; w++) {
    tick(x, 3);
    tick(y, 3);
    const auto ox = observe(wx, 0);
    const auto oy = observe(wy, 0);
    test::equal(ox, oy, base::cat("Lua received identical view + attack.extraTargets on window ", w));
    atkLogX += ox;
  }
  test::match(atkLogX, "extraTargets=", "Lua received attack.extraTargets for visible secondary Drone");

  sim::send(x, 0, base::make<sim::CommandCast>({.program = "ch", .target = foeX->id}));
  sim::send(y, 0, base::make<sim::CommandCast>({.program = "ch", .target = foeY->id}));
  std::string arcLogX = "";
  for (double w = 0; w < 3; w++) {
    tick(x, 3);
    tick(y, 3);
    const auto ox = observe(wx, 0);
    const auto oy = observe(wy, 0);
    test::equal(ox, oy, base::cat("Lua received identical attackArc on window ", w));
    arcLogX += ox;
  }
  test::match(arcLogX, "type=attackArc", "Lua received protocol v5 attackArc event");
}

}  // namespace cl::script
