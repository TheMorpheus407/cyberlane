// Effect blocks: dmg.direct, dmg.dot, dmg.execute, cc.slow, cc.stun, cc.root, cc.airborne, cc.knockback,
// cc.pull, def.heal, def.shield, st.buff, st.debuff, vis.reveal, mob.dash, mob.blink, mob.leap, mob.haste,
// mob.teleport. One resolver test and one price test per block, named by block id.
#include "base/test.h"
#include "sim/context.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static bool near(double a, double b, double eps = 1e-6) {
  return base::abs(a - b) <= eps;
}

// ---- damage -----------------------------------------------------------------------------------------------------

CL_TEST("dmg.direct resolver: type decides the defence; scaling reads the owner's stats when the effect resolves") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto dmg = [&](std::string id, base::JsonObject o) {
    const base::JsonObject effect{{"block", "dmg.direct"}};
    effect.assign(o);
    return targeted(id, {effect});
  };
  equip(
      s, A,
      {dmg("tech", {{"amount", 120}}), dmg("kin", {{"amount", 120}, {"type", "kinetic"}}), dmg("true", {{"amount", 120}, {"type", "override"}}),
       dmg("scale", {{"amount", base::JsonObject{{"flat", 10}, {"weaponPower", 1}, {"compute", 0.5}, {"maxIntegrity", 0.1}}}, {"type", "override"}}),
       dmg("slowscale", {{"amount", base::JsonObject{{"weaponPower", 1}}}, {"type", "override"}})},
      {{"compute", 2}});
  b->basePlating = 50;
  b->plating = 50;
  test::ok(near(totalDamage(cast(s, A, "tech", base::make<CastOptions>({.target = b}))->log, b), 100), "120 Tech against 20 Firewall");
  test::ok(near(totalDamage(cast(s, A, "kin", base::make<CastOptions>({.target = b}))->log, b), 80), "120 Kinetic against 50 Plating");
  test::equal(totalDamage(cast(s, A, "true", base::make<CastOptions>({.target = b}))->log, b), 120, "Override ignores both");
  // 10 + 50 Weapon Power + 0.5 x 40 Compute + 0.1 x 600 Integrity.
  test::equal(totalDamage(cast(s, A, "scale", base::make<CastOptions>({.target = b}))->log, b), 140);
  // Read at resolution: a buff that arrives during the wind-up counts, though the cast began without it.
  equip(s, A,
        {targeted("slowscale", {base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"weaponPower", 1}}}, {"type", "override"}}},
                  10, {{"castTime", 0.5}})});
  cast(s, A, "slowscale", base::make<CastOptions>({.target = b}));
  a->baseAtkDamage = 200;
  a->atkDamage = 200;
  test::equal(totalDamage(runLog(s, 20), b), 200);
}

CL_TEST("dmg.direct resolver: a share of the target's Integrity is read at that moment and capped against non-Operatives") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("max", {base::JsonObject{{"block", "dmg.direct"}, {"pctOf", "max"}, {"pct", 0.1}, {"type", "override"}}}),
         targeted("cur", {base::JsonObject{{"block", "dmg.direct"}, {"pctOf", "current"}, {"pct", 0.5}, {"type", "override"}}}),
         targeted("mis", {base::JsonObject{{"block", "dmg.direct"}, {"pctOf", "missing"}, {"pct", 0.5}, {"type", "override"}}}),
         active("node", {base::JsonObject{{"block", "del.target_enemy"},
                                          {"range", 20},
                                          {"affects", base::JsonArray{"structure"}},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "dmg.direct"}, {"pctOf", "max"}, {"pct", 0.5}, {"type", "override"}}}}}})});
  b->hp = 400;
  test::equal(totalDamage(cast(s, A, "max", base::make<CastOptions>({.target = b}))->log, b), 60);
  b->hp = 400;
  test::ok(near(totalDamage(cast(s, A, "cur", base::make<CastOptions>({.target = b}))->log, b), 200, 1));
  b->hp = 400;
  test::ok(near(totalDamage(cast(s, A, "mis", base::make<CastOptions>({.target = b}))->log, b), 100, 1));
  const auto node = structure(s, "B.mid.outer");
  place(s, operative(s, A), 44, 17);
  const double dealt = totalDamage(cast(s, A, "node", base::make<CastOptions>({.target = node}))->log, node);
  test::equal(dealt, 150, "capped at 300, and Program damage on structures is halved");
  test::match(errorsOf(base::toJson(targeted("x", {base::JsonObject{{"block", "dmg.direct"}}}))).join("\n"), "deals no damage");
}

CL_TEST("dmg.direct price: more damage costs more; scaling follows the purchased stats; Override costs most") {
  const auto p = [&](base::JsonObject o, base::Record<double> aug = {}) {
    const base::JsonObject effect{{"block", "dmg.direct"}};
    effect.assign(o);
    return total({base::toJson(targeted("z", {effect}))}, aug) - total({}, aug);
  };
  const auto plainOf = [&](base::JsonObject o) {
    const base::JsonObject effect{{"block", "dmg.direct"}};
    effect.assign(o);
    return withoutBurst({base::toJson(targeted("z", {effect}))}) - withoutBurst({}) - 25;
  };
  test::ok(near(plainOf({{"amount", 200}}) / plainOf({{"amount", 100}}), 2, 0.02), "linear in the amount before the burst term");
  test::ok(p({{"amount", 200}}) - 25 > 2 * (p({{"amount", 100}}) - 25),
           "more than linear with it: damage per fight beyond burstFree is priced squared on top");
  test::ok(p({{"amount", 100}, {"type", "override"}}) > p({{"amount", 100}}) && p({{"amount", 100}}) > p({{"amount", 100}, {"type", "kinetic"}}));
  test::ok(p({{"amount", base::JsonObject{{"weaponPower", 1}}}}, {{"weapon", 4}}) > p({{"amount", base::JsonObject{{"weaponPower", 1}}}}) * 2,
           "the same Program costs more on a build with more Weapon Power");
  test::ok(p({{"amount", base::JsonObject{{"compute", 1}}}}) > 25, "Compute scaling carries a base scaling-potential fee even at 0 Compute");
  test::ok(p({{"amount", base::JsonObject{{"compute", 1}}}}, {{"compute", 5}}) > p({{"amount", base::JsonObject{{"compute", 1}}}}) + 100);
  test::ok(p({{"pctOf", "max"}, {"pct", 0.1}}) > p({{"pctOf", "current"}, {"pct", 0.1}}));
}

CL_TEST("dmg.dot resolver: pulses for its duration, reads the target anew each pulse, refreshes instead of stacking") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("burn", {base::JsonObject{{"block", "dmg.dot"}, {"amount", 40}, {"seconds", 2}, {"interval", 0.5}, {"type", "override"}}}),
         targeted("rot", {base::JsonObject{
                             {"block", "dmg.dot"}, {"pctOf", "current"}, {"pct", 0.2}, {"seconds", 2}, {"interval", 1}, {"type", "override"}}})});
  const auto c = cast(s, A, "burn", base::make<CastOptions>({.target = b}), 100);
  const auto pulses = damageTo(c->log, b);
  test::equal(pulses.length(), 4, "four pulses of 20 over two seconds");
  test::ok(near(totalDamage(c->log, b), 80));
  test::equal(pulses[0]->instance->sourceKind, SourceKind::dot);
  test::equal(pulses[0]->instance->directHit, false, "a pulse is not a hit");
  // Refresh: a second application half-way does not double the pulses, it restarts the duration.
  recharge(s, A);
  auto log = cast(s, A, "burn", base::make<CastOptions>({.target = b}), 20)->log;
  recharge(s, A);
  log = log.concat(cast(s, A, "burn", base::make<CastOptions>({.target = b}), 100)->log);
  test::ok(near(totalDamage(log, b), 20 + 80), base::cat("one pulse of the first, four of the second: ", totalDamage(log, b)));
  b->hp = 500;
  b->baseRegen = 0;
  b->regen = 0;
  const auto rot = damageTo(cast(s, A, "rot", base::make<CastOptions>({.target = b}), 70)->log, b);
  test::ok(near(rot[0]->amount, 100) && near(rot[1]->amount, 80), "20 % of 500, then 20 % of the 400 that are left");
}

CL_TEST("dmg.dot price: the same total over time costs less than at once") {
  const double dot = total({base::toJson(targeted("z", {base::JsonObject{{"block", "dmg.dot"}, {"amount", 50}, {"seconds", 2}}}))});
  const double direct = total({base::toJson(targeted("z", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}))});
  test::ok(dot < direct && dot > direct * 0.7);
}

CL_TEST("dmg.execute resolver: kills at or below the threshold, shields and all; does nothing above it") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A, {targeted("end", {base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.25}}})});
  equip(s, B, {active("ward", {base::JsonObject{{"block", "def.shield"}, {"amount", 500}, {"seconds", 10}}})});
  b->hp = 200;
  test::equal(totalDamage(cast(s, A, "end", base::make<CastOptions>({.target = b}))->log, b), 0, "200 of 600 is above a quarter");
  b->hp = 140;
  cast(s, B, "ward", base::make<CastOptions>({}), 1);
  test::equal(b->shield, 500);
  recharge(s, A);
  cast(s, A, "end", base::make<CastOptions>({.target = b}), 1);
  test::equal(b->alive, false, "below a quarter: dead, the shield does not save it");
  test::equal(s->world->players[A]->kills, 1);
}

CL_TEST("dmg.execute price: a higher threshold costs more") {
  const auto ex = [&](double threshold) {
    return total({base::toJson(targeted("z", {base::JsonObject{{"block", "dmg.execute"}, {"threshold", threshold}}}))});
  };
  test::ok(ex(0.3) > ex(0.1) * 2);
}

// ---- crowd control ----------------------------------------------------------------------------------------------

CL_TEST("cc.slow resolver: takes a share of the speed for its duration; the strongest slow applies") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("s30", {base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 2}}}),
         targeted("s60", {base::JsonObject{{"block", "cc.slow"}, {"pct", 0.6}, {"seconds", 1}}})});
  cast(s, A, "s30", base::make<CastOptions>({.target = b}), 1);
  test::ok(near(b->speed, (5.0 / 30) * 0.7));
  cast(s, A, "s60", base::make<CastOptions>({.target = b}), 1);
  test::ok(near(b->speed, (5.0 / 30) * 0.4), "not 0.7 x 0.4");
  run(s, 35);
  test::ok(near(b->speed, (5.0 / 30) * 0.7), "the weaker, longer one is still there");
  run(s, 40);
  test::equal(b->speed, 5.0 / 30);
  test::equal(structure(s, "B.mid.outer")->statusCount, 0);
}

CL_TEST("cc.slow price: stronger and longer cost more") {
  const auto slow = [&](double pct, double seconds) {
    return total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.slow"}, {"pct", pct}, {"seconds", seconds}}}))});
  };
  test::ok(slow(0.6, 2) > slow(0.3, 2) && slow(0.3, 4) > slow(0.3, 2));
}

CL_TEST("cc.stun resolver: no movement, no attacks, no casts, for its duration; longer with distance if asked") {
  const auto s = duel(5, base::make<SceneOptions>({.balance = base::JsonObject{{"programs", base::JsonObject{{"controlFatigueSeconds", 0}}}}}));
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("stun", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}),
         active("arrow", {base::JsonObject{{"block", "del.line"},
                                           {"range", 20},
                                           {"width", 1},
                                           {"speed", 30},
                                           {"onHit", base::JsonArray{base::JsonObject{
                                                         {"block", "cc.stun"}, {"seconds", 0.5}, {"perMetre", 0.2}, {"maxSeconds", 3}}}}}})});
  equip(s, B, {targeted("zap", {HIT_50()})});
  send(s, B, base::make<CommandMove>({.x = 60, .y = 17}));
  cast(s, A, "stun", base::make<CastOptions>({.target = b}), 1);
  test::equal(base::bitAnd(b->cc, CC_STUN), CC_STUN);
  const double x = b->x;
  test::equal(cast(s, B, "zap", base::make<CastOptions>({.target = a}))->reason, "disabled");
  run(s, 20);
  test::equal(b->x, x, "it does not move");
  run(s, 15);
  test::equal(b->cc, 0);
  test::ok(b->x > x, "afterwards its move order is carried out");
  // Attacks: an attack order given during a stun is accepted and carried out when the stun ends.
  place(s, b, 41, 17);
  recharge(s, A);
  cast(s, A, "stun", base::make<CastOptions>({.target = b}), 1);
  orderAttack(s, B, a);
  run(s, 20);
  test::equal(a->hp, 600, "it does not attack while stunned");
  run(s, 30);
  test::ok(a->hp < 600, "and does once the stun is over");
  // Distance scaling: wait past the 10 s hard-CC rolling window, then hit after 9.5 m of flight -> 0.5 + 0.2 x 9.5 = 2.4 s.
  send(s, B, base::make<CommandStop>({}));
  run(s, 300);
  place(s, b, 46.5, 17);
  cast(s, A, "arrow", base::make<CastOptions>({.x = 60, .y = 17}), 12);
  const auto stun = s->world->statuses.find([&](base::Ref<Status> q) { return q->kind == StatusKind::stun && q->targetId == b->id; });
  test::ok(stun.has(), "stunned by the arrow");
  const double secs = ((*stun)->until - s->world->tick + 3) / 30;
  test::ok(secs > 2.3 && secs < 2.6, base::cat("about 2.4 s: ", secs));
}

CL_TEST(
    R"(cc.stun price: a second of stun is worth the second it denies (stunPerSecond points of damage), and costs more than in proportion to its length)") {
  const auto k = [&](std::string name) {
    return DEFAULT_PRICING()->coefficients[name]->value;
  };
  const auto b = price({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}},
                                                    base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}))});
  const double stun = lineCredits(b, "z", "cc.stun");
  // The value line of the damage on Operatives: 100 points of Override, which arrive in full plus overridePremium.
  const double dmg = b->programs[0]
                         ->lines.filter([&](base::Ref<PriceLine> l) { return l->block == "dmg.direct" && l->term == "value"; })
                         .reduce([&](double sum, base::Ref<PriceLine> l) { return sum + l->credits; }, 0.0);
  test::ok(near(stun / dmg, k("stunPerSecond") / (100 * k("overridePremium")), 1e-9), base::cat(stun, " against ", dmg));
  const auto stunOf = [&](double seconds) {
    return price({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", seconds}}}))});
  };
  test::ok(near(lineCredits(stunOf(2), "z", "cc.stun"), 2 * lineCredits(stunOf(1), "z", "cc.stun"), 1e-6),
           "the stun's own line is linear in its length");
  test::ok(stunOf(2)->total > stunOf(1)->total * 1.8, "the control terms of the build make the whole more than linear");
}

CL_TEST("cc.root resolver: no movement, but attacks and casts go on; dashes are refused, blinks are not") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {targeted("root", {base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}})});
  equip(s, B,
        {targeted("zap", {HIT_50()}), active("dash", {base::JsonObject{{"block", "mob.dash"}, {"distance", 5}}}),
         active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", 5}}})});
  send(s, B, base::make<CommandMove>({.x = 60, .y = 17}));
  cast(s, A, "root", base::make<CastOptions>({.target = b}), 1);
  test::equal(base::bitAnd(b->cc, CC_ROOT), CC_ROOT);
  const double x = b->x;
  test::equal(cast(s, B, "zap", base::make<CastOptions>({.target = a}))->reason, base::none, "a rooted Operative casts");
  test::equal(cast(s, B, "dash", base::make<CastOptions>({.x = 60, .y = 17}))->reason, "rooted");
  test::equal(b->x, x);
  test::equal(cast(s, B, "blink", base::make<CastOptions>({.x = 60, .y = 17}), 1)->reason, base::none);
  test::ok(near(b->x, x + 5, 0.3), "the blink works");
}

CL_TEST("cc.root price: a root costs less than a stun of the same length") {
  test::ok(total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.root"}, {"seconds", 1.5}}}))}) <
           total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}))}));
}

CL_TEST("cc.airborne resolver: a knock-up disables like a stun and is its own class") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  equip(s, A, {targeted("up", {base::JsonObject{{"block", "cc.airborne"}, {"seconds", 1}}})});
  equip(s, B, {targeted("zap", {HIT_50()})});
  cast(s, A, "up", base::make<CastOptions>({.target = b}), 1);
  test::equal(b->cc, CC_AIRBORNE);
  test::equal(cast(s, B, "zap", base::make<CastOptions>({.target = operative(s, A)}))->reason, "disabled");
  run(s, 30);
  test::equal(b->cc, 0);
}

CL_TEST("cc.airborne price: a knock-up costs a little more than a stun") {
  const double up = total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.airborne"}, {"seconds", 1}}}))});
  const double stun = total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}))});
  test::ok(up > stun && up < stun * 1.3);
}

CL_TEST("cc.knockback resolver: pushes away from where the delivery came from, stops at walls, interrupts") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {targeted("shove", {base::JsonObject{{"block", "cc.knockback"}, {"distance", 6}, {"speed", 30}}})});
  equip(s, B, {targeted("zap", {HIT_50()}, 10, {{"castTime", 1}})});
  cast(s, B, "zap", base::make<CastOptions>({.target = a}));
  test::ok(s->world->players[B]->casting != base::none);
  cast(s, A, "shove", base::make<CastOptions>({.target = b}), 12);
  test::ok(near(b->x, 47, 0.2) && near(b->y, 17, 0.2), base::cat("pushed 6 m along the line from caster to target: ", b->x, ", ", b->y));
  test::equal(s->world->players[B]->casting, base::none, "the push interrupted its wind-up");
  // Against a wall: pushed up from y = 15, the lane ends at y = 14.
  place(s, a, 41, 18);
  place(s, b, 41, 15.5);
  recharge(s, A);
  cast(s, A, "shove", base::make<CastOptions>({.target = b}), 12);
  test::ok(b->y > 14.2 && b->y < 15.5, base::cat("stopped by the wall: ", b->y));
}

CL_TEST("cc.knockback price: a longer push costs more") {
  const auto push = [&](double distance) {
    return total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.knockback"}, {"distance", distance}}}))});
  };
  test::ok(push(8) > push(2) * 2);
}

CL_TEST("cc.pull resolver: pulls toward the owner and stops a gap in front") {
  const auto s = duel(9);
  const auto b = operative(s, B);
  equip(s, A,
        {active("hook", {base::JsonObject{
                            {"block", "del.line"},
                            {"range", 12},
                            {"width", 1},
                            {"speed", 30},
                            {"onHit", base::JsonArray{base::JsonObject{{"block", "cc.pull"}, {"distance", 20}, {"gap", 1.5}, {"speed", 30}}}}}})});
  cast(s, A, "hook", base::make<CastOptions>({.x = 60, .y = 17}), 25);
  test::ok(near(b->x, 37.5, 0.2), base::cat("1.5 m in front of the owner at x = 36: ", b->x));
}

CL_TEST("cc.pull price: a pull costs more than a push of the same length") {
  test::ok(total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.pull"}, {"distance", 6}}}))}) >
           total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.knockback"}, {"distance", 6}}}))}));
}

// ---- healing, shields, stats, vision ------------------------------------------------------------------------------

CL_TEST("def.heal resolver: restores Integrity at once or over time, never above the maximum, never for an enemy") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  equip(s, A,
        {active("mend", {base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 50}, {"maxIntegrity", 0.1}}}}}),
         active("drip", {base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 2}}})});
  a->baseRegen = 0;
  a->regen = 0;
  a->hp = 300;
  cast(s, A, "mend", base::make<CastOptions>({}), 1);
  test::equal(a->hp, 410, "50 + 10 % of 600");
  a->hp = 590;
  recharge(s, A);
  cast(s, A, "mend", base::make<CastOptions>({}), 1);
  test::equal(a->hp, 600);
  a->hp = 300;
  cast(s, A, "drip", base::make<CastOptions>({}), 31);
  test::ok(a->hp > 345 && a->hp < 375, base::cat("half of it after a second: ", a->hp));
  run(s, 60);
  test::ok(near(a->hp, 420, 0.01), base::cat("all of it after two: ", a->hp));
}

CL_TEST("def.heal price: a point healed costs about what a point of targeted damage costs, by the share of its uses that count") {
  const double heal = total({base::toJson(active("z", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}))});
  // Against what a point of targeted damage costs on Operatives alone (damage on Drones is a term of its own),
  // before the burst term: that reads damage per fight on Operatives, which a heal does not deal.
  const double dmg = withoutBurst({base::toJson(active(
      "z", {base::JsonObject{{"block", "del.target_enemy"},
                             {"range", 8},
                             {"affects", base::JsonArray{"operative"}},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}))});
  // A heal counts a share of all its uses (healUseShare: 0.55 until balance round 2, all of them since), damage
  // the uses that fall into fights; at 0.55 the two stood level.
  const double share = DEFAULT_PRICING()->coefficients["healUseShare"]->value / 0.55;
  test::ok(heal > dmg * 0.7 * share && heal < dmg * 1.3 * share, base::cat(heal, " against ", dmg, " at a share of ", share));
}

CL_TEST("def.shield resolver: takes damage before Integrity, whatever the type, and expires") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {active("ward", {base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 3}}})});
  a->baseRegen = 0;
  a->regen = 0;
  cast(s, A, "ward", base::make<CastOptions>({}), 1);
  test::equal(a->shield, 100);
  hit(s, a, 60, b);
  test::deepEqual(base::Array<double>{a->shield, a->hp}, base::Array<double>{40, 600});
  hit(s, a, 60, b);
  test::deepEqual(base::Array<double>{a->shield, a->hp}, base::Array<double>{0, 580}, "what is left over reaches Integrity");
  recharge(s, A);
  cast(s, A, "ward", base::make<CastOptions>({}), 1);
  run(s, 95);
  test::equal(a->shield, 0, "expired");
}

CL_TEST("def.shield price: a shield costs a little less than a heal of the same size") {
  const double shield = total({base::toJson(active("z", {base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 3}}}))});
  const double heal = total({base::toJson(active("z", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}))});
  // A heal counts for most of its uses, in and out of fights; a shield only for the fights it is timed into.
  test::ok(shield < heal && shield > heal * 0.45, base::cat(shield, " against ", heal));
  test::ok(total({base::toJson(active("z", {base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 0.5}}}))}) < shield,
           "a very short shield is cheaper");
}

CL_TEST("st.buff resolver: raises a stat for its duration; buffs from different blocks add up") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  equip(s, A,
        {active("fury", {base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 20}, {"seconds", 2}},
                         base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 1}, {"seconds", 2}}}),
         active("more", {base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 5}, {"seconds", 2}},
                         base::JsonObject{{"block", "st.buff"}, {"stat", "plating"}, {"amount", 30}, {"seconds", 2}}})});
  cast(s, A, "fury", base::make<CastOptions>({}), 1);
  cast(s, A, "more", base::make<CastOptions>({}), 1);
  test::deepEqual(base::Array<double>{a->atkDamage, a->atkCooldown, a->plating}, base::Array<double>{75, 15, 50});
  run(s, 70);
  test::deepEqual(base::Array<double>{a->atkDamage, a->atkCooldown, a->plating}, base::Array<double>{50, 30, 20});
  test::match(errorsOf(base::toJson(active("x", {base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 50}}}))).join("\n"),
              "at most 3");
}

CL_TEST("st.buff price: a timed buff never costs more than having the stat for good") {
  const double forGood = total({}, {{"weapon", 2}});
  const double short_ = total({base::toJson(active(
      "z", {base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}, {"seconds", 3}}},
      {{"charges",
        base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}}}}}}}))});
  const double always =
      total({base::toJson(active("z", {base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}, {"seconds", 60}}}))});
  test::ok(short_ < forGood * 0.5, base::cat(short_, " against ", forGood));
  test::ok(always <= forGood + 26, base::cat("permanent uptime costs the stat: ", always, " against ", forGood));
}

CL_TEST("st.debuff resolver: lowers a stat of the target; defences below zero count as zero") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("shred", {base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 50}, {"seconds", 2}}}),
         targeted("kin", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "kinetic"}}})});
  cast(s, A, "shred", base::make<CastOptions>({.target = b}), 1);
  test::equal(b->plating, -30);
  test::equal(totalDamage(cast(s, A, "kin", base::make<CastOptions>({.target = b}))->log, b), 100, "no mitigation, and no bonus damage either");
  run(s, 70);
  test::equal(b->plating, 20);
}

CL_TEST("st.debuff price: priced per point and second") {
  const auto d = [&](double amount, double seconds) {
    return total(
        {base::toJson(targeted("z", {base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", amount}, {"seconds", seconds}}}))});
  };
  test::ok(near(d(40, 4) / d(20, 4), 2, 0.1) && d(20, 8) > d(20, 4));
}

CL_TEST("vis.reveal resolver: the unit is seen by the owner's team wherever it goes, for the duration") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  equip(s, A, {targeted("tag", {base::JsonObject{{"block", "vis.reveal"}, {"seconds", 3}}})});
  cast(s, A, "tag", base::make<CastOptions>({.target = b}), 1);
  place(s, b, 72, 20);
  run(s, 2);
  test::ok(seenByTeam(b, 0), "36 m away, far outside vision, and still seen");
  run(s, 100);
  test::ok(!seenByTeam(b, 0), "the mark has run out");
}

CL_TEST("vis.reveal price: information is priced high") {
  const double reveal = total({base::toJson(targeted("z", {base::JsonObject{{"block", "vis.reveal"}, {"seconds", 4}}}))});
  // Against the plain value of a second of stun (what the stun enables is priced on top of that, across the build).
  const double stun = lineCredits(price({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}))}), "z", "cc.stun");
  test::ok(reveal > stun * 0.8);
}

// ---- movement ---------------------------------------------------------------------------------------------------

CL_TEST("mob.dash resolver: moves the owner fast toward the aim, toward a unit up to contact, or away; walls stop it") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("dash", {base::JsonObject{{"block", "mob.dash"}, {"distance", 6}, {"speed", 30}}}),
         active("gap", {base::JsonObject{{"block", "del.target_enemy"},
                                         {"range", 10},
                                         {"effects", base::JsonArray{base::JsonObject{
                                                         {"block", "mob.dash"}, {"distance", 12}, {"speed", 60}, {"toward", "target"}}}}}}),
         active("back", {base::JsonObject{{"block", "mob.dash"}, {"distance", 4}, {"speed", 30}, {"toward", "away"}}})});
  cast(s, A, "dash", base::make<CastOptions>({.x = 50, .y = 17}), 8);
  test::ok(near(a->x, 42, 0.05) && near(a->y, 17, 0.05), base::cat("6 m in 6 ticks: ", a->x));
  cast(s, A, "back", base::make<CastOptions>({.x = 50, .y = 17}), 8);
  test::ok(near(a->x, 38, 0.05));
  cast(s, A, "gap", base::make<CastOptions>({.target = b}), 8);
  test::ok(near(a->x, 43, 0.3), base::cat("up to contact with the target at 44: ", a->x));
  place(s, a, 40, 15);
  recharge(s, A);
  cast(s, A, "dash", base::make<CastOptions>({.x = 40, .y = 0}), 10);
  test::ok(a->y > 14.2, base::cat("a wall stops a dash: ", a->y));
}

CL_TEST("mob.dash price: priced per metre; a slow dash costs less") {
  const auto dash = [&](double distance, double speed = 30) {
    return total({base::toJson(active("z", {base::JsonObject{{"block", "mob.dash"}, {"distance", distance}, {"speed", speed}}}))}) - 25;
  };
  test::ok(near(dash(8) / dash(4), 2, 0.1));
  test::ok(dash(6, 12) < dash(6));
}

CL_TEST("mob.blink resolver: lands instantly at a clear aim through a wall") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  equip(s, A, {active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", 12}}})});
  // From the lane at (40, 15) across the wall into the alley at y = 6.
  place(s, a, 40, 15);
  cast(s, A, "blink", base::make<CastOptions>({.x = 40, .y = 6}), 0);
  test::ok(near(a->x, 40, 0.01) && near(a->y, 6, 0.3), base::cat("through the wall: ", a->y));
}

CL_TEST("mob.blink and mob.leap aimed into a wall land just beyond it if in range, otherwise just short") {
  for (const double distance : {12.0, 7.1, 7.0}) {
    const auto s = duel(8);
    const auto a = operative(s, A);
    equip(s, A,
          {active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", distance}}}),
           active("leap", {base::JsonObject{{"block", "mob.leap"}, {"distance", distance}, {"speed", 15}}})});
    for (const auto& id : base::Array<std::string>{"blink", "leap"}) {
      place(s, a, 40, 15);
      cast(s, A, id, base::make<CastOptions>({.x = 40, .y = 11}), id == "blink" ? 0 : 30);
      // The alley centred at y = 6 is walkable just below y = 8. At 7.1 m only the final fraction of a step reaches it.
      const bool landed = distance > 7 ? a->y >= 7.75 && a->y < 8 : a->y >= 14.4 && a->y < 15;
      test::ok(near(a->x, 40) && landed && 15 - a->y <= distance + 1e-6, base::cat(id, " at ", distance, " m landed at ", a->x, ", ", a->y));
    }
  }
}

CL_TEST("mob.blink price: a blink costs about twice a dash of the same length") {
  const double blink = total({base::toJson(active("z", {base::JsonObject{{"block", "mob.blink"}, {"distance", 6}}}))});
  const double dash = total({base::toJson(active("z", {base::JsonObject{{"block", "mob.dash"}, {"distance", 6}}}))});
  test::ok(blink > dash * 1.8 && blink < dash * 2.2);
}

CL_TEST("mob.leap resolver: jumps over a wall with a travel time and cannot be pushed in the air") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  equip(s, A, {active("leap", {base::JsonObject{{"block", "mob.leap"}, {"distance", 12}, {"speed", 15}}})});
  equip(s, B, {targeted("shove", {base::JsonObject{{"block", "cc.knockback"}, {"distance", 6}}}, 30)});
  place(s, a, 40, 15);
  place(s, operative(s, B), 40, 20);
  cast(s, A, "leap", base::make<CastOptions>({.x = 40, .y = 6}), 3);
  test::ok(a->y < 15 && a->y > 6.5, "on its way");
  cast(s, B, "shove", base::make<CastOptions>({.target = a}), 30);
  test::ok(near(a->y, 6, 0.3) && near(a->x, 40, 0.1), base::cat("landed where it aimed, the push did nothing: ", a->x, ", ", a->y));
}

CL_TEST("mob.leap price: between a dash and a blink") {
  const double leap = total({base::toJson(active("z", {base::JsonObject{{"block", "mob.leap"}, {"distance", 6}}}))});
  test::ok(leap > total({base::toJson(active("z", {base::JsonObject{{"block", "mob.dash"}, {"distance", 6}}}))}) &&
           leap < total({base::toJson(active("z", {base::JsonObject{{"block", "mob.blink"}, {"distance", 6}}}))}));
}

CL_TEST("mob.haste resolver: more speed for a while; the strongest haste applies and a slow multiplies with it") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  equip(s, A, {active("run", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.5}, {"seconds", 2}}})});
  equip(s, B, {targeted("slow", {base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}}})});
  cast(s, A, "run", base::make<CastOptions>({}), 1);
  test::ok(near(a->speed, (5.0 / 30) * 1.5));
  cast(s, B, "slow", base::make<CastOptions>({.target = a}), 1);
  test::ok(near(a->speed, (5.0 / 30) * 0.75));
  run(s, 70);
  test::equal(a->speed, 5.0 / 30);
}

CL_TEST("mob.haste price: always-on speed is priced like the mobility Augment") {
  const base::Json passive = base::JsonObject{
      {"id", "z"},
      {"root", base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}}}}}}};
  // +10 % of 5 m/s is two levels of the mobility Augment.
  test::ok(base::abs(total({passive}) - total({}, {{"mobility", 2}})) <= 26);
  test::ok(total({base::toJson(active("z", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.5}, {"seconds", 3}}}))}) > 25);
}

CL_TEST("mob.teleport resolver: behind a channel it is the Uplink, the way back to the base") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  const auto uplink = base::make<ProgramDef>(
      {.id = "uplink",
       .root = base::JsonObject{{"block", "act.channel"},
                                {"seconds", 4},
                                {"breaksOnDamage", true},
                                {"charges", base::JsonObject{{"block", "act.charges"},
                                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}}}}}},
                                {"onComplete", base::JsonArray{base::JsonObject{{"block", "mob.teleport"}, {"to", "base"}}}}}});
  equip(s, A, {uplink});
  send(s, A, base::make<CommandAttack>({.target = 0}));
  test::equal(cast(s, A, "uplink", base::make<CastOptions>({}), 100)->reason, base::none);
  test::ok(near(a->x, 36) && near(a->y, 17), "still channelling after 3.3 s");
  run(s, 25);
  test::deepEqual(base::Array<double>{a->x, a->y}, base::Array<double>{6, 18}, "at its spawn point");
}

CL_TEST("mob.teleport price: the Uplink is a cheap Program") {
  const auto uplink = base::make<ProgramDef>(
      {.id = "uplink",
       .root = base::JsonObject{{"block", "act.channel"},
                                {"seconds", 6},
                                {"breaksOnDamage", true},
                                {"charges", base::JsonObject{{"block", "act.charges"},
                                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}}}}}},
                                {"onComplete", base::JsonArray{base::JsonObject{{"block", "mob.teleport"}, {"to", "base"}}}}}});
  const double p = total({base::toJson(uplink)});
  test::ok(p >= 25 && p <= 120, base::cat("cheap, but not free: ", p));
}

}  // namespace cl::sim
