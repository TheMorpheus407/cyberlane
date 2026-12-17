// What balance round 2 added to P(E): a worth of its own for the damage of a shot
// that goes through a wave (pierceDroneValue), split off from droneValue so that areas, which share their damage
// among Drones under the wave rule, and piercing shots, which do not, can be set apart. Wherever a test needs a
// number it reads it from the pricing data or sets the coefficient itself.
#include "base/test.h"
#include "sim/context.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
using Breakdown = base::Ref<PriceBreakdown>;
}

static double k(std::string name);
static bool close(double a, double b);
static double line(Breakdown b, std::string term);
static base::Json shot(base::Opt<base::Json> hit = base::none);
static base::Json PIERCE();
static base::Json RETURN();
static base::Json circle();
static base::Json guard(double seconds, double charges = 1);

static double k(std::string name) {
  return DEFAULT_PRICING()->coefficients[name]->value;
}

static bool close(double a, double b) {
  return base::abs(a - b) <= 1e-9 * base::max(1, base::abs(a), base::abs(b));
}

static const std::string ON_DRONES = "on Drones and camps";

static double line(Breakdown b, std::string term) {
  double sum = 0;
  for (const auto& p : b->programs) {
    for (const auto& l : p->lines) {
      if (l->term == term) sum += l->credits;
    }
  }
  return sum;
}

static base::Json shot(base::Opt<base::Json> hit) {
  const base::JsonObject delivery{{"block", "del.line"}, {"range", 12}, {"width", 1.4}, {"speed", 22}};
  if (hit.has() && hit->truthy()) delivery.set("hit", *hit);
  delivery.set("onHit", base::JsonArray{HIT_50()});
  return base::toJson(active("s", {delivery}));
}

static base::Json PIERCE() {
  static thread_local const base::Json value = base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}};
  return value;
}

static base::Json RETURN() {
  static thread_local const base::Json value = base::JsonObject{{"block", "hit.return"}, {"max", 3}, {"factor", 0.5}};
  return value;
}

static base::Json circle() {
  static thread_local const base::Json value = base::toJson(
      active("c", {base::JsonObject{{"block", "del.circle"}, {"range", 10}, {"radius", 3}, {"delay", 0.5}, {"effects", base::JsonArray{HIT_50()}}}}));
  return value;
}

CL_TEST("pierceDroneValue: prices piercing and returning shots at or above droneValue for wave clear") {
  test::ok(k("pierceDroneValue") >= k("droneValue"), "piercing wave-clear is priced at least as high as area droneValue");
  for (const auto& p : base::JsonArray{shot(), shot(PIERCE()), shot(RETURN()), circle()}) {
    const auto shipped = price({p});
    const auto same = price({p}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"pierceDroneValue", k("droneValue")}}}));
    if (k("pierceDroneValue") == k("droneValue")) test::equal(shipped->total, same->total);
    test::ok(line(shipped, ON_DRONES) > 0, "every one of them is priced for what it does to a wave");
  }
}

CL_TEST("pierceDroneValue: the wave part of a piercing or returning shot follows it, and nothing else does") {
  const double base_ = k("pierceDroneValue");
  for (const auto& hit : base::JsonArray{PIERCE(), RETURN()}) {
    const auto one = price({shot(hit)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"pierceDroneValue", base_}}}));
    const auto two = price({shot(hit)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"pierceDroneValue", 2 * base_}}}));
    test::ok(close(line(two, ON_DRONES), 2 * line(one, ON_DRONES)), "twice the coefficient, twice the wave part");
    test::ok(close(two->programs[0]
                       ->lines.filter([&](base::Ref<PriceLine> l) { return l->term != ON_DRONES; })
                       .reduce([&](double s, base::Ref<PriceLine> l) { return s + l->credits; }, 0.0),
                   one->programs[0]
                       ->lines.filter([&](base::Ref<PriceLine> l) { return l->term != ON_DRONES; })
                       .reduce([&](double s, base::Ref<PriceLine> l) { return s + l->credits; }, 0.0)),
             "the rest of the Program costs the same");
  }
  // A shot that stops at the first unit and an area are priced by droneValue alone.
  for (const auto& p : base::JsonArray{shot(), circle()}) {
    const auto one = price({p});
    const auto two = price({p}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"pierceDroneValue", 5 * base_}}}));
    test::equal(two->total, one->total, "pierceDroneValue does not touch them");
    const auto dear = price({p}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"droneValue", 2 * k("droneValue")}}}));
    test::ok(close(line(dear, ON_DRONES), 2 * line(one, ON_DRONES)), "droneValue does");
  }
  // And droneValue no longer moves the piercing shot.
  const auto before = price({shot(PIERCE())});
  const auto after =
      price({shot(PIERCE())}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"droneValue", 2 * k("droneValue")}}}));
  test::ok(close(line(after, ON_DRONES), line(before, ON_DRONES)), "a piercing shot's wave part is its own coefficient's");
}

// A shield priced for all its uses.

static base::Json guard(double seconds, double charges) {
  const base::JsonObject recharge{{"block", "rch.time"}, {"seconds", seconds}};
  const base::JsonObject shield{{"block", "def.shield"}, {"amount", 100}, {"seconds", 4}};
  return base::JsonObject{
      {"id", "g"},
      {"root", base::JsonObject{{"block", "act.active"},
                                {"charges", base::JsonObject{{"block", "act.charges"}, {"max", charges}, {"sources", base::JsonArray{recharge}}}},
                                {"do", base::JsonArray{base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{shield}}}}}}}};
}

static const std::string VALUE = "value";

CL_TEST("shieldUseShare: off it changes nothing; on, a shield on a short recharge is priced for the share of all its uses") {
  const auto off = price({guard(12)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", 0}}}));
  if (k("shieldUseShare") == 0) test::equal(price({guard(12)})->total, off->total, "shipped off: the price from before the term");
  const auto p = off->programs[0];
  // A 12 s recharge gives 5 uses a minute, of which g keeps 1.5 + 0.2 x 5 = 2.5 for fights.
  test::ok(close(p->usesPerMinute, 5) && close(p->g, k("fightsPerMinute") + k("fightShare") * 5));
  const auto all = price({guard(12)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", 1}}}));
  test::ok(close(line(all, VALUE), (line(off, VALUE) * 5) / p->g), "every use counts: the value line grows by uses over g");
  const auto half = price({guard(12)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", 0.5}}}));
  test::ok(close(line(half, VALUE), line(off, VALUE)), "a share that counts no more uses than a fight has leaves the price alone");
  // A shield on a long recharge is used once a fight anyway: nothing to add.
  const auto slow = [&](double share) {
    return line(price({guard(60)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", share}}})), VALUE);
  };
  test::ok(close(slow(1), slow(0)));
  // Splitting one shield into two halves on the same recharge costs the same with the term on.
  const double whole = price({guard(12)}, {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", 1}}}))->total;
  const double halves =
      price(base::Array<double>{0, 1}.map([&](double i) -> base::Json {
        const base::JsonObject recharge{{"block", "rch.time"}, {"seconds", 12}};
        const base::JsonObject shield{{"block", "def.shield"}, {"amount", 50}, {"seconds", 4}};
        return base::JsonObject{
            {"id", base::cat("h", i)},
            {"root", base::JsonObject{{"block", "act.active"},
                                      {"charges", base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{recharge}}}},
                                      {"do", base::JsonArray{base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{shield}}}}}}}};
      }),
            {}, base::make<PriceOptions>({.coefficients = base::Record<double>{{"shieldUseShare", 1}}}))
          ->total;
  test::ok(halves >= whole - 1, base::cat("two halves (", halves, ") are not cheaper than the whole (", whole, ")"));
}

}  // namespace cl::sim
