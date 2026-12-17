// The public API, function by function: what the read functions answer in a staged scene, and what each action
// function hands to the rules core.
#include <string>
#include <tuple>

#include "base/test.h"
#include "bots/builds.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::script {

static base::Ref<sim::ProgramDef> program(std::string build, std::string id);
static base::Ref<sim::Scene> stage();

static base::Ref<sim::ProgramDef> program(std::string build, std::string id) {
  const auto step = *bots::BUILDS()[build]->opening.find([&](bots::Step s) {
    if (const auto p = s.tryAs<bots::StepProgram>()) return p->program->id == id;
    if (const auto p = s.tryAs<bots::StepReplace>()) return p->program->id == id;
    return false;
  });
  if (const auto p = step.tryAs<bots::StepProgram>()) return p->program;
  return step.as<bots::StepReplace>()->program;
}

const std::string HARNESS = R"lua(
local cl = require("cyberlane")
local function T(name, fn)
  local ok, err = pcall(fn)
  print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err))))
end
local function eq(a, b, what)
  if a ~= b then error((what or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a), 2) end
end
)lua";

/** Seat 0 with three Programs in the lane, an ally behind it, an enemy and two Drones in front, a camp in the alley. */
static base::Ref<sim::Scene> stage() {
  const auto s = sim::scene();
  sim::equip(s, 0, {program("poke", "needle"), program("burst", "lock"), bots::UPLINK()}, {{"weapon", 1}});
  sim::equip(s, 2, {program("zone", "mire")});
  sim::place(s, sim::operative(s, 0), 36, 20);
  sim::place(s, sim::operative(s, 1), 32, 18);
  sim::place(s, sim::operative(s, 2), 41, 20);
  sim::place(s, sim::operative(s, 3), 70, 22);
  sim::createDrone(s->ctx, s->world, 1, 0, sim::DroneType::melee, 40, 17);
  sim::createDrone(s->ctx, s->world, 0, 0, sim::DroneType::ranged, 34, 22)->hp = 30;
  sim::run(s, 3);
  return s;
}

CL_TEST("api: reading the view through the module") {
  const auto s = stage();
  // An enemy zone and a shot in flight, so that those lists are not empty.
  const auto me = sim::operative(s, 0);
  // A cast and an attack share the one action of a window, so they go out in two.
  sim::submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "cast"}, {"program", "mire"}, {"x", me->x + 4}, {"y", me->y + 3}});
  sim::run(s, 3);
  sim::submitCommand(
      s->ctx, s->world, 2,
      base::JsonObject{
          {"type", "attack"},
          {"target", sim::buildPlayerView(s->ctx, s->world, 2)->entities.find([&](base::Ref<sim::EntityView> e) { return e->seat == 0; })->id}});
  sim::run(s, 15);
  // On to a window in which one of the enemy's shots is in the air.
  for (double w = 0; w < 20 && !sim::buildPlayerView(s->ctx, s->world, 0)->entities.some([&](base::Ref<sim::EntityView> e) {
         return e->kind == sim::EntityViewKind::projectile && e->team == sim::ViewTeam::B;
       });
       w++)
    sim::run(s, 3);
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, HARNESS + R"lua(
    local started
    function on_start(init) started = init end
    function on_window(view)
      T("cyberlane.API_VERSION cyberlane.init", function()
        eq(cl.API_VERSION, 1)
        eq(cl.init, started, "on_start receives the same table")
        eq(cl.init.seat, 0) eq(cl.init.team, "A") eq(cl.init.slot, 0) eq(cl.init.teamSize, 2)
        eq(cl.init.tickRate, 30) eq(cl.init.windowTicks, 3) eq(cl.init.level, "full") eq(cl.init.apiVersion, 1)
        eq(cl.init.map.id, "tiny") eq(#cl.init.map.lanes, 1) eq(cl.init.balance.operative.integrity, 600)
        eq(cl.init.params.lane, "mid") eq(cl.init.package.name, "test") eq(#cl.init.package.hash, 64)
      end)
      T("cyberlane.view cyberlane.self cyberlane.tick cyberlane.time cyberlane.seconds cyberlane.ticks", function()
        eq(cl.view(), view) eq(cl.self(), view.self)
        eq(cl.tick(), view.tick) eq(cl.time(), view.timeSeconds) eq(cl.time(), view.tick / 30)
        eq(cl.seconds(45), 1.5) eq(cl.ticks(1.5), 45)
      end)
      T("cyberlane.enemies cyberlane.allies cyberlane.neutrals cyberlane.unit", function()
        eq(#cl.enemies(), 2) eq(#cl.enemies("operative"), 1) eq(#cl.enemies("drone"), 1)
        eq(#cl.allies("operative"), 2, "my own Operative is one of them") eq(#cl.allies("drone"), 1)
        eq(#cl.neutrals(), 0, "the camp in the alley is behind a wall")
        local foe = cl.enemies("operative")[1]
        eq(cl.unit(foe.id), foe) eq(cl.unit(view.self.id).seat, 0)
        eq(cl.unit(view.structures[1].id), view.structures[1], "structures have handles too")
        eq(cl.unit(987654), nil)
      end)
      T("cyberlane.projectiles cyberlane.pickups cyberlane.zones", function()
        eq(#cl.projectiles(), #cl.projectiles("enemy") + #cl.projectiles("ally"))
        assert(#cl.projectiles("enemy") >= 1, "the enemy's shot at me is in flight")
        eq(cl.projectiles("enemy")[1].kind, "projectile")
        eq(#cl.pickups(), 0)
        eq(#cl.zones(), 1) eq(#cl.zones("enemy"), 1) eq(#cl.zones("ally"), 0)
        eq(cl.zones()[1].program, "mire") eq(cl.zones()[1].radius, 2.6)
      end)
      T("cyberlane.structures cyberlane.camps cyberlane.players cyberlane.player cyberlane.score", function()
        eq(#cl.structures(), 6) eq(#cl.structures("ally"), 3) eq(#cl.structures("enemy"), 3)
        eq(cl.structures("enemy")[1].team, "B")
        local camps = cl.camps()
        eq(#camps, 1) eq(camps[1].type, "strays") eq(camps[1].x, 40) eq(#camps[1].members, 0)
        eq(#cl.players(), 4) eq(#cl.players("ally"), 2) eq(#cl.players("enemy"), 2)
        eq(cl.player(2).team, "B") eq(cl.player(2).credits, nil, "an enemy's Credits are not yours to know")
        eq(cl.player(1).credits ~= nil, true) eq(cl.player(7), nil)
        local score = cl.score()
        eq(score.A.kills, 0) eq(score.B.structuresLost, 0) eq(score.winner, nil) eq(score.time, view.timeSeconds)
      end)
      T("cyberlane.build cyberlane.program cyberlane.program_state cyberlane.can_shop", function()
        local mine = cl.build()
        eq(#mine.programs, 3) eq(mine.augments.weapon, 1)
        mine.augments.weapon = 5
        eq(view.self.build.augments.weapon, 1, "a copy")
        eq(#cl.build(2).programs, 1, "every build is public") eq(cl.build(9), nil)
        eq(cl.program("needle").id, "needle") eq(cl.program("mire"), nil) eq(cl.program("mire", 2).id, "mire")
        eq(cl.program_state("needle").charges, 1) eq(cl.program_state("needle").maxCharges, 1) eq(cl.program_state("mire"), nil)
        eq(cl.can_shop(), false, "in the lane")
      end)
      T("cyberlane.control cyberlane.copy cyberlane.log", function()
        local c = cl.control()
        eq(c.level, "full") eq(c.paused, false) eq(c.switches.attack, true) eq(c.hand.movement, 0) eq(c.domains.movement, true)
        local t = { a = { b = { 1, 2, 3 } } }
        local u = cl.copy(t)
        u.a.b[1] = 9
        eq(t.a.b[1], 1) eq(#u.a.b, 3) eq(cl.copy(5), 5)
        cl.log("a", 1, true)
      end)
    end)lua",
                            base::make<HostSetup>({.params = base::Json(base::JsonObject{{"lane", "mid"}}), .log = log}));
  const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
  test::deepEqual(log.filter([&](std::string l) { return !base::startsWith(l, "ok ") && l != "a\t1\ttrue"; }), base::Array<std::string>{});
  test::equal(log.length(), 8);
  test::ok(result->log.includes("a\t1\ttrue"), "cyberlane.log writes to the script log");
}

CL_TEST("api: every action function hands the rules core the command it names") {
  const auto s = stage();
  const auto script = [&](std::string body) {
    return HARNESS + R"lua(
    function on_window(view)
      local foe = cl.enemies("operative")[1]
      local drone = cl.allies("drone")[1]
      )lua" +
           body + R"lua(
    end)lua";
  };
  const auto sent = [&](std::string body) {
    const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, script(body));
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
    return result->commands;
  };
  const auto view = sim::buildPlayerView(s->ctx, s->world, 0);
  const auto foe = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->seat == 2; })->id;
  const auto drone =
      view->entities.find([&](base::Ref<sim::EntityView> e) { return e->kind == sim::EntityViewKind::drone && e->team == sim::ViewTeam::A; })->id;
  test::deepEqual(base::toJson(sent("cl.move(30, 21.5)")), base::JsonArray{base::JsonObject{{"type", "move"}, {"x", 30}, {"y", 21.5}}});
  test::deepEqual(base::toJson(sent("cl.stop()")), base::JsonArray{base::JsonObject{{"type", "stop"}}});
  test::deepEqual(base::toJson(sent("cl.attack(foe)")), base::JsonArray{base::JsonObject{{"type", "attack"}, {"target", foe}}});
  test::deepEqual(base::toJson(sent("cl.attack(foe.id)")), base::JsonArray{base::JsonObject{{"type", "attack"}, {"target", foe}}},
                  "a unit or its handle");
  test::deepEqual(base::toJson(sent("cl.deny(drone)")), base::JsonArray{base::JsonObject{{"type", "attack"}, {"target", drone}, {"allowOwn", true}}});
  test::deepEqual(base::toJson(sent("cl.attack_move(44, 20)")), base::JsonArray{base::JsonObject{{"type", "attackMove"}, {"x", 44}, {"y", 20}}});
  test::deepEqual(base::toJson(sent("cl.attack_move(44, 20, foe)")),
                  base::JsonArray{base::JsonObject{{"type", "attackMove"}, {"x", 44}, {"y", 20}, {"target", foe}}});
  test::deepEqual(base::toJson(sent("cl.cast(\"uplink\")")), base::JsonArray{base::JsonObject{{"type", "cast"}, {"program", "uplink"}}});
  test::deepEqual(base::toJson(sent("cl.cast_target(\"lock\", foe)")),
                  base::JsonArray{base::JsonObject{{"type", "cast"}, {"program", "lock"}, {"target", foe}}});
  test::deepEqual(base::toJson(sent("cl.cast_target(cl.program(\"lock\"), foe)")),
                  base::JsonArray{base::JsonObject{{"type", "cast"}, {"program", "lock"}, {"target", foe}}}, "a definition or its id");
  test::deepEqual(base::toJson(sent("cl.cast_point(\"needle\", 41, 20)")),
                  base::JsonArray{base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 41}, {"y", 20}}});
  test::deepEqual(base::toJson(sent("cl.cast_direction(\"needle\", 0, -2)")),
                  base::JsonArray{base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 36}, {"y", 10}}}, "ten metres in the direction");
  test::deepEqual(base::toJson(sent("cl.cancel()")), base::JsonArray{base::JsonObject{{"type", "cancel"}}});
  const auto quote = sent("local b = cl.build() b.augments.weapon = 2 cl.quote(b)");
  test::equal(CL_GET(quote[0], type), sim::CommandTag::quote);
  test::equal(quote[0].as<sim::CommandQuote>()->build["augments"]["weapon"], 2);
  test::equal(quote[0].as<sim::CommandQuote>()->build["programs"].asArray().length(), 3);
  const auto commit = sent("cl.commit({ augments = {}, programs = {} }, { revision = 3, cost = 120 })");
  test::deepEqual(base::toJson(commit),
                  base::JsonArray{base::JsonObject{{"type", "commit"},
                                                   {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}}},
                                                   {"quote", base::JsonObject{{"revision", 3}, {"cost", 120}}}}});
  test::deepEqual(base::toJson(sent("cl.send({ type = \"move\", x = 1, y = 2 })")),
                  base::JsonArray{base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 2}}});
  test::deepEqual(base::toJson(sent("return { { type = \"stop\" } }")), base::JsonArray{base::JsonObject{{"type", "stop"}}},
                  "on_window may return commands");
  // Wrong arguments are the script's error, with the function's name in it.
  for (const auto& [body, message] :
       base::Array<std::tuple<std::string, std::string>>{{"cl.move(\"a\", 1)", R"(cyberlane\.move: x must be a number)"},
                                                         {"cl.attack(nil)", R"(cyberlane\.attack: the target must be a unit)"},
                                                         {"cl.cast(5)", R"(cyberlane\.cast: the Program must be an id or a definition)"},
                                                         {"cl.cast_direction('needle', 0, 0)", "direction must not be zero"},
                                                         {"cl.commit(5)", R"(cyberlane\.commit: the build must be a table)"},
                                                         {"cl.say(5)", R"(cyberlane\.say: the message must be a text)"},
                                                         {"cl.send(5)", R"(cyberlane\.send: a command is a table with a type)"}}) {
    const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, script(body));
    host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    test::match(host->haltReason() ? host->haltReason()->detail : "", message, body);
  }
}

CL_TEST("api: the rules core's answers come back as events") {
  const auto s = sim::scene();
  s->world->players[0]->credits = 2000;
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, HARNESS + R"lua(
    local n = 0
    function on_window(view)
      n = n + 1
      if n == 1 then
        local b = cl.build()
        b.augments.weapon = 1
        cl.quote(b)
      elseif n == 4 then
        local b = cl.build()
        b.augments.weapon = 1
        cl.commit(b, { revision = view.self.revision, cost = cl.price(b) })
      elseif n == 7 then
        cl.cast("nothing")
        cl.move(40, 35)
      end
    end
    function on_event(ev)
      if ev.type == "quote" then print("quote", ev.ok, ev.cost == cl.price({ augments = { weapon = 1 }, programs = {} }), ev.revision, #ev.errors) end
      if ev.type == "purchase" then print("purchase", ev.cost, ev.revision) end
      if ev.type == "rejected" then print("rejected", ev.command, ev.reason) end
    end)lua",
                            base::make<HostSetup>({.log = log}));
  for (double w = 0; w < 10; w++) {
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    for (const auto& cmd : result->commands) sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    sim::run(s, 3);
  }
  test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
  test::equal(log[0], "quote\ttrue\ttrue\t0\t0");
  test::match(log[1], R"(^purchase\t\d+\.0\t1$)");
  test::deepEqual(log.slice(2).sort(), base::Array<std::string>{"rejected\tcast\tunknownProgram", "rejected\tmove\tunreachable"});
  test::equal(s->world->players[0]->build->augments["weapon"], 1);
}

CL_TEST("api: catalogue, step and describe_amount expose the core shop catalogue to Lua") {
  const auto s = sim::scene();
  const auto offer = sim::findStep(s->ctx->pricing, base::make<sim::BuildRequest>({.augments = {}}), "add:splitfire", sim::DEFAULT_CATALOGUE());
  test::ok(offer);
  s->world->players[0]->credits = offer->cost;
  const base::Array<std::string> log{};
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, HARNESS + R"lua(
    local n = 0
    function on_window(view)
      n = n + 1
      if n == 1 then
        T("cyberlane.catalogue cyberlane.step cyberlane.describe_amount", function()
          local cat = cl.catalogue()
          eq(#cat.stats, 23, "all 23 stats")
          assert(#cat.additions >= 15, "starters and attack passives")
          local bd = cl.describe_amount({ flat = 20, weaponPower = 0.5 })
          eq(bd.total, 45)
          eq(bd.text, "20 + 50% Weapon power = 45")
          local add = cl.step(cl.build(), "add:splitfire")
          assert(add and add.cost > 0 and add.build, "add:splitfire returns validated build")
          cl.commit(add.build, { revision = view.self.revision, cost = add.cost })
        end)
      elseif n == 4 then
        T("sell step refund", function()
          local rem = cl.step(cl.build(), "remove:splitfire")
          assert(rem and rem.cost == 0 and rem.refund > 0, "remove:splitfire refunds")
          cl.commit(rem.build, { revision = view.self.revision, cost = 0, refund = rem.refund })
        end)
      end
    end)lua",
                            base::make<HostSetup>({.log = log}));
  for (double w = 0; w < 8; w++) {
    const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
    for (const auto& cmd : result->commands) sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    sim::run(s, 3);
  }
  test::equal(host->haltReason(), base::none, host->haltReason() ? host->haltReason()->detail : "");
  test::deepEqual(log.filter([&](std::string l) { return !base::startsWith(l, "ok "); }), base::Array<std::string>{});
  test::equal(s->world->players[0]->build->programs.length(), 0, "sold splitfire back cleanly");
  test::equal(s->world->players[0]->price, 0, "build price returned to 0");
  test::ok(s->world->players[0]->credits >= offer->cost, "full refund restored starting credits plus passive income");
}

}  // namespace cl::script
