// The terms balance round 1 added to P(E) or changed: the burst term, the held seconds
// per fight that carry no chain surcharge, the cap on further targets by team size, areas on waves under the wave
// rule, the share of fire rate the attack terms count, the cap on empowered attacks, and the ground a zone takes.
// Wherever a test needs a number it reads it from the pricing data, so the tests follow the coefficients. Two of
// the mechanisms ship switched off by their value (chainFreeSeconds 0, fireRateShare 1): their tests set the
// coefficient themselves and check that the shipped value leaves them off.
#include <tuple>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
using Breakdown = base::Ref<PriceBreakdown>;
}

static double k(std::string name);
static bool close(double a, double b);
static double line(Breakdown b, std::string block, std::string term);
static base::Json zap(std::string id, double amount);
static double perFight(Breakdown b);
static double burstFor(double points);
static base::Json castOn(double range, base::Json amount, double seconds = 8);
static base::Ref<PriceOptions> freeChains();
static double heldPerFight(Breakdown b);
static double chainsFor(double h, double free);
static base::Json stunFor(std::string id, double seconds);
static double statLine(base::Ref<PricingData> pricing, base::Record<double> augments, std::string term);
static base::Json empower(double count, base::Record<base::Json> extra = {});
static base::Json groundZone(base::Record<base::Json> o = {}, double amount = 50);
static double pulsesOf(double seconds, double interval);

static double k(std::string name) {
  return DEFAULT_PRICING()->coefficients[name]->value;
}

/** True if two numbers agree to a relative 1e-9 (or an absolute 1e-9 near zero). */
static bool close(double a, double b) {
  return base::abs(a - b) <= 1e-9 * base::max(1, base::abs(a), base::abs(b));
}

/** Credits of the lines of one block with one term, over every Program of the breakdown. */
static double line(Breakdown b, std::string block, std::string term) {
  double sum = 0;
  for (const auto& p : b->programs) {
    for (const auto& l : p->lines) {
      if (l->block == block && l->term == term) sum += l->credits;
    }
  }
  return sum;
}

/** A targeted Program at 10 m that deals `amount` Override damage. */
static base::Json zap(std::string id, double amount) {
  return base::toJson(targeted(id, {base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}, {"type", "override"}}}));
}

static const std::string ON_DRONES = "on Drones and camps";
static const std::string CHAINS = "control chains: held seconds per fight, squared";
static const std::string GROUND = "ground denied to Operatives";

// The burst term.

/**
 * B, the Program damage a single damage Program puts on Operatives per fight, read from its value line: the line
 * is creditsPerValue x g x (damage value per use), and B is g x (damage value per use) / fightsPerMinute.
 */
static double perFight(Breakdown b) {
  return line(b, "dmg.direct", "value") / (k("creditsPerValue") * k("fightsPerMinute"));
}

/** The burst term from the coefficients for B points per fight: only the excess over burstFree, squared. */
static double burstFor(double points) {
  const double excess = base::max(0, points - k("burstFree"));
  return (k("creditsPerValue") * k("fightsPerMinute") * excess * excess) / k("burstIntegrity");
}

/** A cast on a unit at `range` metres, every `seconds` seconds, of `amount` damage of the default type. */
static base::Json castOn(double range, base::Json amount, double seconds) {
  return base::toJson(active(
      "c",
      {base::JsonObject{{"block", "del.target_enemy"},
                        {"range", range},
                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}}}},
      {{"charges",
        base::JsonObject{
            {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}}}}));
}

CL_TEST("burst: beyond burstFree points per fight a build pays creditsPerValue x fightsPerMinute x excess^2 / burstIntegrity") {
  const auto b = price({zap("z", 150)});
  test::ok(perFight(b) > k("burstFree"), base::cat(perFight(b), " points per fight"));
  const double burst = termCredits(b, BURST);
  test::ok(burst > 0);
  test::ok(close(burst, burstFor(perFight(b))), base::cat(burst, " for ", perFight(b), " points per fight"));
}

CL_TEST("burst: none up to burstFree points per fight, as for the flat cast on a unit of 140 every 8 s") {
  // Below burstFree points per fight there is no burst surcharge at all.
  for (const auto& range : base::Array<double>{6, 8}) {
    const auto b = price({castOn(range, 140)});
    test::ok(perFight(b) <= k("burstFree") + 1e-9, base::cat(range, " m: ", perFight(b), " points per fight"));
    test::ok(termCredits(b, BURST) < 1e-9, base::cat(range, " m: no burst"));
  }
  test::equal(price({castOn(6, 140)})->programs[0]->lines.filter([&](base::Ref<PriceLine> l) { return l->term == BURST; }).length(), 0,
              "below the free part there is no burst line at all");
  test::equal(termCredits(price({zap("z", 50)}), BURST), 0, "a small zap has none either");
}

CL_TEST("burst: absent for Programs that deal no damage (heal, stun); narrowing affects to drones never removes burst price") {
  const auto heal = active("h", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}}});
  const auto stun = targeted("s", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}});
  for (const auto& def : base::Array<base::Ref<ProgramDef>>{heal, stun}) {
    const auto b = price({base::toJson(def)});
    test::ok(b->total > 0);
    test::equal(termCredits(b, BURST), 0, def->id);
  }
  // Structural rule (Target classes): narrowing affects never lowers an effect's price or burst surcharge.
  const auto onWaves = active(
      "w", {base::JsonObject{{"block", "del.target_enemy"},
                             {"range", 8},
                             {"affects", base::JsonArray{"drone"}},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 1000}, {"type", "override"}}}}}});
  const auto onOps = active(
      "o", {base::JsonObject{{"block", "del.target_enemy"},
                             {"range", 8},
                             {"affects", base::JsonArray{"operative"}},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 1000}, {"type", "override"}}}}}});
  test::ok(termCredits(price({base::toJson(onWaves)}), BURST) >= termCredits(price({base::toJson(onOps)}), BURST),
           "drone-only damage keeps full burst surcharge");
}

CL_TEST("burst: convex in the excess: the burst line follows the square of what lies beyond burstFree") {
  const auto once = price({zap("z", 150)});
  const auto twice = price({zap("z", 300)});
  test::ok(close(perFight(twice) / perFight(once), 2), "twice the damage, twice the points per fight");
  const auto excess = [&](Breakdown b) {
    return perFight(b) - k("burstFree");
  };
  test::ok(excess(once) > 0);
  test::ok(close(termCredits(twice, BURST) / termCredits(once, BURST), base::inexact::pow(excess(twice) / excess(once), 2)));
  test::ok(termCredits(twice, BURST) > 2 * termCredits(once, BURST), "more than twice for twice the damage");
}

CL_TEST(
    "burst: computed on the build's sum: one hit of 300 costs what two Programs of 150 cost (plus one extra base fee), and each carries its share") {
  const auto one = price({zap("z", 300)});
  const auto two = price({zap("a", 150), zap("b", 150)});
  test::ok(base::abs(two->total - one->total - 25) <= 1, base::cat(one->total, " against ", two->total));
  test::ok(termCredits(two, BURST) > 0);
  test::ok(close(termCredits(one, BURST), termCredits(two, BURST)));
  for (const auto& p : two->programs) {
    const double own = p->lines.filter([&](base::Ref<PriceLine> l) { return l->term == BURST; })
                           .reduce([&](double sum, base::Ref<PriceLine> l) { return sum + l->credits; }, 0.0);
    test::ok(close(own, termCredits(two, BURST) / 2), base::cat(p->id, " carries half"));
  }
  // Bought in two builds, the halves cost less than together: the term reads the build, not the Program.
  test::ok(total({zap("a", 150)}) + total({zap("b", 150)}) < two->total);
}

CL_TEST("burst: a Program that scales with Compute pays none at low Compute and more than proportionally more at high Compute") {
  // The scaling cast of the round: 110 + 0.8 Compute on a unit at 8 m every 8 s.
  const auto at = [&](double compute) {
    return price({castOn(8, base::JsonObject{{"flat", 110}, {"compute", 0.8}})}, {{"compute", compute}});
  };
  for (const auto& level : base::Array<double>{0, 2}) {
    test::ok(perFight(at(level)) <= k("burstFree"), base::cat("level ", level, ": ", perFight(at(level))));
    test::equal(termCredits(at(level), BURST), 0, base::cat("Compute level ", level, ": within the free part"));
  }
  for (const auto& level : base::Array<double>{5, 10, 20}) {
    test::ok(close(termCredits(at(level), BURST), burstFor(perFight(at(level)))), base::cat("Compute level ", level));
  }
  const double ratio = perFight(at(20)) / perFight(at(10));
  test::ok(termCredits(at(20), BURST) / termCredits(at(10), BURST) > ratio * ratio, "the burst line grows faster than the square of the damage");
  test::ok(termCredits(at(10), BURST) > 0);
}

// Control chains begin after chainFreeSeconds. The shipped value is 0, which switches the free seconds off; the
// tests of the mechanism switch it on themselves.

constexpr double CHAIN_FREE = 3.0;
static base::Ref<PriceOptions> freeChains() {
  static thread_local const auto value = base::make<PriceOptions>({.coefficients = base::Record<double>{{"chainFreeSeconds", CHAIN_FREE}}});
  return value;
}

/** Held seconds per fight of a build of stun Programs, read from their stun lines (hold = applied seconds x weight). */
static double heldPerFight(Breakdown b) {
  return line(b, "cc.stun", "value") / (k("creditsPerValue") * k("stunPerSecond") * k("fightsPerMinute"));
}

/** The chain term from the coefficients for H held seconds per fight, with `free` seconds per fight free. */
static double chainsFor(double h, double free) {
  const double beyond = base::max(0, h - free);
  return (k("creditsPerValue") * k("fightsPerMinute") * k("stunPerSecond") * beyond * beyond) / k("chainSeconds");
}

static base::Json stunFor(std::string id, double seconds) {
  return base::toJson(targeted(id, {base::JsonObject{{"block", "cc.stun"}, {"seconds", seconds}}}));
}

CL_TEST("control chains: held seconds per fight up to chainFreeSeconds are free; beyond them the term grows with the square") {
  const base::Array<double> chains{};
  for (const auto& seconds : base::Array<double>{0.5, 1, 2, 3}) {
    const auto b = price({stunFor("s", seconds)}, {}, freeChains());
    const double h = heldPerFight(b);
    test::ok(close(termCredits(b, CHAINS), chainsFor(h, CHAIN_FREE)),
             base::cat(seconds, " s: ", termCredits(b, CHAINS), " for ", h, " held seconds per fight"));
    chains.push(termCredits(b, CHAINS));
  }
  test::ok(heldPerFight(price({stunFor("s", 0.5)}, {}, freeChains())) <= CHAIN_FREE);
  test::equal(chains[0], 0, "a single short stun pays no chain surcharge");
  // Still convex: every further second costs more than the one before.
  test::ok(chains[1] > 0 && chains[2] - chains[1] > chains[1] - chains[0] && chains[3] - chains[2] > chains[2] - chains[1], chains.join(" "));
  // As shipped the mechanism is off: the term starts at the first held second.
  const auto shipped = price({stunFor("s", 0.5)});
  test::ok(termCredits(shipped, CHAINS) > 0 && close(termCredits(shipped, CHAINS), chainsFor(heldPerFight(shipped), 0)),
           "as shipped, chainFreeSeconds 0");
}

CL_TEST("control chains: two short stuns in one build pay the surcharge that neither pays alone") {
  test::equal(termCredits(price({stunFor("a", 0.5)}, {}, freeChains()), CHAINS), 0);
  const auto both = price({stunFor("a", 0.5), stunFor("b", 0.5)}, {}, freeChains());
  test::ok(heldPerFight(both) > CHAIN_FREE);
  test::ok(termCredits(both, CHAINS) > 0);
  test::ok(close(termCredits(both, CHAINS), chainsFor(heldPerFight(both), CHAIN_FREE)));
}

// Further targets are capped by the team size.

constexpr double DENSITY_PI = 3.14159265;

CL_TEST("team cap: an area counts 1 + min(maxExtraTargets, team size - 1, area x unitDensity) Operatives") {
  const auto circle = [&](double radius) {
    return base::toJson(
        active("c", {base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", radius}, {"effects", base::JsonArray{HIT_50()}}}}));
  };
  const auto value = [&](double radius, double teamSize) {
    return line(price({circle(radius)}, {}, base::make<PriceOptions>({.teamSize = teamSize})), "dmg.direct", "value");
  };
  for (const auto& radius : base::Array<double>{3, 8}) {
    for (const auto& teamSize : base::Array<double>{2, 4, 8}) {
      const double units = 1 + base::min(k("maxExtraTargets"), teamSize - 1, DENSITY_PI * radius * radius * k("unitDensity"));
      test::ok(close(value(radius, teamSize) / value(radius, 1), units), base::cat("radius ", radius, ", team size ", teamSize));
    }
  }
  // Even in a duel a larger circle carries a small monotonic area-ease premium; in teams the multi-target cap dominates.
  test::ok(value(8, 1) > value(3, 1));
  test::ok(value(8, 4) - value(3, 4) > (value(8, 1) - value(3, 1)) * 3);
}

CL_TEST(
    "team cap: a piercing shot costs in a duel what the shot that stops at the first Operative costs, more in a team, never beyond maxExtraTargets") {
  const auto shot = [&](base::Json hit) {
    return base::toJson(active("s", {base::JsonObject{{"block", "del.line"},
                                                      {"range", 12},
                                                      {"width", 1},
                                                      {"speed", 30},
                                                      {"affects", base::JsonArray{"operative"}},
                                                      {"hit", hit},
                                                      {"onHit", base::JsonArray{HIT_50()}}}}));
  };
  const auto first = shot(base::JsonObject{{"block", "hit.first"}});
  const auto pierce = [&](double max, double falloff = 1) {
    return shot(base::JsonObject{{"block", "hit.pierce"}, {"max", max}, {"falloff", falloff}});
  };
  test::equal(total({pierce(5)}), total({first}), "a duel");
  const auto value = [&](base::Json def, base::Ref<PriceOptions> o) {
    return line(price({def}, {}, o), "dmg.direct", "value");
  };
  const auto four = base::make<PriceOptions>({.teamSize = 4});
  test::ok(close(value(pierce(5), four) / value(first, four), 1 + base::min(k("maxExtraTargets"), 3, k("pierceExtra") * 4)));
  test::ok(close(value(pierce(5, 0.5), four) / value(first, four), 1 + 0.5 * base::min(k("maxExtraTargets"), 3, k("pierceExtra") * 4)));
  test::ok(total({pierce(5)}, {}, four) > total({first}, {}, four));
  const auto eight = base::make<PriceOptions>({.teamSize = 8});
  test::ok(close(value(pierce(20), eight) / value(first, eight), 1 + k("maxExtraTargets")), "the coefficient caps it however many could be pierced");
}

// Areas on waves under the wave rule.

CL_TEST(
    R"(areaDrones: with areaDroneHits 0 an area is priced for the Drones it covers, as shipped (1) for one Drone's worth, never for more than the rule deals)") {
  const auto circle = [&](double radius) {
    return base::toJson(
        active("c", {base::JsonObject{{"block", "del.circle"}, {"range", 9}, {"radius", radius}, {"effects", base::JsonArray{HIT_50()}}}}));
  };
  const auto waves = [&](double radius, base::Null<double> hits) {
    return line(price({circle(radius)}, {},
                      hits == base::none
                          ? base::make<PriceOptions>({})
                          : base::make<PriceOptions>({.balance = base::JsonObject{{"waveRules", base::JsonObject{{"areaDroneHits", *hits}}}}})),
                "dmg.direct", ON_DRONES);
  };
  const auto covered = [&](double radius) {
    return 1 + base::min(k("maxDrones") - 1, DENSITY_PI * radius * radius * k("droneDensity"));
  };
  for (const auto& radius : base::Array<double>{0.5, 3}) {
    const double shipped = waves(radius, base::none);
    test::ok(shipped > 0);
    test::ok(close(waves(radius, 1), shipped), "balance.json ships areaDroneHits 1");
    test::ok(close(waves(radius, 0) / shipped, covered(radius)),
             base::cat("radius ", radius, ": off, the area is priced for ", covered(radius), " Drones"));
    test::ok(close(waves(radius, 2) / shipped, base::min(covered(radius), 2)), base::cat("radius ", radius, ": two hits, two Drones' worth at most"));
  }
  test::ok(waves(3, 0) > waves(3, 1));
}

// Fire rate counts for a share in the attack terms. The shipped share is 1, which switches the mechanism off; the
// test of the mechanism sets a share below 1 itself.

/** A stat line of a build of Augments only, priced with the given pricing data. */
static double statLine(base::Ref<PricingData> pricing, base::Record<double> augments, std::string term) {
  const auto s = scene();
  const auto b = priceBuild(createPriceContext(s->ctx->rules, pricing, 3), augments, {});
  return b->lines.filter([&](base::Ref<PriceLine> l) { return l->program == "" && l->term == term; })
      .reduce([&](double sum, base::Ref<PriceLine> l) { return sum + l->credits; }, 0.0);
}

CL_TEST(
    "fireRateShare: a level of fire rate adds fireRateShare of what it would add at share 1; a weapon level at the regulation rate is unaffected") {
  const double share = 0.5;
  const auto counted = withCoefficients({{"fireRateShare", share}});
  const auto full = withCoefficients({{"fireRateShare", 1}});
  for (const auto& term : base::Array<std::string>{"attack", "siege"}) {
    const double part = statLine(counted, {{"fireRate", 1}}, term);
    test::ok(part > 0);
    test::ok(close(part / statLine(full, {{"fireRate", 1}}, term), share), term);
    test::ok(close(statLine(counted, {{"weapon", 1}}, term), statLine(full, {{"weapon", 1}}, term)), base::cat(term, ": weapon level"));
    // As shipped the mechanism is off: a level of fire rate counts in full.
    test::ok(close(statLine(DEFAULT_PRICING(), {{"fireRate", 1}}, term), statLine(full, {{"fireRate", 1}}, term)), base::cat(term, ": as shipped"));
  }
  // The attack line of one fire-rate level from the coefficients: the regulation Weapon Power times the counted
  // share of the extra rate, per minute, for the attacks that land on the reference target.
  const auto s = scene();
  const auto rules = s->ctx->rules;
  const double base_ = rules->mitigationBase;
  const double expected = k("creditsPerValue") * rules->operative->attack->damage * share * rules->augments["fireRate"]->perLevel * 60 *
                          k("attackOnOperatives") * (base_ / (base_ + k("refTargetPlating")));
  test::ok(close(statLine(counted, {{"fireRate", 1}}, "attack"), expected));
}

// Empowered attacks are capped by the attacks that land on Operatives.

static base::Json empower(double count, base::Record<base::Json> extra) {
  const base::JsonObject attack{{"block", "del.attack"}, {"count", count}, {"onHit", base::JsonArray{HIT_50()}}};
  attack.assign(extra);
  return base::toJson(active("e", {attack}));
}

CL_TEST(
    R"(del.attack cap: with few uses the Operative part is uncapped; beyond the attacks that land on Operatives it stops growing and the rest is priced on Drones)") {
  const auto one = price({empower(1)});
  const double g = one->programs[0]->g;
  const double landing = k("attackOnOperatives") * one->standing->fireRate * 60;
  test::ok(landing / g >= 1, "one empowered attack per use lands on an Operative");
  test::equal(line(one, "dmg.direct", ON_DRONES), 0, "nothing left over for Drones");
  const double perAttack = line(one, "dmg.direct", "value");
  const double firstOverflow = base::max(2, base::ceil(landing / g));
  const auto counts = base::Set<double>::from(base::Array<double>{firstOverflow, base::min(5, firstOverflow + 1), 5}).values().toArray();
  double prevOp = perAttack;
  for (const auto& count : counts) {
    const auto b = price({empower(count)});
    const double op = line(b, "dmg.direct", "value");
    const double dr = line(b, "dmg.direct", ON_DRONES);
    test::ok(op > prevOp && op <= perAttack * (landing / g) + 1e-6, base::cat("count ", count, ": Operative part rises smoothly toward landing"));
    test::ok(dr > 0, base::cat("count ", count, ": overflow priced on Drones (", dr, ")"));
    prevOp = op;
  }
  test::ok(line(price({empower(5)}), "dmg.direct", "value") > line(price({empower(firstOverflow)}), "dmg.direct", "value"),
           "strictly monotonic while approaching the cap");
  test::ok(line(price({empower(5)}), "dmg.direct", "value") <= perAttack * (landing / g) + 1e-6, "never exceeds the landing cap");
  // More fire rate lands more attacks on Operatives and lifts the cap.
  test::ok(line(price({empower(firstOverflow)}, {{"fireRate", 5}}), "dmg.direct", "value") >
           line(price({empower(firstOverflow)}), "dmg.direct", "value"));
}

CL_TEST("del.attack cap: an empowered attack that does not touch Drones gets no Drone part") {
  const auto b = price({empower(5, {{"affects", base::JsonArray{"operative", "structure"}}})});
  test::equal(line(b, "dmg.direct", ON_DRONES), 0);
  test::ok(close(line(b, "dmg.direct", "value"), line(price({empower(5)}), "dmg.direct", "value")));
}

// The ground a zone takes.

/** A zone on the ground around the owner (cast level, delivery weight 1) that takes Operatives only. */
static base::Json groundZone(base::Record<base::Json> o, double amount) {
  const base::JsonObject zone{{"block", "wld.zone"},
                              {"radius", 3},
                              {"seconds", 4},
                              {"interval", 0.5},
                              {"affects", base::JsonArray{"operative"}},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}, {"type", "override"}}}}};
  zone.assign(o);
  return base::toJson(active("z", {zone}));
}

/** Pulses one unit takes if it stays for the whole zone. */
static double pulsesOf(double seconds, double interval) {
  return seconds / interval;
}

CL_TEST("wld.zone ground: a hostile zone on the ground that touches Operatives takes zoneGroundPerSecond x seconds x min(1.5, radius / 2)") {
  // 50 Override per pulse for eight pulses is far above zoneThreat: the ground counts in full.
  test::ok(50 * k("overridePremium") * pulsesOf(4, 0.5) >= k("zoneThreat"));
  const auto b = price({groundZone()});
  const double g = b->programs[0]->g;
  const double expected = k("creditsPerValue") * g * k("zoneGroundPerSecond") * 4 * base::min(1.5, 3.0 / 2);
  test::ok(close(line(b, "wld.zone", GROUND), expected), base::cat(line(b, "wld.zone", GROUND), " against ", expected));
  const auto ground = [&](base::Record<base::Json> o) {
    return line(price({groundZone(o)}), "wld.zone", GROUND);
  };
  test::ok(close(ground({{"seconds", 8}}), 2 * ground({})), "it grows with the lifetime");
  test::ok(close(ground({{"radius", 2}}), ground({}) / 1.5), "and with the radius up to 3 m");
  test::ok(close(ground({{"radius", 6}}), ground({})), "but not beyond");
}

CL_TEST("wld.zone ground: none for an aura, an always-on zone, or a zone for allies; narrowing affects to drones keeps full ground price") {
  const auto aura = groundZone({{"follow", true}});
  const base::JsonObject always{
      {"id", "z"},
      {"root",
       base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{
                            {"block", "wld.zone"},
                            {"radius", 3},
                            {"seconds", 4},
                            {"interval", 0.5},
                            {"affects", base::JsonArray{"operative"}},
                            {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}}}}}};
  const auto allies = active("z", {base::JsonObject{{"block", "wld.zone"},
                                                    {"radius", 3},
                                                    {"seconds", 4},
                                                    {"interval", 0.5},
                                                    {"side", "ally"},
                                                    {"affects", base::JsonArray{"operative"}},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 20}}}}}});
  for (const auto& [name, def] :
       base::Array<std::tuple<std::string, base::Json>>{{"aura", aura}, {"always on", always}, {"for allies", base::toJson(allies)}}) {
    const auto b = price({def});
    test::ok(b->total > 0, name);
    test::equal(line(b, "wld.zone", GROUND), 0, name);
  }
  // Structural rule (Target classes): narrowing affects never removes ground-denial value.
  const auto wavesOnly = groundZone({{"affects", base::JsonArray{"drone"}}});
  const auto opsZone = groundZone({{"affects", base::JsonArray{"operative"}}});
  test::ok(line(price({wavesOnly}), "wld.zone", GROUND) >= line(price({opsZone}), "wld.zone", GROUND), "drone-only zone keeps full ground price");
}

CL_TEST("wld.zone ground: below zoneThreat points for a whole stay it counts in proportion") {
  const auto ground = [&](double amount) {
    return line(price({groundZone({}, amount)}), "wld.zone", GROUND);
  };
  const double full = ground(50);
  for (const auto& amount : base::Array<double>{1, 2, 5}) {
    const double threat = base::min(1, (amount * k("overridePremium") * pulsesOf(4, 0.5)) / k("zoneThreat"));
    test::ok(threat < 1);
    test::ok(close(ground(amount) / full, threat), base::cat(amount, " per pulse: ", ground(amount) / full, " against ", threat));
  }
  test::ok(close(ground(100), full), "above it, more damage takes no more ground");
}

CL_TEST("wld.zone ground: the threat is what one Operative takes, whatever the zone also does to Drones") {
  // The same pulses on an Operative, once with Drones in the affected classes. Below zoneThreat, so the threat
  // decides the ground; a Drone does not leave a zone and has no say in whether staying is worth it.
  const auto ground = [&](base::Array<std::string> affects) {
    return line(price({groundZone({{"affects", base::toJson(affects)}}, 5)}), "wld.zone", GROUND);
  };
  test::ok(close(ground({"operative", "drone"}), ground({"operative"})),
           base::cat(ground({"operative", "drone"}), " against ", ground({"operative"})));
}

}  // namespace cl::sim
