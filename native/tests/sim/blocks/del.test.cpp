// Delivery blocks and hit rules: del.self, del.target_enemy, del.target_ally, del.line, del.line_area, del.cone,
// del.circle, del.nova, del.attack, del.delay, del.global, hit.first, hit.pierce, hit.return.
#include <tuple>

#include "base/test.h"
#include "sim/context.h"
#include "sim/pricing/reference.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/systems/drones.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static double k(std::string name);
static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y);
static base::Json line(base::JsonObject extra = {}, base::JsonArray onHit = {HIT_50()});

static double k(std::string name) {
  return DEFAULT_PRICING()->coefficients[name]->value;
}

static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y) {
  const auto d = createDrone(s->ctx, s->world, team, 0, DroneType::melee, x, y);
  // Pinned: these Drones are targets, not actors.
  d->baseSpeed = 0;
  d->speed = 0;
  d->atkDamage = 0;
  d->baseAtkDamage = 0;
  place(s, d, x, y);
  return d;
}

static base::Json line(base::JsonObject extra, base::JsonArray onHit) {
  const base::JsonObject result{{"block", "del.line"}, {"range", 12}, {"width", 1}, {"speed", 30}, {"onHit", onHit}};
  result.assign(extra);
  return result;
}

// ---- del.self ---------------------------------------------------------------------------------------------------

CL_TEST("del.self resolver: a hostile effect lands on the owner by choice, and only there") {
  const auto s = duel();
  const auto a = operative(s, A);
  equip(s, A,
        {active("brace", {base::JsonObject{{"block", "del.self"},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}}}}}})});
  test::equal(cast(s, A, "brace", base::make<CastOptions>({}), 1)->reason, base::none);
  test::equal(a->speed, (5.0 / 30) * 0.5, "self-slowed");
  test::equal(operative(s, B)->speed, 5.0 / 30);
}

CL_TEST("del.self price: a self-inflicted drawback lowers the price, within its cap") {
  const auto plain = targeted("zap", {HIT_50()});
  const auto braced = active(
      "zap",
      {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}},
       base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}}}}}});
  const auto rooted =
      active("zap", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}},
                     base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 5}}}}}});
  test::ok(total({base::toJson(braced)}) < total({base::toJson(plain)}));
  test::ok(total({base::toJson(rooted)}) >= total({base::toJson(plain)}) * 0.6 - 1, "no drawback pays for more than 40 % of a Program");
}

// ---- del.target_enemy -------------------------------------------------------------------------------------------

CL_TEST("del.target_enemy resolver: lands at once on the named enemy; range, side and sight are checked at the command") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {targeted("zap", {HIT_50()}, 10)});
  const auto c = cast(s, A, "zap", base::make<CastOptions>({.target = b}));
  test::equal(c->reason, base::none);
  test::equal(totalDamage(c->log, b), 50, "in the tick the command is applied");
  recharge(s, A);
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = operative(s, 1)}))->reason, "wrongSide", "no friendly fire by targeting");
  test::equal(cast(s, A, "zap")->reason, "needsTarget");
  place(s, b, 36 + 11, 17);
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, "outOfRange", "10 m from centre to edge: 11 m is out, 10.4 m is in");
  place(s, b, 36 + 10.4, 17);
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, base::none);
  recharge(s, A);
  // In the cover patch the enemy is not visible: the handle is refused as if it did not exist.
  place(s, b, 40, 24);
  place(s, a, 36, 20);
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, "notVisible");
}

CL_TEST("del.target_enemy resolver: with a wind-up the target cannot walk out of range; with a speed a homing shot carries the effect") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("slow", {HIT_50()}, 10, {{"castTime", 0.5}}),
         active("bolt", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"speed", 10}, {"effects", base::JsonArray{HIT_50()}}}})});
  cast(s, A, "slow", base::make<CastOptions>({.target = b}));
  place(s, b, 60, 17);
  test::equal(totalDamage(runLog(s, 20), b), 50, "once cast it cannot be missed by walking");
  place(s, b, 44, 17);
  const auto c = cast(s, A, "bolt", base::make<CastOptions>({.target = b}), 10);
  test::equal(totalDamage(c->log, b), 0, "8 m at 10 m/s takes most of a second");
  test::equal(totalDamage(runLog(s, 20), b), 50);
}

CL_TEST("del.target_enemy price: longer range costs more; targeted is the limiting case of a skillshot") {
  test::ok(total({base::toJson(targeted("zap", {HIT_50()}, 16))}) > total({base::toJson(targeted("zap", {HIT_50()}, 8))}));
  const auto shotDef = [&](double speed) {
    return base::toJson(active("zap", {base::JsonObject{{"block", "del.line"},
                                                        {"range", 8},
                                                        {"width", 1},
                                                        {"speed", speed},
                                                        {"affects", base::JsonArray{"operative"}},
                                                        {"onHit", base::JsonArray{HIT_50()}}}}));
  };
  const auto aimedDef = active(
      "zap", {base::JsonObject{
                 {"block", "del.target_enemy"}, {"range", 8}, {"affects", base::JsonArray{"operative"}}, {"effects", base::JsonArray{HIT_50()}}}});
  const auto shot = [&](double speed) {
    return total({shotDef(speed)});
  };
  test::ok(shot(10) < shot(20) && shot(20) <= shot(80), "a faster shot is harder to dodge and costs more");
  // A shot that cannot be dodged anywhere in its range is as reliable as a targeted cast; targeted still costs
  // its premium on top (no aim, no line of fire). Compared before the burst term, which a larger hit would add on
  // top of either.
  // A fast shot approaches targeted reliability; targeted still pays its premium (and line width/speed add small
  // monotonic ease factors beyond the dodge threshold).
  const double plainShot = withoutBurst({shotDef(80)}) - 25;
  const double plainAimed = withoutBurst({base::toJson(aimedDef)}) - 25;
  test::ok(plainAimed > plainShot * 0.8 && shot(80) > shot(20), base::cat(plainShot, " against ", plainAimed));
}

// ---- del.target_ally --------------------------------------------------------------------------------------------

CL_TEST("del.target_ally resolver: lands on the named ally, on the owner without a target, never on an enemy") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto mate = operative(s, 1);
  place(s, mate, 34, 15);
  equip(s, A,
        {active("mend", {base::JsonObject{{"block", "del.target_ally"},
                                          {"range", 8},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}}}})});
  a->hp = 300;
  mate->hp = 300;
  test::equal(cast(s, A, "mend", base::make<CastOptions>({.target = mate}))->reason, base::none);
  test::ok(mate->hp > 399 && a->hp < 310);
  recharge(s, A);
  test::equal(cast(s, A, "mend")->reason, base::none, "no target: the owner");
  test::ok(a->hp > 399);
  recharge(s, A);
  test::equal(cast(s, A, "mend", base::make<CastOptions>({.target = operative(s, B)}))->reason, "wrongSide");
}

CL_TEST("del.target_ally price: a heal that can be given to allies costs more than the same heal on oneself") {
  const auto self = active("mend", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}}});
  const auto ally = active("mend", {base::JsonObject{{"block", "del.target_ally"},
                                                     {"range", 8},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}}}});
  test::ok(total({base::toJson(ally)}) > total({base::toJson(self)}));
}

// ---- del.line ---------------------------------------------------------------------------------------------------

CL_TEST("del.line resolver: the shot travels at its speed, hits what its width touches and stops at the first unit") {
  const auto s = duel(9);
  const auto b = operative(s, B);
  const auto front = drone(s, 1, 41, 17.6);
  const auto off = drone(s, 1, 40, 19);
  equip(s, A, {active("shot", {line()})});
  const auto c = cast(s, A, "shot", base::make<CastOptions>({.x = 60, .y = 17}), 0);
  test::equal(c->reason, base::none);
  const auto shot = s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->obj != base::none; });
  test::ok(shot.has(), "a shot is in flight");
  test::equal((*shot)->x, 36, "launched in the Program phase of the cast tick; it flies from the next tick on");
  runLog(s, 2);
  test::equal((*shot)->x, 38, "30 m/s is one metre per tick");
  const auto log = runLog(s, 20);
  // Width 1: half a metre plus the Drone's 0.4 m radius reaches 0.6 m off the path, not 2 m.
  test::equal(totalDamage(log, front), 50, "the Drone in front is hit");
  test::equal(totalDamage(log, off), 0, "the one beside the path is not");
  test::equal(totalDamage(log, b), 0, "the shot stopped at the first unit");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; }).length(), 0);
}

CL_TEST("del.line resolver: walls stop a shot, the range ends it, and onEnd runs where it ended") {
  const auto s = duel(9);
  const auto b = operative(s, B);
  const base::Json boom =
      base::JsonObject{{"block", "del.nova"},
                       {"radius", 2},
                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 7}, {"type", "override"}}}}};
  equip(s, A, {active("shot", {line({{"range", 6}, {"onEnd", base::JsonArray{boom}}}, {})}), active("up", {line({{"range", 30}})})});
  // Range 6: it ends 3 m short of the target at 9 m; the blast of 2 m does not reach.
  test::equal(totalDamage(cast(s, A, "shot", base::make<CastOptions>({.x = 60, .y = 17}), 20)->log, b), 0);
  place(s, b, 36 + 7, 17);
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "shot", base::make<CastOptions>({.x = 60, .y = 17}), 20)->log, b), 7, "now the end point is 1 m away");
  // At x = 40 a wall separates the lane (down to y = 14) from the alley (y = 6).
  place(s, operative(s, A), 40, 17);
  place(s, b, 40, 6);
  test::equal(totalDamage(cast(s, A, "up", base::make<CastOptions>({.x = 40, .y = 0}), 40)->log, b), 0, "a wall stops the shot");
  // Through the opening at x = 34 the same shot arrives.
  place(s, operative(s, A), 34, 17);
  place(s, b, 34, 6);
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "up", base::make<CastOptions>({.x = 34, .y = 0}), 40)->log, b), 50);
}

CL_TEST("del.line price: the safe distance of the reference model decides the price") {
  // Reference: target radius 0.5 m, speed 5 m/s, reaction 0.2 s (two command windows of 0.1 s).
  test::ok(base::abs(safeDistance(20, 1.2, 0.25, 0.5, 5, 0.2) - 3.4) < 1e-9);
  test::equal(safeDistance(10, 1, 1, 0.5, 5, 0.2), 0, "a long wind-up leaves nothing that cannot be dodged");
  const auto shot = [&](base::JsonObject o) {
    const auto node = base::JsonObject{{"block", "del.line"},
                                       {"range", 12},
                                       {"width", 1},
                                       {"speed", 20},
                                       {"affects", base::JsonArray{"operative"}},
                                       {"onHit", base::JsonArray{HIT_50()}}};
    node.assign(o);
    return total({base::toJson(active("s", {node}))});
  };
  test::ok(shot({{"width", 2}}) > shot({}), "wider costs more");
  test::ok(shot({{"speed", 40}}) > shot({}), "faster costs more");
  test::ok(total({base::toJson(active("s",
                                      {base::JsonObject{{"block", "del.line"},
                                                        {"range", 12},
                                                        {"width", 1},
                                                        {"speed", 20},
                                                        {"affects", base::JsonArray{"operative"}},
                                                        {"onHit", base::JsonArray{HIT_50()}}}},
                                      {{"castTime", 0.3}}))}) < shot({}),
           "a wind-up costs less");
  // Fully dodgeable shots are worth the pressure share only (coefficient `pressure`) of an undodgeable one. (A
  // slow recharge, so that the wind-up does not also limit how often the Program can be used.) Compared before
  // the burst term, which grows with the square of the damage that arrives.
  const base::JsonObject slow{{"charges", base::JsonObject{{"block", "act.charges"},
                                                           {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}}}}};
  const base::JsonObject extra{{"castTime", 1}};
  extra.assign(slow);
  const double never = withoutBurst({base::toJson(active("s",
                                                         {base::JsonObject{{"block", "del.line"},
                                                                           {"range", 12},
                                                                           {"width", 0.2},
                                                                           {"speed", 5},
                                                                           {"affects", base::JsonArray{"operative"}},
                                                                           {"onHit", base::JsonArray{HIT_50()}}}},
                                                         extra))}) -
                       25;
  const double always = withoutBurst({base::toJson(active("s",
                                                          {base::JsonObject{{"block", "del.line"},
                                                                            {"range", 12},
                                                                            {"width", 6},
                                                                            {"speed", 80},
                                                                            {"affects", base::JsonArray{"operative"}},
                                                                            {"onHit", base::JsonArray{HIT_50()}}}},
                                                          slow))}) -
                        25;
  test::ok(never > 0 && never < always * k("pressure"),
           base::cat("fully dodgeable slow/narrow/windup shot sits below pressure share: ", never, " / ", always));
}

// ---- hit rules --------------------------------------------------------------------------------------------------

CL_TEST("hit.first resolver: which classes stop a shot is decided by what the line affects") {
  const auto s = duel(9);
  const auto b = operative(s, B);
  drone(s, 1, 40, 17);
  equip(s, A,
        {active("any", {line({{"hit", base::JsonObject{{"block", "hit.first"}}}})}),
         active("ops", {line({{"affects", base::JsonArray{"operative"}}})})});
  test::equal(totalDamage(cast(s, A, "any", base::make<CastOptions>({.x = 60, .y = 17}), 20)->log, b), 0, "blocked by the Drone");
  test::equal(totalDamage(cast(s, A, "ops", base::make<CastOptions>({.x = 60, .y = 17}), 20)->log, b), 50,
              "a shot that only Operatives stop flies through");
}

CL_TEST("hit.first price: adding target classes never lowers price; damage that reaches Drones adds wave value") {
  // Invariant (Target classes): adding Drone/neutral classes to `affects` never lowers an effect's price.
  const base::JsonArray stun{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}};
  const double all = total({base::toJson(active("s", {line({}, stun)}))});
  const double ops = total({base::toJson(active("s", {line({{"affects", base::JsonArray{"operative"}}}, stun)}))});
  test::ok(all >= ops, base::cat(all, " against ", ops));
  // Damage: base Operative value holds, and reaching Drones/camps adds positive wave value on top.
  const auto b = price({base::toJson(active("s", {line()}))});
  const auto only = price({base::toJson(active("s", {line({{"affects", base::JsonArray{"operative"}}})}))});
  const auto onOps = b->programs[0]->lines.find([&](base::Ref<PriceLine> l) { return l->term == "value"; });
  const auto onWaves = b->programs[0]->lines.find([&](base::Ref<PriceLine> l) { return l->term == "on Drones and camps"; });
  test::ok(onOps && onWaves && (*onWaves)->credits > 0);
  test::ok(b->total > only->total);
  test::ok(!only->programs[0]->lines.some([&](base::Ref<PriceLine> l) { return l->term == "on Drones and camps"; }),
           "a shot that passes Drones has no such part");
}

CL_TEST("hit.pierce resolver: hits up to its maximum along the path, each later unit with the falloff") {
  const auto s = duel(9);
  const auto b = operative(s, B);
  const auto d1 = drone(s, 1, 39, 17);
  const auto d2 = drone(s, 1, 41, 17);
  const auto d3 = drone(s, 1, 43, 17);
  equip(s, A, {active("lance", {line({{"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 3}, {"falloff", 0.5}}}})})});
  const auto log = cast(s, A, "lance", base::make<CastOptions>({.x = 60, .y = 17}), 20)->log;
  test::deepEqual(base::Array<double>{totalDamage(log, d1), totalDamage(log, d2), totalDamage(log, d3), totalDamage(log, b)},
                  base::Array<double>{50, 25, 12.5, 0}, "nearest first, halved each time, stopped after three");
}

CL_TEST("hit.pierce price: piercing costs extra, falloff takes some of it back; further Operatives only where the mode has them") {
  const auto prices = [&](double teamSize) {
    const auto o = base::make<PriceOptions>({.teamSize = teamSize});
    const double first = total({base::toJson(active("s", {line()}))}, {}, o);
    const double pierce = total({base::toJson(active("s", {line({{"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}}}})}))}, {}, o);
    const double weak =
        total({base::toJson(active("s", {line({{"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}, {"falloff", 0.5}}}})}))}, {}, o);
    return std::tuple{first, pierce, weak};
  };
  // In a team of four the units behind the first count, and falloff takes part of them back.
  const auto [first, pierce, weak] = prices(4);
  test::ok(pierce > first * 1.3, base::cat(pierce, " against ", first));
  test::ok(weak < pierce && weak > first);
  // In a duel there is no second Operative behind the first: piercing still costs extra because nothing can
  // stand in its way, and falloff reduces wave-clear damage on further Drones in the lane (while an
  // Operative-only shot has no further units for falloff to act on).
  const auto [first1, pierce1, weak1] = prices(1);
  test::ok(pierce1 > first1 && pierce1 < pierce, base::cat(pierce1, " against ", first1, " and ", pierce));
  test::ok(weak1 < pierce1 && weak1 > first1, base::cat("falloff cuts wave-clear in 1v1: ", weak1, " between ", first1, " and ", pierce1));
  const double opOnlyPierce =
      total({base::toJson(
                active("s", {line({{"affects", base::JsonArray{"operative"}}, {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}}}})}))},
            {}, base::make<PriceOptions>({.teamSize = 1}));
  const double opOnlyWeak =
      total({base::toJson(active("s", {line({{"affects", base::JsonArray{"operative"}},
                                             {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}, {"falloff", 0.5}}}})}))},
            {}, base::make<PriceOptions>({.teamSize = 1}));
  test::equal(opOnlyWeak, opOnlyPierce);
}

CL_TEST("hit.return resolver: the shot comes back to its owner, hits again on the way, and the catch recharges") {
  const auto s = duel(6);
  const auto b = operative(s, B);
  const auto disc = base::make<ProgramDef>(
      {.id = "disc",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", base::JsonObject{{"block", "act.charges"},
                                        {"max", 1},
                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 600}},
                                                                    base::JsonObject{{"block", "rch.catch"}, {"count", 1}}}}}},
           {"do", base::JsonArray{line({{"range", 10}, {"hit", base::JsonObject{{"block", "hit.return"}, {"max", 5}, {"factor", 0.5}}}})}}}});
  equip(s, A, {disc});
  const auto log = cast(s, A, "disc", base::make<CastOptions>({.x = 60, .y = 17}), 40)->log;
  test::equal(totalDamage(log, b), 75, "50 on the way out, 25 on the way back");
  test::equal(programState(s, A, "disc")->charges, 1, "caught: the charge is back long before the 600 s");
  test::match(
      errorsOf(base::JsonObject{
                   {"id", "x"},
                   {"root", base::JsonObject{{"block", "act.active"},
                                             {"charges", base::JsonObject{{"block", "act.charges"},
                                                                          {"sources", base::JsonArray{base::JsonObject{{"block", "rch.catch"}}}}}},
                                             {"do", base::JsonArray{line()}}}}})
          .join("\n"),
      "never gets its first charge");
}

CL_TEST("hit.return price: a returning shot costs more than a piercing one") {
  const double pierce = total({base::toJson(active("s", {line({{"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}}}})}))});
  const double back = total({base::toJson(active("s", {line({{"hit", base::JsonObject{{"block", "hit.return"}, {"max", 5}}}})}))});
  test::ok(back > pierce);
}

// ---- instant areas ----------------------------------------------------------------------------------------------

CL_TEST("del.line_area resolver: everything inside the rectangle is hit at once, nothing outside") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto inside = drone(s, 1, 39, 17.9);
  const auto beside = drone(s, 1, 39, 19.5);
  const auto beyond = drone(s, 1, 46, 17);
  const auto behind = drone(s, 1, 33, 17);
  equip(s, A, {active("slash", {base::JsonObject{{"block", "del.line_area"}, {"range", 7}, {"width", 2}, {"effects", base::JsonArray{HIT_50()}}}})});
  const auto log = cast(s, A, "slash", base::make<CastOptions>({.x = 50, .y = 17}))->log;
  test::deepEqual(base::Array<base::Ref<Entity>>{b, inside, beside, beyond, behind}.map([&](base::Ref<Entity> u) { return totalDamage(log, u); }),
                  base::Array<double>{50, 50, 0, 0, 0});
}

CL_TEST("del.line_area price: instant without a wind-up costs most; every wind-up lowers the price") {
  const auto area = [&](double castTime) {
    return total({base::toJson(active("s",
                                      {base::JsonObject{{"block", "del.line_area"},
                                                        {"range", 7},
                                                        {"width", 2},
                                                        {"affects", base::JsonArray{"operative"}},
                                                        {"effects", base::JsonArray{HIT_50()}}}},
                                      {{"castTime", castTime}}))});
  };
  test::ok(area(1) < area(0.3) && area(0.3) < area(0), "every wind-up lowers the price strictly");
}

CL_TEST("del.cone resolver: units inside range and angle are hit") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto inAngle = drone(s, 1, 39, 19);
  const auto outAngle = drone(s, 1, 37, 21);
  const auto far = drone(s, 1, 46, 17);
  equip(s, A, {active("fan", {base::JsonObject{{"block", "del.cone"}, {"range", 6}, {"angle", 90}, {"effects", base::JsonArray{HIT_50()}}}})});
  const auto log = cast(s, A, "fan", base::make<CastOptions>({.x = 50, .y = 17}))->log;
  // (3, 2) is 34 degrees off the axis: inside the 45 degree half-angle. (1, 4) is 76 degrees off.
  test::deepEqual(base::Array<base::Ref<Entity>>{b, inAngle, outAngle, far}.map([&](base::Ref<Entity> u) { return totalDamage(log, u); }),
                  base::Array<double>{50, 50, 0, 0});
}

CL_TEST("del.cone price: a wider cone costs more where it can catch more: further Operatives in a team, more Drones without the wave rule") {
  const auto cone = [&](double angle, base::Ref<PriceOptions> o = base::make<PriceOptions>({})) {
    return total(
        {base::toJson(active("s", {base::JsonObject{{"block", "del.cone"}, {"range", 6}, {"angle", angle}, {"effects", base::JsonArray{HIT_50()}}}},
                             {{"castTime", 0.4}}))},
        {}, o);
  };
  test::ok(cone(120, base::make<PriceOptions>({.teamSize = 4})) > cone(30, base::make<PriceOptions>({.teamSize = 4})), "a team of four");
  const auto rulesOff = base::make<PriceOptions>({.balance = base::JsonObject{{"waveRules", base::JsonObject{{"areaDroneHits", 0}}}}});
  test::ok(cone(120, rulesOff) > cone(30, rulesOff), "a duel with the wave rules off");
  // Even in a duel a wider cone is easier to land and strictly pricier, though far less steeply than in a team.
  test::ok(cone(120) > cone(30));
  test::ok(cone(120, base::make<PriceOptions>({.teamSize = 4})) - cone(30, base::make<PriceOptions>({.teamSize = 4})) > cone(120) - cone(30));
}

CL_TEST("del.circle resolver: instant at the aim point within range; with a delay a telegraph lies there first") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  const auto near = drone(s, 1, 45.5, 18);
  equip(s, A,
        {
            active("bomb", {base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", 2}, {"effects", base::JsonArray{HIT_50()}}}}),
            active("late",
                   {base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", 2}, {"delay", 1}, {"effects", base::JsonArray{HIT_50()}}}}),
        });
  const auto log = cast(s, A, "bomb", base::make<CastOptions>({.x = 44, .y = 17}))->log;
  test::deepEqual(base::Array<double>{totalDamage(log, b), totalDamage(log, near)}, base::Array<double>{50, 50});
  recharge(s, A);
  // An aim point beyond the range is pulled in: 9 m out, the target at 14 m is not reached.
  place(s, b, 50, 17);
  test::equal(totalDamage(cast(s, A, "bomb", base::make<CastOptions>({.x = 50, .y = 17}))->log, b), 0);
  place(s, b, 44, 17);
  const auto c = cast(s, A, "late", base::make<CastOptions>({.x = 44, .y = 17}), 20);
  test::equal(totalDamage(c->log, b), 0, "not yet");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "telegraph"; }).length(), 1,
              "the telegraph is an entity");
  place(s, b, 48, 17);
  test::equal(totalDamage(runLog(s, 15), b), 0, "the target walked out during the delay");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).length(), 0);
}

CL_TEST("del.circle price: the delay decides how much of it can be dodged") {
  const auto circle = [&](double delay, double radius = 2) {
    return total({base::toJson(active("s", {base::JsonObject{{"block", "del.circle"},
                                                             {"range", 9},
                                                             {"radius", radius},
                                                             {"delay", delay},
                                                             {"affects", base::JsonArray{"operative"}},
                                                             {"effects", base::JsonArray{HIT_50()}}}}))});
  };
  // Any delay gives counterplay (shields, stasis, blinks) and lowers price strictly; past escape time it drops steeply.
  test::ok(circle(0.5) < circle(0));
  test::ok(circle(1.5) < circle(0.5) * 0.7);
  test::ok(circle(1.5, 4) > circle(1.5), "a larger circle is harder to leave");
}

CL_TEST("del.nova resolver: around the owner at cast level, around the hit below another delivery") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  const auto close = drone(s, 1, 38, 17);
  const auto byTarget = drone(s, 1, 45, 18);
  equip(s, A,
        {
            active("pulse", {base::JsonObject{{"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{HIT_50()}}}}),
            active("burst", {base::JsonObject{{"block", "del.target_enemy"},
                                              {"range", 10},
                                              {"effects", base::JsonArray{base::JsonObject{
                                                              {"block", "del.nova"}, {"radius", 2}, {"effects", base::JsonArray{HIT_50()}}}}}}}),
        });
  auto log = cast(s, A, "pulse")->log;
  test::deepEqual(base::Array<base::Ref<Entity>>{close, b, byTarget}.map([&](base::Ref<Entity> u) { return totalDamage(log, u); }),
                  base::Array<double>{50, 0, 0});
  log = cast(s, A, "burst", base::make<CastOptions>({.target = b}))->log;
  test::deepEqual(base::Array<base::Ref<Entity>>{close, b, byTarget}.map([&](base::Ref<Entity> u) { return totalDamage(log, u); }),
                  base::Array<double>{0, 50, 50}, "the blast is centred on the unit that was hit");
}

CL_TEST("del.nova price: a larger area around the owner costs more") {
  const auto nova = [&](double radius) {
    return total({base::toJson(active("s", {base::JsonObject{{"block", "del.nova"}, {"radius", radius}, {"effects", base::JsonArray{HIT_50()}}}}))});
  };
  test::ok(nova(6) > nova(3));
}

CL_TEST("del.attack resolver: the next basic attacks carry the effect, and nothing else does") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("charge",
                {base::JsonObject{{"block", "del.attack"},
                                  {"count", 2},
                                  {"window", 5},
                                  {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}, {"type", "override"}}}}}})});
  test::equal(cast(s, A, "charge")->reason, base::none);
  orderAttack(s, A, b);
  const auto log = runLog(s, 100);
  // 4 attacks in 100 ticks at one per second; 50 Kinetic against 20 Plating is 41.67.
  const double basics = log.filter([&](SimEvent e) {
                             const auto damage = e.tryAs<SimEventDamage>();
                             return damage && damage->instance->sourceKind == SourceKind::basicAttack;
                           })
                            .length();
  test::ok(basics >= 3, base::cat(basics, " basic attacks"));
  const auto riders = log.filter([&](SimEvent e) {
    const auto damage = e.tryAs<SimEventDamage>();
    return damage && damage->instance->programId == "charge";
  });
  test::equal(riders.length(), 2, "exactly two attacks were empowered");
  test::equal(a->statusCount, 0, "the empowerment is used up");
}

CL_TEST("del.attack price: priced as a targeted delivery at attack range, per empowered attack, up to the attacks that land on Operatives") {
  const auto empower = [&](double count) {
    return price({base::toJson(active("s", {base::JsonObject{{"block", "del.attack"}, {"count", count}, {"onHit", base::JsonArray{HIT_50()}}}}))});
  };
  const auto one = empower(1);
  test::ok(one->total < total({base::toJson(targeted("s", {HIT_50()}, 8))}), "attack range is shorter than 8 m");
  // Basic attacks land on Operatives at `attackOnOperatives` of the attacks possible; the uses that matter (g per
  // minute) cannot empower more attacks on Operatives than that. The value on Operatives grows with the count
  // until it reaches that number per minute.
  // Value on Operatives grows strictly with count while smoothly saturating toward landing / g.
  const double g = one->programs[0]->g;
  const double landing = k("attackOnOperatives") * one->standing->fireRate * 60;
  const auto value = [&](base::Ref<PriceBreakdown> b) {
    return termCredits(b, "value");
  };
  double prev = value(one);
  for (const auto& count : base::Array<double>{2, 3, 5}) {
    const double cur = value(empower(count));
    test::ok(cur > prev && cur <= value(one) * (landing / g) + 1e-6, base::cat("count ", count, ": ", cur, " vs ", prev));
    prev = cur;
  }
}

CL_TEST("del.delay resolver: children run after the delay, a fixed number of times; repeat 0 runs nothing") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto wave = [&](double repeat) {
    return active(
        base::cat("wave", repeat),
        {base::JsonObject{
            {"block", "del.delay"},
            {"seconds", 1},
            {"repeat", repeat},
            {"interval", 0.5},
            {"then", base::JsonArray{base::JsonObject{
                         {"block", "del.nova"},
                         {"radius", 8},
                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}}}}});
  };
  equip(s, A, {wave(3), wave(0)});
  const auto c = cast(s, A, "wave3", base::make<CastOptions>({}), 25);
  test::equal(totalDamage(c->log, b), 0, "nothing in the first second");
  test::equal(totalDamage(runLog(s, 12), b), 10, "the first run at 1.0 s");
  test::equal(totalDamage(runLog(s, 45), b), 20, "two more at 1.5 s and 2.0 s, and then no more");
  test::equal(totalDamage(cast(s, A, "wave0", base::make<CastOptions>({}), 90)->log, b), 0);
}

CL_TEST("del.delay price: repetitions multiply, and the delay is added to the warning") {
  const base::Json nova =
      base::JsonObject{{"block", "del.nova"}, {"radius", 2}, {"affects", base::JsonArray{"operative"}}, {"effects", base::JsonArray{HIT_50()}}};
  const double now = total({base::toJson(active("s", {nova}))});
  const double later =
      total({base::toJson(active("s", {base::JsonObject{{"block", "del.delay"}, {"seconds", 2}, {"then", base::JsonArray{nova}}}}))});
  test::ok(later < now, "everyone who saw the cast knows when it goes off");
  // Repetitions multiply the variable value above the per-Program base fee (25).
  const double plainLater =
      withoutBurst({base::toJson(active("s", {base::JsonObject{{"block", "del.delay"}, {"seconds", 2}, {"then", base::JsonArray{nova}}}}))}) - 25;
  const double plainThrice =
      withoutBurst(
          {base::toJson(active("s", {base::JsonObject{{"block", "del.delay"}, {"seconds", 2}, {"repeat", 3}, {"then", base::JsonArray{nova}}}}))}) -
      25;
  test::ok(base::abs(plainThrice - 3 * plainLater) <= 1, base::cat(plainThrice, " against ", plainLater));
  test::equal(
      price({base::toJson(active("s", {base::JsonObject{{"block", "del.delay"}, {"seconds", 2}, {"repeat", 0}, {"then", base::JsonArray{nova}}}}))})
          ->programs[0]
          ->credits,
      25, "nothing but the floor");
}

CL_TEST("del.global resolver: reaches every enemy Operative on the map, seen or not; with requiresVision only the seen") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  const auto hidden = operative(s, 3);
  equip(s, A,
        {
            active("strike", {base::JsonObject{{"block", "del.global"}, {"effects", base::JsonArray{HIT_50()}}}}),
            active("scan", {base::JsonObject{{"block", "del.global"}, {"requiresVision", true}, {"effects", base::JsonArray{HIT_50()}}}}),
        });
  auto log = cast(s, A, "strike")->log;
  test::deepEqual(base::Array<double>{totalDamage(log, b), totalDamage(log, hidden), totalDamage(log, operative(s, 1))},
                  base::Array<double>{50, 50, 0});
  log = cast(s, A, "scan")->log;
  test::deepEqual(base::Array<double>{totalDamage(log, b), totalDamage(log, hidden)}, base::Array<double>{50, 0});
}

CL_TEST(
    "del.global price: map-wide reach is among the most expensive deliveries; it reaches as many Operatives as the mode has, up to globalTargets") {
  const auto globalDef = active("s", {base::JsonObject{{"block", "del.global"}, {"effects", base::JsonArray{HIT_50()}}}});
  const auto visionDef = active("s", {base::JsonObject{{"block", "del.global"}, {"requiresVision", true}, {"effects", base::JsonArray{HIT_50()}}}});
  const auto four = base::make<PriceOptions>({.teamSize = 4});
  const double global = total({base::toJson(globalDef)}, {}, four);
  test::ok(global > total({base::toJson(targeted("s", {HIT_50()}, 30))}, {}, four) * 2, "in a team of four");
  test::ok(total({base::toJson(visionDef)}, {}, four) < global);
  test::ok(total({base::toJson(visionDef)}) < total({base::toJson(globalDef)}), "and in a duel");
  // The value on Operatives counts min(globalTargets, team size) Operatives: one in a duel.
  const auto value = [&](base::Ref<PriceOptions> o) {
    return termCredits(price({base::toJson(globalDef)}, {}, o), "value");
  };
  const double targets = k("globalTargets");
  test::ok(base::abs(value(four) / value(base::make<PriceOptions>({})) - base::min(targets, 4) / base::min(targets, 1)) < 1e-9);
}

}  // namespace cl::sim
