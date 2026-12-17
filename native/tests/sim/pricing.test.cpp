// The price function P(E) as a whole: its contract (v2 section 7), the reliability axis, uses per minute,
// synergies across the build, drawbacks, and that splitting a behaviour into several Programs is never cheaper.
#include "base/test.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json time(double seconds, double max = 1);
static bool near(double a, double b, double eps);

static base::Json time(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static bool near(double a, double b, double eps) {
  return base::abs(a - b) <= eps;
}

CL_TEST("pricing: every coefficient is data, finite, and carries its one-line reason") {
  const auto names = DEFAULT_PRICING()->coefficients.keys();
  test::ok(names.length() > 80);
  for (const auto& name : names) {
    const auto c = DEFAULT_PRICING()->coefficients[name];
    test::ok(base::isFinite(c->value), name);
    test::ok(base::Json(c->why).isString() && base::length(c->why) > 20 && !base::includes(c->why, "\n"), base::cat(name, ": one line of reasoning"));
  }
  const auto s = scene();
  test::throws([&] { createPriceContext(s->ctx->rules, base::make<PricingData>({.version = 1, .coefficients = {}}), 3); }, "reactionWindows");
  const auto without = base::make<PricingData>({.version = 1, .coefficients = DEFAULT_PRICING()->coefficients.clone()});
  without->coefficients.del("stunPerSecond");
  const auto pc = createPriceContext(s->ctx->rules, without, 3);
  test::throws(
      [&] { priceBuild(pc, {}, {compiled(base::toJson(targeted("z", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}})))}); },
      "no coefficient \"stunPerSecond\"");
}

CL_TEST("pricing: the contract: pure, whole Credits, never negative, the empty build is free") {
  test::equal(total({}), 0);
  const base::Array<base::Json> kit{base::toJson(targeted("a", base::JsonArray{HIT_50()})),
                                    base::toJson(active("b", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 6}}}))};
  test::equal(total(kit, {{"weapon", 2}}), total(kit, {{"weapon", 2}}), "the same build gives the same number");
  test::ok(base::isInteger(total(kit, {{"weapon", 2}})));
  // A Program that is nothing but drawbacks still costs its floor; the build never goes below zero.
  const auto burden = active("b", base::JsonArray{base::JsonObject{
                                      {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 5}}}}}});
  test::equal(total({base::toJson(burden)}), 25);
  // Order of Programs in the build does not matter.
  test::equal(total({kit[1], kit[0]}), total(kit));
}

CL_TEST("pricing: the breakdown explains the total: lines per Program and per term add up to it") {
  const auto stun = targeted(
      "stun", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}, base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}}}, 8,
      base::JsonObject{{"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}}});
  const auto shot = active(
      "shot",
      base::JsonArray{base::JsonObject{
          {"block", "del.line"},
          {"range", 14},
          {"width", 1},
          {"speed", 14},
          {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 100}, {"compute", 0.6}}}}}}}},
      base::JsonObject{{"castTime", 0.3}});
  const auto b = price({base::toJson(stun), base::toJson(shot)}, {{"weapon", 2}, {"compute", 3}});
  double sum = 0;
  for (const auto& l : b->lines)
    if (l->program == "") sum += l->credits;
  for (const auto& p : b->programs)
    for (const auto& l : p->lines) sum += l->credits;
  test::ok(near(sum, b->total, 1), base::cat("lines ", sum, " against total ", b->total));
  const auto stunPrice = b->programs.find([&](base::Ref<ProgramPrice> p) { return p->id == "stun"; });
  test::ok(stunPrice);
  test::deepEqual(
      stunPrice->lines.map([&](base::Ref<PriceLine> l) { return base::cat(l->block, ": ", base::split(l->term, ":")[0]); }).sort(),
      base::Array<std::string>{"act.active: base Program fee", "act.active: burst", "act.active: control chains", "act.active: control guarantees",
                               "cc.stun: value", "dmg.direct: on Drones and camps", "dmg.direct: value", "res.cost: runtime cost"});
  test::ok(stunPrice->lines.find([&](base::Ref<PriceLine> l) { return l->block == "res.cost"; })->credits < 0,
           "the runtime cost shows as a discount");
  const auto terms = b->lines.filter([&](base::Ref<PriceLine> l) { return l->program == ""; }).map([&](base::Ref<PriceLine> l) { return l->term; });
  test::ok(terms.includes("attack") && terms.includes("siege") && terms.includes("compute"), "Augments have their terms in the same function");
  test::ok(b->lines.some([&](base::Ref<PriceLine> l) { return base::RegExp("control synergy").test(l->term); }), "and synergies are named");
  test::equal(stunPrice->usesPerMinute, 6, "one charge per ten seconds");
}

namespace {
struct PResult {
  double uses;
  double g;
};
CL_FIELDS(PResult, uses, g);
}  // namespace

CL_TEST("pricing: uses per minute: stored charges count once per fight, recharge during fights for its share") {
  const auto p = [&](double seconds, double max = 1) -> base::Ref<PResult> {
    const auto q =
        price({base::toJson(targeted("z", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(seconds, max)}}))})->programs[0];
    return base::make<PResult>({.uses = q->usesPerMinute, .g = q->g});
  };
  // g(U) = min(U, fightsPerMinute x charges) + fightShare x U
  const double F = DEFAULT_PRICING()->coefficients["fightsPerMinute"]->value;
  const double fs = DEFAULT_PRICING()->coefficients["fightShare"]->value;
  test::deepEqual(p(6), base::make<PResult>({.uses = 10, .g = F + fs * 10}));
  test::ok(near(p(100)->g, 0.6 + fs * 0.6, 1e-9) && p(100)->uses == 0.6);
  test::deepEqual(p(6, 3), base::make<PResult>({.uses = 10, .g = F * 3 + fs * 10}));
  // An ultimate on 100 s is worth a fraction of the same effect on 6 s.
  const double ratio = total({base::toJson(targeted("z", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(100)}}))}) /
                       total({base::toJson(targeted("z", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(6)}}))});
  test::ok(ratio > 0.12 && ratio < 0.28, base::str(ratio));
  // No Program is used more often than its wind-up allows.
  const auto slowCast =
      price({base::toJson(targeted("z", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"castTime", 2}, {"charges", time(0.5)}}))})->programs[0];
  test::ok(near(slowCast->usesPerMinute, 60 / 2.25, 0.01));
}

CL_TEST("pricing: the reference reaction time follows the mode's command window") {
  const auto balance = loadBalance();
  const auto scripted = createPreview(balance, DEFAULT_PRICING(), 3);
  const auto human = createPreview(balance, DEFAULT_PRICING(), 8);
  test::ok(near(scripted->reaction, 0.2, 1e-9) && near(human->reaction, 16.0 / 30, 1e-9));
  const base::Json shot =
      base::JsonObject{{"augments", base::JsonObject{}},
                       {"programs", base::JsonArray{base::toJson(active("s",
                                                                        base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                                                                         {"range", 14},
                                                                                                         {"width", 1},
                                                                                                         {"speed", 14},
                                                                                                         {"affects", base::JsonArray{"operative"}},
                                                                                                         {"onHit", base::JsonArray{HIT_50()}}}},
                                                                        base::JsonObject{{"castTime", 0.2}}))}}};
  test::ok(human->price(shot) > scripted->price(shot), "against slower reactions the same shot is more reliable and costs more");
  const base::Json aimed =
      base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(targeted("s", base::JsonArray{HIT_50()}))}}};
  test::equal(human->price(aimed), scripted->price(aimed), "targeted delivery does not depend on it");
  test::equal(
      scripted->price(base::JsonObject{{"augments", base::JsonObject{}},
                                       {"programs", base::JsonArray{base::JsonObject{{"id", "x"}, {"root", base::JsonObject{{"block", "nope"}}}}}}}),
      -1);
}

CL_TEST("pricing: control elsewhere in the build makes a dodgeable delivery dearer, up to what dodging took away") {
  const auto slowShot =
      base::toJson(active("shot",
                          base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                           {"range", 14},
                                                           {"width", 1},
                                                           {"speed", 10},
                                                           {"affects", base::JsonArray{"operative"}},
                                                           {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}}},
                          base::JsonObject{{"castTime", 0.4}, {"charges", time(8)}}));
  const auto sureShot =
      base::toJson(active("shot",
                          base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                           {"range", 14},
                                                           {"affects", base::JsonArray{"operative"}},
                                                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}}},
                          base::JsonObject{{"charges", time(8)}}));
  const auto stun = base::toJson(
      targeted("stun", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.2}}}, 10, base::JsonObject{{"charges", time(8)}}));
  const auto slow = base::toJson(targeted("slow", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2}}}, 10,
                                          base::JsonObject{{"charges", time(8)}}));
  const auto synergy = [&](base::Array<base::Json> programs) {
    return price(programs)
        ->lines.filter([&](base::Ref<PriceLine> l) { return base::RegExp("control synergy").test(l->term); })
        .reduce([&](double s, base::Ref<PriceLine> l) { return s + l->credits; }, 0.0);
  };
  const double apart = total({slowShot}) + total({stun});
  const double together = total({slowShot, stun});
  test::ok(together > apart + 50, base::cat("together ", together, ", apart ", apart));
  // The stun turns the skillshot into a sure hit: the synergy is what dodging had taken from the shot.
  const auto fastShot =
      base::toJson(active("shot",
                          base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                           {"range", 14},
                                                           {"width", 1},
                                                           {"speed", 80},
                                                           {"affects", base::JsonArray{"operative"}},
                                                           {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}}},
                          base::JsonObject{{"charges", time(8)}}));
  // Fully covered, the synergy restores all dodge loss (and the faster zero-cast shot still keeps its own speed/wind-up edge).
  test::ok(total({slowShot, stun}) > apart + 100 && total({slowShot, stun}) <= total({fastShot, stun}),
           base::cat(total({slowShot, stun}), " against ", total({fastShot, stun})));
  test::equal(synergy({sureShot, stun}), 0, "a delivery that cannot be dodged gains nothing from it");
  test::ok(synergy({slowShot, slow}) > 0 && synergy({slowShot, slow}) < synergy({slowShot, stun}), "a slow helps less than a stun");
  // A stun carried by the dodgeable shot itself does not make that shot reliable.
  const auto selfStun =
      base::toJson(active("shot",
                          base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                           {"range", 14},
                                                           {"width", 1},
                                                           {"speed", 10},
                                                           {"affects", base::JsonArray{"operative"}},
                                                           {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}},
                                                                                     base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.2}}}}}},
                          base::JsonObject{{"castTime", 0.4}, {"charges", time(8)}}));
  test::ok(!price({selfStun})->lines.some([&](base::Ref<PriceLine> l) { return base::RegExp("control synergy").test(l->term); }));
}

CL_TEST("pricing: splitting one behaviour into several Programs is never cheaper") {
  const auto cmp = [&](base::Array<base::Json> whole, base::Array<base::Json> parts, std::string what, base::Record<double> aug = {}) {
    const double w = total(whole, aug);
    const double p = total(parts, aug);
    test::ok(p >= w - 1, base::cat(what, ": split ", p, ", whole ", w));
  };
  const base::JsonObject c{{"charges", time(10)}};
  // 1. Two effects of one cast, delivered separately.
  cmp({base::toJson(targeted(
          "a", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}, base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}}},
          10, c))},
      {base::toJson(targeted("a", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}, 10, c)),
       base::toJson(targeted("b", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}}}, 10, c))},
      "stun and damage");
  // 2. A targeted stun followed by a skillshot: the synergy is the same inside one Program and across two.
  const base::Json line = base::JsonObject{{"block", "del.line"},
                                           {"range", 14},
                                           {"width", 1},
                                           {"speed", 10},
                                           {"affects", base::JsonArray{"operative"}},
                                           {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}};
  const base::Json stun = base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 10},
                                           {"affects", base::JsonArray{"operative"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.2}}}}};
  cmp({base::toJson(active("a", base::JsonArray{stun, line}, c))},
      {base::toJson(active("a", base::JsonArray{stun}, c)), base::toJson(active("b", base::JsonArray{line}, c))}, "stun then shot");
  // 3. One Program with two charges against two Programs with one charge at half the rate each.
  cmp({base::toJson(targeted("a", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(10, 2)}}))},
      {base::toJson(targeted("a", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(20)}})),
       base::toJson(targeted("b", base::JsonArray{HIT_50()}, 10, base::JsonObject{{"charges", time(20)}}))},
      "charges");
  // 4. One big hit against two small ones.
  cmp({base::toJson(targeted("a", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}, 10, c))},
      {base::toJson(targeted("a", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}, 10, c)),
       base::toJson(targeted("b", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}, 10, c))},
      "magnitude");
  // 5. A stat bought as an Augment against the same stat spread over always-on passives.
  const auto passive = [&](std::string id, double amount) -> base::Json {
    return base::JsonObject{
        {"id", id},
        {"root",
         base::JsonObject{{"block", "act.passive"},
                          {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", amount}}}}}}};
  };
  cmp({}, {passive("a", 15), passive("b", 15), passive("c", 15), passive("d", 15)}, "stat as passives", {{"fireRate", 6}});
  test::ok(total({passive("a", 60)}, {{"fireRate", 6}}) >= total({}, {{"fireRate", 6}, {"weapon", 4}}), "and not cheaper than the Augment");
  // 6. A zone with two effects against two zones with one each.
  const auto zone = [&](base::Array<base::Json> effects) -> base::Json {
    return base::JsonObject{
        {"block", "del.circle"},
        {"range", 10},
        {"radius", 1},
        {"atPoint", base::JsonArray{base::JsonObject{{"block", "wld.zone"}, {"radius", 3}, {"seconds", 4}, {"effects", effects}}}}};
  };
  cmp({base::toJson(active("a",
                           base::JsonArray{zone(base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}},
                                                                base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 1}}})},
                           c))},
      {base::toJson(active("a", base::JsonArray{zone(base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}})}, c)),
       base::toJson(active("b", base::JsonArray{zone(base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 1}}})}, c))},
      "zone effects");
  // 7. A drawback cannot be moved to where it discounts more: the self-slow belongs to the Program that has it.
  const base::Json selfSlow =
      base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}}}}};
  cmp({base::toJson(active("a",
                           base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                            {"range", 10},
                                                            {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}}},
                                           selfSlow},
                           c))},
      {base::toJson(targeted("a", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}, 10, c)),
       base::toJson(active("b", base::JsonArray{selfSlow}, c))},
      "drawback");
  // 8. An on-hit Daemon and a proc-carrying Program, merged or apart.
  const base::Json daemon = base::JsonObject{
      {"id", "d"},
      {"root",
       base::JsonObject{{"block", "act.passive"},
                        {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}}}};
  const auto multi = [&](std::string id, double shots) -> base::Json {
    return base::JsonObject{
        {"id", id},
        {"proc", 1},
        {"root",
         base::JsonObject{{"block", "act.active"},
                          {"charges", time(10)},
                          {"do", base::JsonArray{base::JsonObject{
                                     {"block", "del.delay"},
                                     {"seconds", 0.1},
                                     {"repeat", shots},
                                     {"interval", 0.1},
                                     {"then", base::JsonArray{base::JsonObject{
                                                  {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}}}}}}}}};
  };
  cmp({daemon, multi("a", 4)}, {daemon, multi("a", 2), multi("b", 2)}, "proc hits");
}

CL_TEST("pricing: scaling follows the purchased stats, in both orders of purchase") {
  const auto scaling = base::toJson(
      targeted("z", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}, {"weaponPower", 1.5}}}}}));
  const auto flat = base::toJson(targeted("z", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 95}}}));
  // At the regulation Weapon Power of 50 both deal 95 and cost the same.
  test::equal(total({scaling}), total({flat}));
  // With weapon Augments the scaling Program is worth more: the build pays for the combination.
  const double cross = total({scaling}, {{"weapon", 6}}) - total({}, {{"weapon", 6}}) - total({scaling});
  test::ok(cross > 100, base::cat("the cross term: ", cross));
  test::ok(base::abs(total({flat}, {{"weapon", 6}}) - (total({}, {{"weapon", 6}}) + total({flat}))) <= 1,
           "a flat Program has none (but for the one rounding)");
}

CL_TEST("pricing: the ordering holds: a skillshot is the base; targeted, piercing and effects each cost extra") {
  const base::JsonObject c{{"charges", time(8)}};
  const base::JsonObject baseExtra{{"castTime", 0.25}};
  baseExtra.assign(c);
  const double base_ = total(
      {base::toJson(active("s",
                           base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                            {"range", 12},
                                                            {"width", 1.2},
                                                            {"speed", 16},
                                                            {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}},
                           baseExtra))});
  const base::JsonObject pierceExtra{{"castTime", 0.25}};
  pierceExtra.assign(c);
  const double pierce = total(
      {base::toJson(active("s",
                           base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                            {"range", 12},
                                                            {"width", 1.2},
                                                            {"speed", 16},
                                                            {"hit", base::JsonObject{{"block", "hit.pierce"}}},
                                                            {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}},
                           pierceExtra))});
  const base::JsonObject withSlowExtra{{"castTime", 0.25}};
  withSlowExtra.assign(c);
  const double withSlow = total({base::toJson(
      active("s",
             base::JsonArray{base::JsonObject{{"block", "del.line"},
                                              {"range", 12},
                                              {"width", 1.2},
                                              {"speed", 16},
                                              {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}},
                                                                        base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2}}}}}},
             withSlowExtra))});
  const base::JsonObject withStunExtra{{"castTime", 0.25}};
  withStunExtra.assign(c);
  const double withStun = total(
      {base::toJson(active("s",
                           base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                            {"range", 12},
                                                            {"width", 1.2},
                                                            {"speed", 16},
                                                            {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}},
                                                                                      base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}}}},
                           withStunExtra))});
  const double aimed = total({base::toJson(targeted("s", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}, 12, c))});
  const double aimedStun = total({base::toJson(targeted(
      "s", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}, base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, 12,
      c))});
  test::ok(base_ < pierce && base_ < withSlow && withSlow < withStun, base::cat(base_, " ", pierce, " ", withSlow, " ", withStun));
  test::ok(aimed > base_ * 1.5, base::cat("targeted costs a clear premium: ", aimed, " against ", base_));
  test::ok(aimedStun > withStun && aimedStun > aimed, "instant targeted hard control is the dearest of these");
  // A first Program is affordable from the starting Credits.
  test::ok(base_ > 100 && base_ <= 500, base::cat("the base skillshot costs ", base_));
}

}  // namespace cl::sim
