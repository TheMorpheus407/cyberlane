// Builds as the search sees them: a list of purchases in order (Programs and Augment levels) and the Augment
// cycle that follows. With the Credits of a match that order decides what a player owns when. This file makes
// random builds from the registered blocks, changes them (mutation), combines two of them (crossover) and
// describes them. All randomness comes from a seeded generator, so a search can be repeated exactly.
#include "league/search/genome.h"

#include "base/inexact.h"
#include "sim/math/hash.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"

namespace cl::league {
namespace {
struct Node;
struct StopsResult;
struct NumberSite;
}  // namespace
static base::Array<std::string> AUGMENTS();
static base::Array<std::string> PLAN_POOL();
template <class T>
static T pick(base::Ref<sim::Prng> rng, base::Array<T> list);
static bool chance(base::Ref<sim::Prng> rng, double p);
static base::Ref<StopsResult> stops(base::Ref<sim::Prng> rng);
static double num(base::Ref<sim::Prng> rng, double lo, double hi, double step = 0.1);
static double logNum(base::Ref<sim::Prng> rng, double lo, double hi, double step = 0.5);
static double clean(double v);
static base::Array<sim::BodyScaleKey> EXTRA_BODY_STATS();
static base::Json amount(base::Ref<sim::Prng> rng, double lo, double hi);
static base::Ref<Node> maybeScaleParam(base::Ref<sim::Prng> rng, base::Ref<Node> node, std::string param, double prob = 0.2);
static base::Ref<Node> damage(base::Ref<sim::Prng> rng, double scale);
static base::Ref<Node> hostileEffect(base::Ref<sim::Prng> rng, double scale);
static base::Cell<Focus> FOCUS();
static base::Ref<Node> drawback(base::Ref<sim::Prng> rng);
static void withExtras(base::Ref<sim::Prng> rng, base::Ref<Node> root);
static base::Ref<Node> fixDebuff(base::Ref<sim::Prng> rng, base::Ref<Node> n);
static base::Array<base::Ref<Node>> hostileEffects(base::Ref<sim::Prng> rng, double scale);
static base::Array<std::string> affects(base::Ref<sim::Prng> rng);
static base::Ref<Node> hostileDelivery(base::Ref<sim::Prng> rng, base::Array<base::Ref<Node>> effects);
static base::Ref<Node> zone(base::Ref<sim::Prng> rng);
static base::Ref<Node> helpful(base::Ref<sim::Prng> rng);
static base::Ref<Node> source(base::Ref<sim::Prng> rng);
static base::Ref<Node> charges(base::Ref<sim::Prng> rng);
static base::Null<base::Ref<Node>> cost(base::Ref<sim::Prng> rng);
static base::Ref<Node> activeRoot(base::Ref<sim::Prng> rng, base::Array<base::Ref<Node>> children);
static base::Ref<Node> conditionWrap(base::Ref<sim::Prng> rng, base::Ref<Node> effect);
template <class T>
static T clone(T v);
static base::Ref<Genome> renumber(base::Ref<Genome> g);
static base::Array<std::string> randomPlan(base::Ref<sim::Prng> rng);
static void numberSites(base::Json node, base::Array<base::Ref<NumberSite>> out);
static void effectLists(base::Json node, base::Array<base::JsonArray> out);
static void jitter(base::Ref<sim::Prng> rng, base::Ref<sim::ProgramDef> def);
static base::Ref<Genome> change(base::Ref<sim::Prng> rng, base::Ref<Genome> g);
static base::Array<std::string> SHOWN();
static std::string showValue(base::Json v);
static std::string describeNode(base::Json node);
namespace {
struct Node : base::Record<base::Json> {
  std::string block;
};
CL_FIELDS(Node, block);
}  // namespace
static base::Array<std::string> AUGMENTS() {
  static thread_local const base::Array<std::string> value = {
      "weapon",    "fireRate",       "attackRange", "projectileSpeed", "critChance", "lifesteal",   "kineticPen",    "techPen",
      "integrity", "integrityRegen", "plating",     "firewall",        "chassis",    "resilience",  "healPower",     "mobility",
      "vision",    "compute",        "bandwidth",   "bandwidthRegen",  "energy",     "energyRegen", "rechargeHaste",
  };
  return value;
}
/** Augments a random plan draws from, weighted towards core stats while keeping all 23 Augments reachable. */
static base::Array<std::string> PLAN_POOL() {
  static thread_local const base::Array<std::string> value = {
      "weapon",        "weapon",      "weapon",          "integrity",      "integrity",  "integrity",  "fireRate",       "fireRate",  "plating",
      "plating",       "compute",     "compute",         "compute",        "firewall",   "firewall",   "mobility",       "bandwidth", "chassis",
      "chassis",       "critChance",  "critChance",      "lifesteal",      "lifesteal",  "kineticPen", "techPen",        "healPower", "rechargeHaste",
      "rechargeHaste", "attackRange", "projectileSpeed", "integrityRegen", "resilience", "vision",     "bandwidthRegen", "energy",    "energyRegen",
  };
  return value;
}
constexpr double MAX_PROGRAMS = 4;
// ---- random helpers -------------------------------------------------------------------------------------------
template <class T>
static T pick(base::Ref<sim::Prng> rng, base::Array<T> list) {
  return list[rng->int_(list.length())];
}

static bool chance(base::Ref<sim::Prng> rng, double p) {
  return rng->next() < p;
}

namespace {
struct StopsResult {
  std::string stopsMove;
  std::string stopsShots;
};
CL_FIELDS(StopsResult, stopsMove, stopsShots);
}  // namespace
/** What a generated Wall or Enclosure stops: mostly the plain wall, and every other legal pair now and then. */
static base::Ref<StopsResult> stops(base::Ref<sim::Prng> rng) {
  const auto stopsMove = pick(rng, base::Array<std::string>{"all", "all", "all", "enemy", "none"});
  const auto stopsShots =
      stopsMove == "none" ? pick(rng, base::Array<std::string>{"all", "enemy"}) : pick(rng, base::Array<std::string>{"none", "none", "all", "enemy"});
  return base::make<StopsResult>({.stopsMove = stopsMove, .stopsShots = stopsShots});
}

/** A number between lo and hi, rounded to `step`. */
static double num(base::Ref<sim::Prng> rng, double lo, double hi, double step) {
  const auto v = lo + rng->next() * (hi - lo);
  return base::round(v / step) * step;
}

/** A number between lo and hi on a logarithmic scale (durations, recharge times). */
static double logNum(base::Ref<sim::Prng> rng, double lo, double hi, double step) {
  const auto v = lo * base::inexact::exp(rng->next() * base::inexact::log(hi / lo));
  return base::max(lo, base::round(v / step) * step);
}

static double clean(double v) {
  return base::round(v * 1000) / 1000;
}

// ---- random Programs ------------------------------------------------------------------------------------------

static base::Array<sim::BodyScaleKey> EXTRA_BODY_STATS() {
  static thread_local const auto value = sim::BODY_SCALE_KEYS().filter([&](sim::BodyScaleKey k) { return !sim::BODY_SCALE_MAP()[k]->classic; });
  return value;
}

static base::Json amount(base::Ref<sim::Prng> rng, double lo, double hi) {
  const auto flat = base::round(num(rng, lo, hi, 5));
  const auto r = rng->next();
  if (r < 0.4) return flat;
  if (r < 0.62) return base::Json(base::JsonObject{{"flat", base::round(flat * 0.7)}, {"compute", clean(num(rng, 0.2, 0.9))}});
  if (r < 0.78) return base::Json(base::JsonObject{{"flat", base::round(flat * 0.6)}, {"weaponPower", clean(num(rng, 0.3, 1.1))}});
  if (r < 0.86) return base::Json(base::JsonObject{{"flat", base::round(flat * 0.6)}, {"maxIntegrity", clean(num(rng, 0.03, 0.1, 0.01))}});
  // Sample universal stat scaling across all 18 added body stats (scaled relative to stat reference magnitude).
  const auto key = pick(rng, EXTRA_BODY_STATS());
  const auto s = sim::BODY_SCALE_MAP()[key];
  const auto coeff = base::min(s->amtCap, clean(base::max(s->dotStep, (num(rng, 0.15, 0.6, 0.05) * base::max(20, flat)) / base::max(0.5, s->ref))));
  return base::Json(base::JsonObject{{"flat", base::round(flat * 0.65)}, {base::str(key), coeff}});
}

/** Occasionally attaches a valid universal `scale` term onto a valued numeric parameter of `node`. */
static base::Ref<Node> maybeScaleParam(base::Ref<sim::Prng> rng, base::Ref<Node> node, std::string param, double prob) {
  if (!chance(rng, prob)) return node;
  const auto spec = sim::BLOCKS().get(node->block);
  const auto ps = spec ? spec->params.get(param) : base::none;
  if (!ps || !ps->is<sim::ParamSpecNumber>()) return node;
  const auto sk = pick(rng, sim::BODY_SCALE_KEYS());
  const auto maxC = sim::scaleCoeffMax(node->block, param, ps->as<sim::ParamSpecNumber>(), sk, base::toJson(node).asObject());
  const auto coeff = clean(base::min(maxC, base::max(0.001, (ps->as<sim::ParamSpecNumber>()->max - ps->as<sim::ParamSpecNumber>()->min) *
                                                                num(rng, 0.04, 0.18, 0.02) / base::max(0.5, sim::BODY_SCALE_MAP()[sk]->ref))));
  if (coeff <= 0 || coeff > maxC) return node;
  const auto scale = node->get("scale").orElse(base::JsonObject{}).asObject();
  const auto terms = scale.get(param).orElse(base::JsonObject{}).asObject().clone();
  terms.set(base::str(sk), coeff);
  scale.set(param, terms);
  node->set("scale", scale);
  return node;
}

static base::Ref<Node> damage(base::Ref<sim::Prng> rng, double scale) {
  const auto type = pick(rng, base::Array<std::string>{"tech", "tech", "kinetic", "override"});
  const base::Ref<Node> node = base::make<Node>({{{"amount", amount(rng, 30 * scale, 170 * scale)}, {"type", type}}, "dmg.direct"});
  if (chance(rng, 0.08)) {
    node->set("pctOf", pick(rng, base::Array<std::string>{"max", "current", "missing"}));
    node->set("pct", clean(num(rng, 0.03, 0.12, 0.01)));
  }
  return node;
}

/** One hostile effect. `scale` shrinks magnitudes for things that apply often (zones, on-hit Daemons). */
static base::Ref<Node> hostileEffect(base::Ref<sim::Prng> rng, double scale) {
  const auto r = rng->next();
  if (r < 0.34) return damage(rng, scale);
  if (r < 0.43)
    return maybeScaleParam(rng, base::make<Node>({{{"seconds", clean(base::max(0.2, num(rng, 0.4, 1.8) * base::min(1, scale * 1.5)))}}, "cc.stun"}),
                           "seconds");
  if (r < 0.49)
    return maybeScaleParam(rng, base::make<Node>({{{"seconds", clean(base::max(0.3, num(rng, 0.6, 2.5) * base::min(1, scale * 1.5)))}}, "cc.root"}),
                           "seconds");
  if (r < 0.57) {
    const auto node = base::make<Node>({{{"pct", clean(num(rng, 0.2, 0.6, 0.05))}, {"seconds", clean(num(rng, 0.8, 3))}}, "cc.slow"});
    return maybeScaleParam(rng, node, chance(rng, 0.5) ? "pct" : "seconds");
  }
  if (r < 0.61) return base::make<Node>({{{"distance", clean(num(rng, 2, 6, 0.5))}}, "cc.knockback"});
  if (r < 0.64) return base::make<Node>({{{"distance", clean(num(rng, 3, 9, 0.5))}}, "cc.pull"});
  if (r < 0.67) return base::make<Node>({{{"seconds", clean(base::max(0.2, num(rng, 0.4, 1.2) * base::min(1, scale * 1.5)))}}, "cc.airborne"});
  if (r < 0.72)
    return maybeScaleParam(
        rng,
        base::make<Node>(
            {{{"amount", amount(rng, 10 * base::max(0.5, scale), 35 * base::max(0.5, scale))}, {"seconds", clean(num(rng, 2, 5, 0.5))}}, "dmg.dot"}),
        "seconds", 0.35);
  if (r < 0.75)
    return base::make<Node>({{{"stat", pick(rng, base::Array<std::string>{"plating", "firewall", "weaponPower", "fireRate"})},
                              {"amount", 0},
                              {"seconds", clean(num(rng, 2, 5, 0.5))}},
                             "st.debuff"});
  if (r < 0.77) return base::make<Node>({{{"threshold", clean(num(rng, 0.08, 0.25, 0.01))}}, "dmg.execute"});
  if (r < 0.79) return base::make<Node>({{{"seconds", clean(num(rng, 2, 6, 0.5))}}, "vis.reveal"});
  if (r < 0.81) return base::make<Node>({{{"seconds", clean(base::max(0.5, num(rng, 1, 4, 0.5) * base::min(1, scale * 1.5)))}}, "cc.silence"});
  if (r < 0.83) return base::make<Node>({{{"pct", clean(num(rng, 0.15, 0.5, 0.05))}, {"seconds", clean(num(rng, 2, 5, 0.5))}}, "st.vulnerable"});
  // Wave 1-8 + interference hostile effects: hard/soft CC, heal cut, stat steal, echo mark, tether, banish, swap, forced attack, copy, neutral commandeer.
  const auto w = pick(rng, base::Array<std::string>{"cc.taunt", "cc.fear", "cc.charm", "cc.blind", "cc.disarm", "cc.sleep", "cc.suppress",
                                                    "cc.ground", "cc.tether", "cc.polymorph", "cc.banish", "cc.forced_attack", "st.heal_reduction",
                                                    "st.steal", "dmg.echo", "mob.swap", "frm.copy", "msc.neutral_interaction"});
  if (w == "cc.taunt" || w == "cc.suppress") return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 2, 0.25))}}, w});
  if (w == "cc.forced_attack")
    return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 2.5, 0.25))}, {"radius", clean(num(rng, 4, 10, 1))}}, "cc.forced_attack"});
  if (w == "cc.fear" || w == "cc.charm" || w == "cc.polymorph")
    return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 2, 0.25))}, {"slowPct", clean(num(rng, 0.15, 0.5, 0.05))}}, w});
  if (w == "cc.blind" || w == "cc.disarm" || w == "cc.sleep" || w == "cc.ground" || w == "cc.break")
    return base::make<Node>({{{"seconds", clean(num(rng, 1, 3.5, 0.5))}}, w});
  if (w == "cc.tether")
    return base::make<Node>({{{"to", "caster"},
                              {"seconds", clean(num(rng, 1, 2.5, 0.5))},
                              {"breakRange", clean(num(rng, 5, 9, 0.5))},
                              {"onHold", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "cc.root"}, {"seconds", 1}})}}},
                             "cc.tether"});
  if (w == "cc.banish") return base::make<Node>({{{"seconds", clean(num(rng, 1, 2.5, 0.5))}}, "cc.banish"});
  if (w == "st.heal_reduction")
    return base::make<Node>({{{"pct", clean(num(rng, 0.25, 0.6, 0.05))}, {"seconds", clean(num(rng, 2, 6, 0.5))}}, "st.heal_reduction"});
  if (w == "st.steal")
    return base::make<Node>({{{"stat", pick(rng, base::Array<std::string>{"weaponPower", "plating", "firewall"})},
                              {"pct", clean(num(rng, 0.05, 0.2, 0.05))},
                              {"flat", base::round(num(rng, 5, 25, 5))},
                              {"seconds", clean(num(rng, 3, 7, 1))}},
                             "st.steal"});
  if (w == "dmg.echo")
    return base::make<Node>({{{"seconds", clean(num(rng, 2, 4, 0.5))},
                              {"pct", clean(num(rng, 0.15, 0.45, 0.05))},
                              {"flat", base::round(num(rng, 20, 80, 10))},
                              {"type", pick(rng, base::Array<std::string>{"tech", "kinetic", "override"})}},
                             "dmg.echo"});
  if (w == "frm.copy")
    return base::make<Node>({{{"budget", base::round(num(rng, 300, 1800, 150))}, {"seconds", clean(num(rng, 6, 16, 2))}}, "frm.copy"});
  if (w == "msc.neutral_interaction") return base::make<Node>({{{"seconds", clean(num(rng, 4, 12, 2))}}, "msc.neutral_interaction"});
  return base::make<Node>({{}, "mob.swap"});
}

static base::Cell<Focus> FOCUS() {
  static thread_local const base::Cell<Focus> value(Focus::none);
  return value;
}

void setFocus(Focus focus) {
  FOCUS().set(focus);
}

/** One drawback the owner inflicts on itself when it casts. */
static base::Ref<Node> drawback(base::Ref<sim::Prng> rng) {
  const auto r = rng->next();
  if (r < 0.22) return base::make<Node>({{{"pct", clean(num(rng, 0.3, 0.8, 0.05))}, {"seconds", clean(num(rng, 1, 4, 0.5))}}, "cc.slow"});
  if (r < 0.44) return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 3, 0.5))}}, "cc.root"});
  if (r < 0.64) return base::make<Node>({{{"seconds", clean(num(rng, 1, 6, 0.5))}}, "cc.silence"});
  if (r < 0.82) return base::make<Node>({{{"pct", clean(num(rng, 0.2, 0.6, 0.05))}, {"seconds", clean(num(rng, 2, 6, 0.5))}}, "st.vulnerable"});
  if (r < 0.95) return base::make<Node>({{{"seconds", clean(num(rng, 3, 10, 0.5))}}, "vis.reveal"});
  return base::make<Node>({{{"seconds", clean(num(rng, 0.3, 1, 0.1))}}, "cc.stun"});
}

/** Adds the cost in Credits and the drawbacks a Program may carry (always, under the matching focus). */
static void withExtras(base::Ref<sim::Prng> rng, base::Ref<Node> root) {
  if (root->block != "act.active" && root->block != "act.channel") return;
  if (chance(rng, FOCUS().get() == Focus::credits ? 1 : 0.06)) {
    const auto c = root->get("cost").orElse(base::JsonObject{{"block", "res.cost"}}).asObject();
    const auto credits = base::round(num(rng, 10, 150, 5));
    c.set("credits", credits * (FOCUS().get() == Focus::credits && chance(rng, 0.25) ? 5 : 1));
    root->set("cost", c);
  }
  if (chance(rng, FOCUS().get() == Focus::drawbacks ? 1 : 0.08)) {
    const auto count = FOCUS().get() == Focus::drawbacks ? 1 + rng->int_(3) : 1;
    const base::Array<base::Ref<Node>> effects = base::Array<base::Ref<Node>>{};
    for (double i = 0; i < count; i++) {
      const auto d = drawback(rng);
      if (!effects.some([&](base::Ref<Node> e) { return e->block == d->block; })) effects.push(d);
    }
    const std::string slot = root->block == "act.active" ? "do" : "onStart";
    const auto list = root->get(slot).orElse(base::JsonArray{}).asArray().filter([&](base::Json n) { return n["block"] != "del.self"; });
    list.push(base::JsonObject{{"block", "del.self"}, {"effects", base::toJson(effects)}});
    root->set(slot, list);
  }
}

static base::Ref<Node> fixDebuff(base::Ref<sim::Prng> rng, base::Ref<Node> n) {
  if (n->block == "st.debuff")
    n->set("amount", n->get("stat").orElse(base::Json{}) == "fireRate" ? clean(num(rng, 0.2, 0.6)) : base::round(num(rng, 10, 40, 1)));
  return n;
}

static base::Array<base::Ref<Node>> hostileEffects(base::Ref<sim::Prng> rng, double scale) {
  const double first = 1 + (chance(rng, 0.55) ? 1 : 0);
  const double count = first + (chance(rng, 0.15) ? 1 : 0);
  const base::Array<base::Ref<Node>> out = base::Array<base::Ref<Node>>{};
  const base::Record<bool> seen;
  for (double i = 0; i < count; i++) {
    const auto e = fixDebuff(rng, hostileEffect(rng, scale));
    if (seen.get(e->block).orElse(false)) continue;
    seen.set(e->block, true);
    out.push(e);
  }
  return out;
}

static base::Array<std::string> affects(base::Ref<sim::Prng> rng) {
  const auto r = rng->next();
  if (r < 0.45) return base::Array<std::string>{"operative", "drone", "neutral"};
  if (r < 0.7) return base::Array<std::string>{"operative"};
  if (r < 0.9) return base::Array<std::string>{"operative", "drone", "neutral", "structure"};
  return base::Array<std::string>{"drone", "neutral", "structure"};
}

/** A hostile delivery around the given effects. */
static base::Ref<Node> hostileDelivery(base::Ref<sim::Prng> rng, base::Array<base::Ref<Node>> effects) {
  const auto r = rng->next();
  const auto a = affects(rng);
  if (r < 0.26) {
    const base::Ref<Node> node = base::make<Node>(
        {{{"range", clean(num(rng, 4, 12, 0.5))}, {"affects", base::toJson(a)}, {"effects", base::toJson(effects)}}, "del.target_enemy"});
    if (chance(rng, 0.15)) node->set("speed", base::round(num(rng, 14, 40, 1)));
    return node;
  }
  if (r < 0.52) {
    const base::Ref<Node> node = base::make<Node>({{{"range", clean(num(rng, 8, 20, 0.5))},
                                                    {"width", clean(num(rng, 0.6, 2.6))},
                                                    {"speed", base::round(num(rng, 12, 45, 1))},
                                                    {"affects", base::toJson(a)},
                                                    {"onHit", base::toJson(effects)}},
                                                   "del.line"});
    const auto h = rng->next();
    if (h < 0.24)
      node->set("hit", base::Json(base::JsonObject{{"block", "hit.pierce"}, {"max", 2 + rng->int_(6)}, {"falloff", clean(num(rng, 0.6, 1, 0.05))}}));
    else if (h < 0.3)
      node->set("hit", base::Json(base::JsonObject{{"block", "hit.return"}, {"max", 1 + rng->int_(4)}, {"factor", clean(num(rng, 0.4, 1, 0.1))}}));
    else if (h < 0.36)
      node->set("hit", base::Json(base::JsonObject{{"block", "hit.bounce"},
                                                   {"bounces", 1 + rng->int_(3)},
                                                   {"bounceRange", clean(num(rng, 3, 7, 0.5))},
                                                   {"falloff", clean(num(rng, 0.6, 0.95, 0.05))}}));
    else if (h < 0.42) {
      node->set("hit", base::Json(base::JsonObject{{"block", "hit.stick"}, {"delay", clean(num(rng, 0.5, 2.5, 0.5))}}));
      node->set("onEnd", base::Array<base::Json>{base::Json(
                             base::JsonObject{{"block", "del.nova"},
                                              {"radius", 2.5},
                                              {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                              {"block", "dmg.direct"}, {"amount", base::round(num(rng, 30, 90, 5))}})}}})});
    }
    return node;
  }
  if (r < 0.62)
    return base::make<Node>({{{"range", clean(num(rng, 6, 14, 0.5))},
                              {"radius", clean(num(rng, 1.5, 4.5))},
                              {"delay", chance(rng, 0.3) ? 0 : clean(num(rng, 0.2, 1))},
                              {"affects", base::toJson(a)},
                              {"effects", base::toJson(effects)}},
                             "del.circle"});
  if (r < 0.71)
    return base::make<Node>(
        {{{"radius", clean(num(rng, 2.5, 6.5, 0.5))}, {"affects", base::toJson(a)}, {"effects", base::toJson(effects)}}, "del.nova"});
  if (r < 0.78)
    return base::make<Node>({{{"range", clean(num(rng, 4, 9, 0.5))},
                              {"angle", 10 * (3 + rng->int_(10))},
                              {"affects", base::toJson(a)},
                              {"effects", base::toJson(effects)}},
                             "del.cone"});
  if (r < 0.84)
    return base::make<Node>({{{"range", clean(num(rng, 5, 12, 0.5))},
                              {"width", clean(num(rng, 1, 4, 0.5))},
                              {"affects", base::toJson(a)},
                              {"effects", base::toJson(effects)}},
                             "del.line_area"});
  if (r < 0.89) return base::make<Node>({{{"count", 1 + rng->int_(3)}, {"window", 5}, {"onHit", base::toJson(effects)}}, "del.attack"});
  if (r < 0.92)
    return base::make<Node>({{{"range", clean(num(rng, 5, 11, 0.5))},
                              {"radius", clean(num(rng, 2.5, 4.5, 0.5))},
                              {"seconds", clean(num(rng, 1.5, 3, 0.5))},
                              {"alliesFrozen", false}},
                             "cc.time_stop"});
  if (r < 0.95)
    return base::make<Node>({{{"range", clean(num(rng, 4, 9, 0.5))},
                              {"attackRange", clean(num(rng, 5, 9, 0.5))},
                              {"integrity", base::round(num(rng, 160, 400, 20))},
                              {"amount", amount(rng, 18, 55)},
                              {"aps", clean(num(rng, 0.8, 1.6, 0.2))},
                              {"seconds", clean(num(rng, 8, 20, 2))},
                              {"maxActive", 1 + rng->int_(2)}},
                             "wld.turret"});
  if (r < 0.97) {
    const auto node = base::make<Node>({{{"range", clean(num(rng, 5, 11, 0.5))},
                                         {"width", clean(num(rng, 3, 6, 0.5))},
                                         {"seconds", clean(num(rng, 2, 5, 0.5))},
                                         {"integrity", base::round(num(rng, 200, 500, 50))}},
                                        "wld.wall"});
    node->assign(base::toJson(stops(rng)).asObject());
    return node;
  }
  if (r < 0.985) {
    const auto node = base::make<Node>({{{"range", clean(num(rng, 4, 10, 0.5))},
                                         {"radius", clean(num(rng, 2.5, 4.5, 0.5))},
                                         {"seconds", clean(num(rng, 2, 4, 0.5))},
                                         {"integrity", base::round(num(rng, 200, 500, 50))}},
                                        "wld.enclosure"});
    node->assign(base::toJson(stops(rng)).asObject());
    return node;
  }
  return base::make<Node>({{{"range", clean(num(rng, 6, 12, 0.5))},
                            {"radius", clean(num(rng, 1.5, 3))},
                            {"affects", base::toJson(a)},
                            {"atPoint", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "wld.trap"},
                                                                                            {"range", 0},
                                                                                            {"radius", clean(num(rng, 1, 2.5, 0.5))},
                                                                                            {"revealRange", chance(rng, 0.5) ? 3 : 0},
                                                                                            {"affects", base::Array<base::Json>{"operative"}},
                                                                                            {"onTrigger", base::toJson(effects)}})}}},
                           "del.circle"});
}

static base::Ref<Node> zone(base::Ref<sim::Prng> rng) {
  const auto interval = pick(rng, base::Array<double>{0.5, 0.5, 1});
  const base::Ref<Node> z = base::make<Node>({{{"radius", clean(num(rng, 2, 5, 0.5))},
                                               {"seconds", clean(num(rng, 2, 6, 0.5))},
                                               {"interval", interval},
                                               {"affects", base::toJson(affects(rng))},
                                               {"effects", base::Array<base::Json>{}}},
                                              "wld.zone"});
  const base::Array<base::Ref<Node>> effects = base::Array<base::Ref<Node>>{base::make<Node>({{{"amount", amount(rng, 6, 30)}}, "dmg.direct"})};
  if (chance(rng, 0.5))
    effects.push(base::make<Node>({{{"pct", clean(num(rng, 0.2, 0.5, 0.05))}, {"seconds", clean(interval + 0.25)}}, "cc.slow"}));
  else if (chance(rng, 0.15))
    effects.push(base::make<Node>({{{"seconds", 0.3}}, "cc.root"}));
  z->set("effects", base::toJson(effects));
  if (chance(rng, 0.2)) {
    z->set("follow", true);
    return z;
  }
  return base::make<Node>({{{"range", clean(num(rng, 7, 13, 0.5))},
                            {"radius", z->get("radius").orElse(base::Json{})},
                            {"delay", chance(rng, 0.5) ? 0 : clean(num(rng, 0.2, 0.8))},
                            {"affects", z->get("affects").orElse(base::Json{})},
                            {"atPoint", base::Array<base::Json>{base::toJson(z)}}},
                           "del.circle"});
}

/** Something helpful on the owner (includes Wave 1-8 defences, visibility, summons, mobility, stances, boosts). */
static base::Ref<Node> helpful(base::Ref<sim::Prng> rng) {
  const auto r = rng->next();
  if (r < 0.18)
    return base::make<Node>({{{"amount", chance(rng, 0.5) ? base::round(num(rng, 60, 260, 5))
                                                          : base::Json(base::JsonObject{{"flat", base::round(num(rng, 40, 140, 5))},
                                                                                        {"maxIntegrity", clean(num(rng, 0.05, 0.15, 0.01))}})},
                              {"seconds", clean(num(rng, 2, 5, 0.5))}},
                             "def.shield"});
  if (r < 0.32)
    return base::make<Node>({{{"amount", chance(rng, 0.5) ? base::round(num(rng, 60, 260, 5))
                                                          : base::Json(base::JsonObject{{"flat", base::round(num(rng, 40, 140, 5))},
                                                                                        {"maxIntegrity", clean(num(rng, 0.05, 0.15, 0.01))}})},
                              {"seconds", chance(rng, 0.5) ? 0 : clean(num(rng, 2, 5, 0.5))}},
                             "def.heal"});
  if (r < 0.44) {
    const auto stat = pick(rng, base::Array<std::string>{"weaponPower", "fireRate", "fireRate", "plating", "firewall", "regen"});
    const auto amountOf = stat == "fireRate" ? clean(num(rng, 0.2, 0.9))
                          : stat == "regen"  ? base::round(num(rng, 5, 25, 1))
                                             : base::round(num(rng, 10, 50, 1));
    return base::make<Node>({{{"stat", stat}, {"amount", amountOf}, {"seconds", clean(num(rng, 3, 8, 0.5))}}, "st.buff"});
  }
  if (r < 0.51) return base::make<Node>({{{"pct", clean(num(rng, 0.2, 0.7, 0.05))}, {"seconds", clean(num(rng, 2, 5, 0.5))}}, "mob.haste"});
  if (r < 0.58)
    return base::make<Node>(
        {{{"distance", clean(num(rng, 4, 10, 0.5))}, {"speed", base::round(num(rng, 25, 45, 1))}, {"toward", chance(rng, 0.8) ? "aim" : "away"}},
         "mob.dash"});
  if (r < 0.62) return base::make<Node>({{{"distance", clean(num(rng, 4, 9, 0.5))}}, "mob.blink"});
  if (r < 0.66) return base::make<Node>({{{"distance", clean(num(rng, 4, 9, 0.5))}}, "mob.leap"});
  const auto w = pick(rng, base::Array<std::string>{"def.damage_reduction",
                                                    "def.invulnerable",
                                                    "def.stasis",
                                                    "def.untargetable",
                                                    "def.health_floor",
                                                    "def.spell_shield",
                                                    "def.cleanse",
                                                    "def.evasion",
                                                    "def.projectile_block",
                                                    "def.revive",
                                                    "def.rewind",
                                                    "def.lifesteal",
                                                    "vis.stealth",
                                                    "vis.camouflage",
                                                    "vis.true_sight",
                                                    "vis.disguise",
                                                    "vis.remote_view",
                                                    "wld.pet",
                                                    "wld.clone",
                                                    "wld.decoy",
                                                    "wld.smoke",
                                                    "wld.pickup",
                                                    "ter.brush",
                                                    "mob.grapple",
                                                    "mob.return",
                                                    "mob.terrain_pass",
                                                    "mob.portal",
                                                    "frm.stance",
                                                    "st.boost",
                                                    "cd.reset"});
  if (w == "def.damage_reduction")
    return base::make<Node>(
        {{{"pct", clean(num(rng, 0.15, 0.55, 0.05))}, {"flat", base::round(num(rng, 0, 50, 10))}, {"seconds", clean(num(rng, 2, 6, 0.5))}},
         "def.damage_reduction"});
  if (w == "def.invulnerable") return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 1.5, 0.25))}}, "def.invulnerable"});
  if (w == "def.stasis") return base::make<Node>({{{"seconds", clean(num(rng, 1, 2.5, 0.5))}}, "def.stasis"});
  if (w == "def.untargetable") return base::make<Node>({{{"seconds", clean(num(rng, 0.5, 1.5, 0.25))}}, "def.untargetable"});
  if (w == "def.health_floor")
    return base::make<Node>({{{"minPct", clean(num(rng, 0.05, 0.2, 0.05))}, {"seconds", clean(num(rng, 1.5, 4, 0.5))}}, "def.health_floor"});
  if (w == "def.spell_shield") return base::make<Node>({{{"charges", 1 + rng->int_(2)}, {"seconds", clean(num(rng, 2, 6, 1))}}, "def.spell_shield"});
  if (w == "def.cleanse")
    return base::make<Node>(
        {{{"scope", pick(rng, base::Array<std::string>{"cc", "all"})}, {"immuneSeconds", clean(num(rng, 0, 1.5, 0.5))}}, "def.cleanse"});
  if (w == "def.evasion") return base::make<Node>({{{"seconds", clean(num(rng, 1, 3, 0.5))}, {"hits", 1 + rng->int_(4)}}, "def.evasion"});
  if (w == "def.projectile_block")
    return base::make<Node>({{{"range", clean(num(rng, 2, 6, 1))},
                              {"radius", clean(num(rng, 2, 4, 0.5))},
                              {"seconds", clean(num(rng, 1.5, 4, 0.5))},
                              {"integrity", base::round(num(rng, 200, 600, 100))},
                              {"follow", false}},
                             "def.projectile_block"});
  if (w == "def.revive")
    return base::make<Node>({{{"seconds", clean(num(rng, 4, 8, 1))}, {"delay", 2}, {"hpPct", clean(num(rng, 0.35, 0.65, 0.05))}}, "def.revive"});
  if (w == "def.rewind") return base::make<Node>({{{"seconds", clean(num(rng, 1.5, 4, 0.5))}, {"keepHigherHp", chance(rng, 0.5)}}, "def.rewind"});
  if (w == "def.lifesteal")
    return base::make<Node>({{{"pct", clean(num(rng, 0.1, 0.35, 0.05))},
                              {"sources", base::Array<base::Json>{"basicAttack", "program"}},
                              {"seconds", clean(num(rng, 3, 8, 1))}},
                             "def.lifesteal"});
  if (w == "vis.stealth") return base::make<Node>({{{"seconds", clean(num(rng, 1, 2.5, 0.5))}}, "vis.stealth"});
  if (w == "vis.camouflage")
    return base::make<Node>({{{"seconds", clean(num(rng, 4, 10, 2))}, {"detectRadius", clean(num(rng, 4, 8, 1))}}, "vis.camouflage"});
  if (w == "vis.true_sight")
    return base::make<Node>({{{"radius", clean(num(rng, 6, 14, 2))}, {"seconds", clean(num(rng, 3, 8, 1))}}, "vis.true_sight"});
  if (w == "vis.disguise")
    return base::make<Node>(
        {{{"as", pick(rng, base::Array<std::string>{"melee", "ranged", "siege"})}, {"seconds", clean(num(rng, 4, 10, 2))}}, "vis.disguise"});
  if (w == "vis.remote_view")
    return base::make<Node>({{{"range", clean(num(rng, 6, 14, 2))},
                              {"vision", clean(num(rng, 6, 12, 2))},
                              {"seconds", clean(num(rng, 10, 24, 4))},
                              {"integrity", 150},
                              {"maxActive", 2}},
                             "vis.remote_view"});
  if (w == "wld.pet")
    return base::make<Node>({{{"integrity", base::round(num(rng, 200, 500, 50))},
                              {"moveSpeed", clean(num(rng, 4, 6, 0.5))},
                              {"attackRange", clean(num(rng, 2, 5, 0.5))},
                              {"amount", amount(rng, 15, 45)},
                              {"aps", clean(num(rng, 0.8, 1.4, 0.2))},
                              {"seconds", clean(num(rng, 8, 16, 2))},
                              {"maxActive", 1}},
                             "wld.pet"});
  if (w == "wld.clone")
    return base::make<Node>({{{"damageShare", clean(num(rng, 0.2, 0.5, 0.05))},
                              {"damageTakenMul", 2},
                              {"integrity", base::round(num(rng, 250, 600, 50))},
                              {"seconds", clean(num(rng, 5, 12, 1))}},
                             "wld.clone"});
  if (w == "wld.decoy")
    return base::make<Node>(
        {{{"distance", clean(num(rng, 4, 10, 1))}, {"seconds", clean(num(rng, 3, 7, 1))}, {"integrity", base::round(num(rng, 150, 400, 50))}},
         "wld.decoy"});
  if (w == "wld.smoke")
    return base::make<Node>(
        {{{"range", clean(num(rng, 4, 10, 1))}, {"radius", clean(num(rng, 2.5, 4.5, 0.5))}, {"seconds", clean(num(rng, 3, 6, 1))}}, "wld.smoke"});
  if (w == "wld.pickup")
    return base::make<Node>({{{"range", clean(num(rng, 2, 8, 1))},
                              {"radius", 1.5},
                              {"seconds", 10},
                              {"who", "ally"},
                              {"onPickup", base::Array<base::Json>{base::Json(base::JsonObject{
                                               {"block", "def.heal"}, {"amount", base::round(num(rng, 60, 160, 10))}, {"seconds", 0}})}}},
                             "wld.pickup"});
  if (w == "ter.brush")
    return base::make<Node>(
        {{{"range", clean(num(rng, 4, 10, 1))}, {"radius", clean(num(rng, 2, 3.5, 0.5))}, {"seconds", 20}, {"maxActive", 2}}, "ter.brush"});
  if (w == "mob.grapple")
    return base::make<Node>(
        {{{"range", clean(num(rng, 6, 12, 1))},
          {"width", 0.7},
          {"speed", 30},
          {"pullSpeed", 28},
          {"terrain", true},
          {"onHit", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "dmg.direct"}, {"amount", base::round(num(rng, 30, 80, 10))}})}}},
         "mob.grapple"});
  if (w == "mob.return") return base::make<Node>({{{"seconds", clean(num(rng, 2, 5, 0.5))}, {"auto", false}}, "mob.return"});
  if (w == "mob.terrain_pass") return base::make<Node>({{{"seconds", clean(num(rng, 2, 5, 1))}}, "mob.terrain_pass"});
  if (w == "mob.portal")
    return base::make<Node>(
        {{{"range", clean(num(rng, 6, 12, 1))}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", false}}, "mob.portal"});
  if (w == "frm.stance") {
    const auto stats = base::Array<std::string>{"weaponPower", "plating", "firewall"};
    const auto gainStat = pick(rng, stats);
    const auto tradeStat = pick(rng, stats.filter([&](std::string s) { return s != gainStat; }));
    return base::make<Node>({{{"gainStat", gainStat},
                              {"gainAmount", base::round(num(rng, 20, 60, 10))},
                              {"tradeStat", tradeStat},
                              {"tradeAmount", base::round(num(rng, 10, 40, 10))},
                              {"seconds", clean(num(rng, 4, 10, 1))}},
                             "frm.stance"});
  }
  if (w == "st.boost")
    return base::make<Node>({{{"stat", pick(rng, base::Array<std::string>{"resourceRegen", "recharge"})},
                              {"amount", clean(num(rng, 0.2, 0.8, 0.1))},
                              {"seconds", clean(num(rng, 4, 10, 1))}},
                             "st.boost"});
  return base::make<Node>({{{"charges", 1}}, "cd.reset"});
}

static base::Ref<Node> source(base::Ref<sim::Prng> rng) {
  const auto r = rng->next();
  if (r < 0.3)
    return base::make<Node>(
        {{{"count", 2 + rng->int_(7)},
          {"classes", chance(rng, 0.5) ? base::Array<base::Json>{"enemyOperative"} : base::Array<base::Json>{"enemyOperative", "enemyDrone"}},
          {"with", pick(rng, base::Array<std::string>{"any", "attack", "any"})}},
         "rch.hit"});
  if (r < 0.52) return base::make<Node>({{{"count", 1 + rng->int_(4)}, {"classes", base::Array<base::Json>{"enemyDrone"}}}, "rch.last_hit"});
  if (r < 0.7) return base::make<Node>({{{"metres", base::round(num(rng, 30, 160, 5))}}, "rch.distance"});
  if (r < 0.84)
    return base::make<Node>(
        {{{"amount", base::round(num(rng, 100, 500, 10))},
          {"classes", chance(rng, 0.5) ? base::Array<base::Json>{"enemyOperative"} : base::Array<base::Json>{"enemyOperative", "enemyDrone"}}},
         "rch.damage_taken"});
  if (r < 0.92) return base::make<Node>({{{"count", 1}}, "rch.takedown"});
  return base::make<Node>({{{"seconds", clean(num(rng, 3, 15, 0.5))}}, "rch.still"});
}

static base::Ref<Node> charges(base::Ref<sim::Prng> rng) {
  const auto max = pick(rng, base::Array<double>{1, 1, 1, 1, 2, 2, 3});
  const base::Ref<Node> time = base::make<Node>({{{"seconds", logNum(rng, 4, 50)}}, "rch.time"});
  const auto r = rng->next();
  if (r < 0.62) return base::make<Node>({{{"max", max}, {"sources", base::Array<base::Json>{base::toJson(time)}}}, "act.charges"});
  if (r < 0.85) return base::make<Node>({{{"max", max}, {"sources", base::Array<base::Json>{base::toJson(source(rng))}}}, "act.charges"});
  return base::make<Node>({{{"max", max},
                            {"sources", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "rch.time"}, {"seconds", logNum(rng, 15, 90)}}),
                                                                base::toJson(source(rng))}}},
                           "act.charges"});
}

static base::Null<base::Ref<Node>> cost(base::Ref<sim::Prng> rng) {
  const auto r = rng->next();
  if (r < 0.3) return base::none;
  if (r < 0.78) return base::make<Node>({{{"bandwidth", base::round(num(rng, 15, 75, 5))}}, "res.cost"});
  if (r < 0.96) return base::make<Node>({{{"energy", base::round(num(rng, 15, 60, 5))}}, "res.cost"});
  return base::make<Node>({{{"integrity", base::round(num(rng, 20, 80, 5))}}, "res.cost"});
}

static base::Ref<Node> activeRoot(base::Ref<sim::Prng> rng, base::Array<base::Ref<Node>> children) {
  const base::Ref<Node> root = base::make<Node>({{{"charges", base::toJson(charges(rng))}, {"do", base::toJson(children)}}, "act.active"});
  const auto c = cost(rng);
  if (c) root->set("cost", base::toJson(*c));
  if (chance(rng, 0.3)) root->set("castTime", clean(num(rng, 0.1, 0.7)));
  return root;
}

static base::Ref<Node> conditionWrap(base::Ref<sim::Prng> rng, base::Ref<Node> effect) {
  const auto c = pick(rng, base::Array<std::string>{"cnd.hp", "cnd.target_status", "cnd.facing", "cnd.isolation", "cnd.line_of_sight", "cnd.distance",
                                                    "cnd.terrain"});
  const base::Ref<Node> fallback = base::make<Node>({{{"amount", 30}}, "dmg.direct"});
  if (c == "cnd.hp")
    return base::make<Node>({{{"below", clean(num(rng, 0.25, 0.5, 0.05))},
                              {"then", base::Array<base::Json>{base::toJson(effect)}},
                              {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                             "cnd.hp"});
  if (c == "cnd.target_status")
    return base::make<Node>({{{"status", pick(rng, base::Array<std::string>{"cc", "slow", "dot", "any_debuff"})},
                              {"then", base::Array<base::Json>{base::toJson(effect)}},
                              {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                             "cnd.target_status"});
  if (c == "cnd.facing")
    return base::make<Node>({{{"relation", pick(rng, base::Array<std::string>{"behind", "front", "facing_caster"})},
                              {"then", base::Array<base::Json>{base::toJson(effect)}},
                              {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                             "cnd.facing"});
  if (c == "cnd.isolation")
    return base::make<Node>({{{"radius", clean(num(rng, 3, 7, 0.5))},
                              {"then", base::Array<base::Json>{base::toJson(effect)}},
                              {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                             "cnd.isolation"});
  if (c == "cnd.line_of_sight")
    return base::make<Node>(
        {{{"from", "caster"}, {"then", base::Array<base::Json>{base::toJson(effect)}}, {"else", base::Array<base::Json>{base::toJson(fallback)}}},
         "cnd.line_of_sight"});
  if (c == "cnd.distance")
    return base::make<Node>({{{"from", "caster"},
                              {"above", clean(num(rng, 4, 8, 0.5))},
                              {"then", base::Array<base::Json>{base::toJson(effect)}},
                              {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                             "cnd.distance"});
  return base::make<Node>({{{"who", "target"},
                            {"near", pick(rng, base::Array<std::string>{"wall", "cover"})},
                            {"radius", 1.5},
                            {"then", base::Array<base::Json>{base::toJson(effect)}},
                            {"else", base::Array<base::Json>{base::toJson(fallback)}}},
                           "cnd.terrain"});
}

/** One random Program of the kinds the generic tactic can play. */
base::Ref<sim::ProgramDef> randomProgram(base::Ref<sim::Prng> rng, std::string id) {
  const auto r = rng->next();
  base::Ref<Node> root;
  double proc = 0;
  if (r < 0.44) {
    // A strike: a hostile delivery with effects; now and then wrapped in a condition or paired with a self part.
    auto effects = hostileEffects(rng, 1);
    if (chance(rng, 0.14) && effects[0]->block == "dmg.direct")
      effects = base::Array<base::Ref<Node>>{conditionWrap(rng, effects[0])}.concat(effects.slice(1));
    const base::Array<base::Ref<Node>> children = base::Array<base::Ref<Node>>{hostileDelivery(rng, effects)};
    const auto extra = rng->next();
    if (extra < 0.08)
      children.push(helpful(rng));
    else if (extra < 0.12)
      children.push(base::make<Node>(
          {{{"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                            {"block", "cc.slow"}, {"pct", clean(num(rng, 0.2, 0.5, 0.05))}, {"seconds", clean(num(rng, 1, 2.5, 0.5))}})}}},
           "del.self"}));
    else if (extra < 0.15)
      children.push(base::make<Node>({{{"scope", "others"}, {"seconds", base::round(num(rng, 1, 5, 1))}}, "cd.reduce"}));
    root = activeRoot(rng, children);
    if (chance(rng, 0.3)) proc = pick(rng, base::Array<double>{0.25, 0.5, 1});
  } else if (r < 0.64) {
    const base::Array<base::Ref<Node>> children = base::Array<base::Ref<Node>>{helpful(rng)};
    if (chance(rng, 0.2)) children.push(helpful(rng));
    root = activeRoot(rng, children.filter([&](base::Ref<Node> c, double i) {
      return children.findIndex([&](base::Ref<Node> o) { return o->block == c->block; }) == i;
    }));
    root->del("castTime");
  } else if (r < 0.8) {
    // A triggered Daemon: on-attack-hit (including split/chain) or Wave 1-8 triggers.
    const auto tKind = rng->next();
    if (tKind < 0.52) {
      const auto every = pick(rng, base::Array<double>{1, 1, 2, 3, 3, 4});
      const base::Array<base::Ref<Node>> eff = base::Array<base::Ref<Node>>{};
      const auto k = rng->next();
      if (k < 0.38)
        eff.push(base::make<Node>(
            {{{"amount", amount(rng, 6 * every, 22 * every)}, {"type", pick(rng, base::Array<std::string>{"tech", "kinetic", "override"})}},
             "dmg.direct"}));
      else if (k < 0.5)
        eff.push(base::make<Node>({{{"type", "override"}, {"pctOf", "max"}, {"pct", clean(num(rng, 0.01, 0.025, 0.005) * every)}}, "dmg.direct"}));
      else if (k < 0.62)
        eff.push(base::make<Node>({{{"pct", clean(num(rng, 0.15, 0.4, 0.05))}, {"seconds", clean(num(rng, 0.8, 2))}}, "cc.slow"}));
      else if (k < 0.72)
        eff.push(base::make<Node>({{{"amount", base::round(num(rng, 8, 25, 1))}, {"seconds", clean(num(rng, 2, 4, 0.5))}}, "dmg.dot"}));
      else if (k < 0.82)
        eff.push(base::make<Node>({{{"count", 1 + rng->int_(2)},
                                    {"spread", clean(num(rng, 3, 7, 0.5))},
                                    {"share", clean(num(rng, 0.3, 0.6, 0.05))},
                                    {"speed", 30},
                                    {"effects", base::Array<base::Json>{base::Json(
                                                    base::JsonObject{{"block", "dmg.direct"}, {"amount", base::round(num(rng, 8, 24, 2))}})}}},
                                   "del.split"}));
      else if (k < 0.91)
        eff.push(base::make<Node>({{{"jumps", 2 + rng->int_(3)},
                                    {"jumpRange", clean(num(rng, 4, 8, 0.5))},
                                    {"falloff", 0.85},
                                    {"effects", base::Array<base::Json>{base::Json(
                                                    base::JsonObject{{"block", "dmg.direct"}, {"amount", base::round(num(rng, 20, 60, 5))}})}}},
                                   "del.chain"}));
      else
        eff.push(base::make<Node>(
            {{{"key", "mark"},
              {"add", 1},
              {"threshold", 3 + rng->int_(3)},
              {"seconds", 5},
              {"onThreshold",
               base::Array<base::Json>{chance(rng, 0.5)
                                           ? base::Json(base::JsonObject{{"block", "dmg.direct"}, {"amount", base::round(num(rng, 60, 160, 5))}})
                                           : base::Json(base::JsonObject{{"block", "cc.stun"}, {"seconds", clean(num(rng, 0.5, 1.2))}})}}},
             "stk.stack"}));
      const base::Ref<Node> trigger =
          base::make<Node>({{{"every", every},
                             {"affects", chance(rng, 0.25)  ? base::Array<base::Json>{"operative", "drone", "neutral", "structure"}
                                         : chance(rng, 0.4) ? base::Array<base::Json>{"operative"}
                                                            : base::Array<base::Json>{"operative", "drone", "neutral"}},
                             {"effects", base::toJson(eff)}},
                            "trg.on_attack_hit"});
      root = base::make<Node>({{{"trigger", base::toJson(trigger)}}, "act.passive"});
    } else if (tKind < 0.62) {
      root =
          base::make<Node>({{{"trigger",
                              base::Json(base::JsonObject{
                                  {"block", "trg.periodic"},
                                  {"seconds", clean(num(rng, 4, 14, 1))},
                                  {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                  {"block", "del.self"},
                                                  {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                  {"block", "st.buff"},
                                                                  {"stat", pick(rng, base::Array<std::string>{"weaponPower", "plating", "firewall"})},
                                                                  {"amount", base::round(num(rng, 15, 60, 5))},
                                                                  {"seconds", clean(num(rng, 3, 10, 1))}})}}})}}})}},
                            "act.passive"});
    } else if (tKind < 0.7) {
      root = base::make<Node>(
          {{{"trigger",
             base::Json(base::JsonObject{
                 {"block", "trg.on_cast"},
                 {"every", 1 + rng->int_(2)},
                 {"effects",
                  base::Array<base::Json>{base::Json(base::JsonObject{
                      {"block", "del.self"},
                      {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                      {"block", "def.shield"}, {"amount", base::round(num(rng, 40, 120, 10))}, {"seconds", 2.5}})}}})}}})}},
           "act.passive"});
    } else if (tKind < 0.77) {
      root = base::make<Node>(
          {{{"trigger", base::Json(base::JsonObject{{"block", "trg.on_program_hit"},
                                                    {"every", 1 + rng->int_(2)},
                                                    {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                    {"block", "dmg.direct"}, {"amount", base::round(num(rng, 15, 50, 5))}})}}})}},
           "act.passive"});
    } else if (tKind < 0.84) {
      root = base::make<Node>(
          {{{"trigger", base::Json(base::JsonObject{{"block", "trg.on_damage_taken"},
                                                    {"sources", base::Array<base::Json>{"basicAttack", "program"}},
                                                    {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                    {"block", "dmg.direct"}, {"amount", base::round(num(rng, 10, 40, 5))}})}}})}},
           "act.passive"});
    } else if (tKind < 0.9) {
      root = base::make<Node>(
          {{{"trigger",
             base::Json(base::JsonObject{
                 {"block", "trg.on_kill"},
                 {"on", pick(rng, base::Array<std::string>{"kill", "takedown", "last_hit"})},
                 {"at", "self"},
                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                 {"block", "del.self"},
                                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                 {"block", "def.heal"}, {"amount", base::round(num(rng, 40, 140, 10))}, {"seconds", 0}})}}})}}})}},
           "act.passive"});
    } else if (tKind < 0.94) {
      root = base::make<Node>(
          {{{"trigger", base::Json(base::JsonObject{
                            {"block", "trg.on_death"},
                            {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                            {"block", "del.nova"},
                                            {"radius", 4},
                                            {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                            {"block", "dmg.direct"}, {"amount", base::round(num(rng, 80, 220, 10))}})}}})}}})}},
           "act.passive"});
    } else if (tKind < 0.97) {
      root = base::make<Node>(
          {{{"charges", base::Json(base::JsonObject{
                            {"block", "act.charges"},
                            {"max", 1},
                            {"sources", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "rch.time"}, {"seconds", 25}})}}})},
            {"trigger",
             base::Json(base::JsonObject{
                 {"block", "trg.low_health"},
                 {"below", 0.3},
                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                 {"block", "del.self"},
                                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                 {"block", "def.shield"}, {"amount", base::round(num(rng, 120, 300, 10))}, {"seconds", 4}})}}})}}})}},
           "act.passive"});
    } else {
      root = base::make<Node>(
          {{{"trigger", base::Json(base::JsonObject{{"block", "trg.chance"},
                                                    {"on", pick(rng, base::Array<std::string>{"attack", "program_hit"})},
                                                    {"pct", clean(num(rng, 0.15, 0.4, 0.05))},
                                                    {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                    {"block", "dmg.direct"}, {"amount", base::round(num(rng, 25, 75, 5))}})}}})}},
           "act.passive"});
    }
  } else if (r < 0.86) {
    // Always on: a stat, lifesteal, or an aura.
    const auto sk = rng->next();
    if (sk < 0.45) {
      const auto stat = pick(rng, base::Array<std::string>{"weaponPower", "fireRate", "plating", "firewall", "regen"});
      const auto amountOf = stat == "fireRate" ? clean(num(rng, 0.1, 0.4))
                            : stat == "regen"  ? base::round(num(rng, 2, 10, 1))
                                               : base::round(num(rng, 8, 40, 1));
      root = base::make<Node>(
          {{{"standing", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "st.buff"}, {"stat", stat}, {"amount", amountOf}})}}},
           "act.passive"});
    } else if (sk < 0.65) {
      root = base::make<Node>({{{"standing", base::Array<base::Json>{base::Json(base::JsonObject{
                                                 {"block", "del.self"},
                                                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                 {"block", "def.lifesteal"},
                                                                 {"pct", clean(num(rng, 0.08, 0.25, 0.02))},
                                                                 {"sources", base::Array<base::Json>{"basicAttack", "program"}}})}}})}}},
                               "act.passive"});
    } else {
      root = base::make<Node>({{{"standing", base::Array<base::Json>{base::Json(base::JsonObject{
                                                 {"block", "wld.zone"},
                                                 {"radius", clean(num(rng, 2.5, 5, 0.5))},
                                                 {"interval", 1},
                                                 {"follow", true},
                                                 {"affects", base::toJson(affects(rng))},
                                                 {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                 {"block", "dmg.direct"}, {"amount", base::round(num(rng, 4, 16, 1))}})}}})}}},
                               "act.passive"});
    }
  } else if (r < 0.94) {
    root = activeRoot(rng, base::Array<base::Ref<Node>>{zone(rng)});
  } else if (r < 0.97) {
    // A channel that strikes on every tick.
    root =
        base::make<Node>({{{"seconds", clean(num(rng, 1.5, 3, 0.5))},
                           {"interval", 0.5},
                           {"charges", base::toJson(charges(rng))},
                           {"onTick", base::Array<base::Json>{base::toJson(hostileDelivery(rng, base::Array<base::Ref<Node>>{damage(rng, 0.4)}))}}},
                          "act.channel"});
    const auto c = cost(rng);
    if (c) root->set("cost", base::toJson(*c));
  } else {
    // A toggle: an aura or a stat while it is on, for an upkeep.
    const base::Ref<Node> inner = chance(rng, 0.5)
                                      ? base::make<Node>({{{"radius", clean(num(rng, 2.5, 5, 0.5))},
                                                           {"interval", 1},
                                                           {"follow", true},
                                                           {"effects", base::Array<base::Json>{base::Json(base::JsonObject{
                                                                           {"block", "dmg.direct"}, {"amount", base::round(num(rng, 8, 25, 1))}})}}},
                                                          "wld.zone"})
                                      : base::make<Node>({{{"stat", pick(rng, base::Array<std::string>{"weaponPower", "fireRate", "plating"})},
                                                           {"amount", chance(rng, 0.5) ? 0.4 : 25}},
                                                          "st.buff"});
    if (inner->block == "st.buff")
      inner->set("amount", inner->get("stat").orElse(base::Json{}) == "fireRate" ? clean(num(rng, 0.2, 0.6)) : base::round(num(rng, 15, 45, 1)));
    root = base::make<Node>(
        {{{"charges",
           base::Json(base::JsonObject{{"block", "act.charges"},
                                       {"max", 1},
                                       {"sources", base::Array<base::Json>{base::Json(base::JsonObject{{"block", "rch.time"}, {"seconds", 4}})}}})},
          {"upkeep", base::Json(base::JsonObject{{"block", "res.cost"}, {"energy", base::round(num(rng, 4, 12, 1))}})},
          {"while", base::Array<base::Json>{base::toJson(inner)}}},
         "act.toggle"});
  }
  withExtras(rng, root);
  // Generated true sight is a short recon window. Keep every time source slower than that window.
  const auto sight = root->get("do").orElse(base::JsonArray{}).asArray().find([&](base::Json node) { return node["block"] == "vis.true_sight"; });
  if (sight.has() && root->get("charges").orElse(base::Json{}).truthy()) {
    for (const auto& source : (*root)["charges"]["sources"].asArray()) {
      if (source["block"] == "rch.time")
        source.asObject().set("seconds", base::max(base::toNumber(base::str(source["seconds"])), base::toNumber(base::str((*sight)["seconds"])) + 1));
    }
  }
  const auto def = base::make<sim::ProgramDef>({.id = id, .root = base::toJson(root)});
  if (proc > 0) def->proc = proc;
  return def;
}

// ---- genomes --------------------------------------------------------------------------------------------------
template <class T>
static T clone(T v) {
  return base::deepClone(v);
}

base::Array<base::Ref<sim::ProgramDef>> programsOf(base::Ref<Genome> g) {
  const base::Array<base::Ref<sim::ProgramDef>> out;
  for (const auto& s : g->steps)
    if ((s.is<bots::StepProgram>() || s.is<bots::StepReplace>()))
      out.push((s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program));
  return out;
}

/** Gives the Programs their ids in purchase order (p1, p2, ...; the Uplink keeps its own) and names them. */
static base::Ref<Genome> renumber(base::Ref<Genome> g) {
  double n = 0;
  bool uplink = false;
  const base::Array<bots::Step> steps;
  for (const auto& s : g->steps) {
    if (!(s.is<bots::StepProgram>() || s.is<bots::StepReplace>())) {
      steps.push(s);
      continue;
    }
    const auto program = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
    if (program->id == "uplink") {
      if (!uplink) steps.push(s);
      uplink = true;
      continue;
    }
    if (n >= MAX_PROGRAMS) continue;
    n++;
    const auto def = base::make<sim::ProgramDef>(*program);
    def->id = base::cat("p", n);
    def->name = base::slice(describeProgram(def), 0, 48);
    steps.push(base::make<bots::StepProgram>({.program = def}));
  }
  return base::make<Genome>({.steps = steps, .plan = g->plan.slice()});
}

static base::Array<std::string> randomPlan(base::Ref<sim::Prng> rng) {
  const auto n = 4 + rng->int_(3);
  const base::Array<std::string> plan;
  for (double i = 0; i < n; i++) plan.push(pick(rng, PLAN_POOL()));
  return plan;
}

base::Ref<Genome> randomGenome(base::Ref<sim::Prng> rng) {
  const auto count = pick(rng, base::Array<double>{1, 2, 2, 2, 3, 3, 4});
  const base::Array<bots::Step> steps;
  for (double i = 0; i < count; i++) {
    steps.push(base::make<bots::StepProgram>({.program = randomProgram(rng, base::cat("p", i + 1))}));
    if (i == 0 && chance(rng, 0.7)) steps.push(base::make<bots::StepProgram>({.program = clone(bots::UPLINK())}));
    const auto augments = rng->int_(3);
    for (double k = 0; k < augments; k++) steps.push(base::make<bots::StepAugment>({.augment = pick(rng, PLAN_POOL())}));
  }
  return renumber(base::make<Genome>({.steps = steps, .plan = randomPlan(rng)}));
}

/** A build without Programs: the control group of a search. */
base::Ref<Genome> augmentGenome(base::Array<std::string> plan) {
  return base::make<Genome>({.steps = {}, .plan = plan.slice()});
}

/** True if every prefix of the purchase order is a legal build (the bot buys them one after another). */
bool isLegal(base::Ref<Genome> g, base::Ref<sim::Preview> preview) {
  const auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  for (const auto& s : g->steps) {
    if ((s.is<bots::StepProgram>() || s.is<bots::StepReplace>())) {
      const auto program = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
      if (!preview->validate(base::toJson(program))->program) return false;
      build->programs->push(program);
    } else if (const auto a = s.tryAs<bots::StepAugment>()) {
      if (AUGMENTS().indexOf(a->augment) < 0) return false;
      build->augments.set(a->augment, build->augments.get(a->augment).orElse(0) + 1);
    } else if (const auto step = s.tryAs<bots::StepStep>()) {
      const auto next = preview->findStep(build, step->step);
      if (!next) return false;
      build->augments = next->build->augments;
      build->programs = next->build->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{});
    } else if (const auto remove = s.tryAs<bots::StepRemove>()) {
      build->programs = build->programs->filter([&](base::Ref<sim::ProgramDef> p) { return p->id != remove->remove; });
    }
  }
  if (g->plan.length() == 0 || g->plan.some([&](std::string a) { return AUGMENTS().indexOf(a) < 0; })) return false;
  return preview->price(base::toJson(build)) >= 0;
}

/** Draws random genomes until one is legal. */
base::Ref<Genome> randomLegalGenome(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview) {
  for (double i = 0; i < 200; i++) {
    const auto g = randomGenome(rng);
    if (isLegal(g, preview)) return g;
  }
  return augmentGenome(base::Array<std::string>{"weapon", "integrity", "weapon", "fireRate", "plating"});
}

// ---- mutation -------------------------------------------------------------------------------------------------
namespace {
struct NumberSite {
  base::Json holder;
  std::string key;
  double min;
  double max;
  bool integer;
};
CL_FIELDS(NumberSite, holder, key, min, max, integer);
}  // namespace
/** Every number in a definition that a mutation may change, with the domain its block gives it. */
static void numberSites(base::Json node, base::Array<base::Ref<NumberSite>> out) {
  if (node.isArray()) {
    for (const auto& k : node.asArray()) numberSites(k, out);
    return;
  }
  if (!node.isObject()) return;
  const auto n = node.asObject();
  const auto block = n.get("block").orElse(base::Json{});
  const auto spec = block.isString() ? sim::BLOCKS().get(block.asString()) : base::none;
  for (const auto& key : n.keys()) {
    const auto v = n[key];
    const auto p = spec ? spec->params.get(key) : base::none;
    if (p && p->is<sim::ParamSpecNumber>() && v.isNumber()) {
      const auto ps = p->as<sim::ParamSpecNumber>();
      out.push(base::make<NumberSite>({.holder = n, .key = key, .min = ps->min, .max = ps->max, .integer = ps->integer == true}));
    } else if (p && p->is<sim::ParamSpecAmount>()) {
      const auto ps = p->as<sim::ParamSpecAmount>();
      if (v.isNumber())
        out.push(base::make<NumberSite>({.holder = n, .key = key, .min = 1, .max = ps->max, .integer = true}));
      else if (v.isObject() || v.isArray()) {
        const auto a = v;
        const auto keys = a.isObject() ? a.asObject().keys() : a.asArray().map([&](base::Json, double i) { return base::str(i); });
        for (const auto& part : keys)
          if ((a.isArray() ? a[base::toNumber(part)] : a[part]).isNumber())
            out.push(base::make<NumberSite>(
                {.holder = a, .key = part, .min = part == "flat" ? 0 : 0.01, .max = part == "flat" ? ps->max : 3, .integer = part == "flat"}));
      }
    } else if (v.isObject() || v.isArray())
      numberSites(v, out);
  }
}

/** Lists of hostile effects inside a definition (what a delivery, a zone or a trigger applies). */
static void effectLists(base::Json node, base::Array<base::JsonArray> out) {
  if (node.isArray()) {
    for (const auto& k : node.asArray()) effectLists(k, out);
    return;
  }
  if (!node.isObject()) return;
  const auto n = node.asObject();
  const auto block = n.get("block").orElse(base::Json{});
  const bool hostileHolder =
      block.isString() &&
      (base::startsWith(block.asString(), "del.") || block == "wld.zone" || block == "trg.on_attack_hit" || block == "wld.trap") &&
      block != "del.self" && block != "del.target_ally" && n.get("side").orElse(base::Json{}) != "ally";
  for (const auto& key : n.keys()) {
    const auto v = n[key];
    if (hostileHolder && (key == "effects" || key == "onHit" || key == "onTrigger") && v.isArray()) out.push(v.asArray());
    if (v.isArray() || v.isObject()) effectLists(v, out);
  }
}

static void jitter(base::Ref<sim::Prng> rng, base::Ref<sim::ProgramDef> def) {
  const base::Array<base::Ref<NumberSite>> sites;
  numberSites(def->root, sites);
  if (sites.length() == 0) return;
  const auto changes = 1 + rng->int_(2);
  for (double i = 0; i < changes; i++) {
    const auto s = pick(rng, sites);
    const auto old = (s->holder.isArray() ? s->holder[base::toNumber(s->key)] : s->holder[s->key]).asNumber();
    // A factor between about 0.6 and 1.6, the same chance up as down.
    const auto f = base::inexact::exp((rng->next() - 0.5) * 1.0);
    double v = old == 0 ? s->min : old * f;
    v = base::max(s->min, base::min(s->max, v));
    const double value = s->integer ? base::max(base::ceil(s->min), base::round(v)) : clean(base::round(v * 20) / 20);
    if (s->holder.isArray())
      s->holder.asArray().set(base::toNumber(s->key), value);
    else
      s->holder.asObject().set(s->key, value);
  }
}

/** One random change to a genome. The result may be illegal; `mutate` checks. */
static base::Ref<Genome> change(base::Ref<sim::Prng> rng, base::Ref<Genome> g) {
  const auto steps = clone(g->steps);
  auto plan = g->plan.slice();
  const auto progIdx =
      steps
          .map([&](bots::Step s, double i) {
            return (s.is<bots::StepProgram>() || s.is<bots::StepReplace>()) &&
                           (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program)->id != "uplink"
                       ? i
                       : -1;
          })
          .filter([&](double i) { return i >= 0; });
  const auto r = rng->next();
  if (r < 0.34 && progIdx.length() > 0) {
    const auto s = steps[pick(rng, progIdx)];
    jitter(rng, (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program));
  } else if (r < 0.46 && progIdx.length() > 0) {
    // Add, remove or replace one hostile effect.
    const auto s = steps[pick(rng, progIdx)];
    const auto def = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
    const base::Array<base::JsonArray> lists;
    effectLists(def->root, lists);
    if (lists.length() > 0) {
      const auto list = pick(rng, lists);
      const auto k = rng->next();
      const auto fresh = fixDebuff(rng, hostileEffect(rng, 0.8));
      if (k < 0.4 && list.length() < 4 && !list.some([&](base::Json e) { return e["block"] == fresh->block; }))
        list.push(base::toJson(fresh));
      else if (k < 0.7 && list.length() > 1)
        list.splice(rng->int_(list.length()), 1);
      else
        list.set(rng->int_(list.length()), base::toJson(fresh));
    }
  } else if (r < 0.54 && progIdx.length() > 0) {
    // A new recharge or a new cost for a Program that is cast.
    const auto s = steps[pick(rng, progIdx)];
    const auto def = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
    const auto root = def->root.asObject();
    if (root["block"] == "act.active" || root["block"] == "act.channel") {
      if (chance(rng, 0.6))
        root.set("charges", base::toJson(charges(rng)));
      else {
        const auto c = cost(rng);
        if (c)
          root.set("cost", base::toJson(*c));
        else
          root.del("cost");
      }
    }
  } else if (r < 0.64 && progIdx.length() > 0) {
    const auto at = pick(rng, progIdx);
    steps.set(at, base::make<bots::StepProgram>({.program = randomProgram(rng, "new")}));
  } else if (r < 0.72 && progIdx.length() < MAX_PROGRAMS) {
    const auto at = rng->int_(steps.length() + 1);
    steps.splice(at, 0, {base::make<bots::StepProgram>({.program = randomProgram(rng, "new")})});
  } else if (r < 0.78 && progIdx.length() > 1) {
    steps.splice(pick(rng, progIdx), 1);
  } else if (r < 0.86 && steps.length() > 1) {
    const auto a = rng->int_(steps.length());
    const auto b = rng->int_(steps.length());
    const auto t = steps[a];
    steps.set(a, steps[b]);
    steps.set(b, t);
  } else if (r < 0.93) {
    const auto k = rng->next();
    const auto augIdx =
        steps.map([&](bots::Step s, double i) { return s.is<bots::StepAugment>() ? i : -1; }).filter([&](double i) { return i >= 0; });
    if (k < 0.5 || augIdx.length() == 0) {
      const auto at = rng->int_(steps.length() + 1);
      steps.splice(at, 0, {base::make<bots::StepAugment>({.augment = pick(rng, PLAN_POOL())})});
    } else if (k < 0.75)
      steps.splice(pick(rng, augIdx), 1);
    else {
      const auto at = pick(rng, augIdx);
      steps.set(at, base::make<bots::StepAugment>({.augment = pick(rng, PLAN_POOL())}));
    }
  } else if (r < 0.97) {
    const auto at = rng->int_(plan.length());
    plan.set(at, pick(rng, PLAN_POOL()));
  } else {
    const auto has = steps.findIndex([&](bots::Step s) {
      return (s.is<bots::StepProgram>() || s.is<bots::StepReplace>()) &&
             (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program)->id == "uplink";
    });
    if (has >= 0)
      steps.splice(has, 1);
    else
      steps.splice(base::min(steps.length(), 1), 0, {base::make<bots::StepProgram>({.program = clone(bots::UPLINK())})});
    plan = plan.slice();
  }
  return renumber(base::make<Genome>({.steps = steps, .plan = plan}));
}

/** A changed copy of a genome that is a legal build; the genome itself if no legal change is found. */
base::Ref<Genome> mutate(base::Ref<sim::Prng> rng, base::Ref<Genome> g, base::Ref<sim::Preview> preview) {
  for (double i = 0; i < 30; i++) {
    auto next = change(rng, g);
    if (chance(rng, 0.3)) next = change(rng, next);
    if (isLegal(next, preview) && genomeKey(next) != genomeKey(g)) return next;
  }
  return g;
}

/** A child of two genomes: the purchase order of the first up to a point, then that of the second. */
base::Ref<Genome> crossover(base::Ref<sim::Prng> rng, base::Ref<Genome> a, base::Ref<Genome> b, base::Ref<sim::Preview> preview) {
  for (double i = 0; i < 20; i++) {
    const auto cutA = rng->int_(a->steps.length() + 1);
    const auto cutB = rng->int_(b->steps.length() + 1);
    const auto steps = clone(a->steps.slice(0, cutA)).concat(clone(b->steps.slice(cutB)));
    const auto child = renumber(base::make<Genome>({.steps = steps, .plan = chance(rng, 0.5) ? a->plan : b->plan}));
    if (isLegal(child, preview) && programsOf(child).length() > 0) return child;
  }
  return a;
}

// ---- reading genomes ------------------------------------------------------------------------------------------

/** Fingerprint of a genome: equal purchases in equal order give an equal key. */
std::string genomeKey(base::Ref<Genome> g) {
  const auto h = sim::createHasher();
  h->str(base::stringify(g->steps.map([&](bots::Step s) -> base::Json {
    if ((s.is<bots::StepProgram>() || s.is<bots::StepReplace>())) {
      const auto program = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
      return base::JsonObject{{"proc", program->proc.orElse(0)}, {"root", program->root}};
    }
    return s.is<bots::StepAugment>() ? s.as<bots::StepAugment>()->augment
           : s.is<bots::StepStep>()  ? s.as<bots::StepStep>()->step
                                     : s.as<bots::StepRemove>()->remove;
  })));
  h->str(g->plan.join(","));
  return h->digest();
}

static base::Array<std::string> SHOWN() {
  static thread_local const base::Array<std::string> value = {
      "range", "radius", "width",    "speed",  "delay",     "seconds", "pct",       "distance", "amount", "threshold", "count", "max",
      "every", "stat",   "castTime", "metres", "bandwidth", "energy",  "integrity", "credits",  "angle",  "interval",  "type"};
  return value;
}

static std::string showValue(base::Json v) {
  if (v.isNumber()) return base::str(clean(v.asNumber()));
  if (v.isString()) return v.asString();
  if (v.isObject() || v.isArray()) {
    const auto a = v;
    const auto keys = a.isObject() ? a.asObject().keys() : a.asArray().map([&](base::Json, double i) { return base::str(i); });
    return keys.filter([&](std::string k) { return (a.isArray() ? a[base::toNumber(k)] : a[k]) != 0; })
        .map([&](std::string k) {
          const auto value = a.isArray() ? a[base::toNumber(k)] : a[k];
          return k == "flat" ? base::str(value) : base::cat(value, k == "compute" ? "C" : k == "weaponPower" ? "W" : k == "maxIntegrity" ? "I" : k);
        })
        .join("+");
  }
  return "";
}

static std::string describeNode(base::Json node) {
  if (node.isArray()) return node.asArray().map(describeNode).join(", ");
  if (!node.isObject()) return "";
  const auto n = node;
  const base::Array<std::string> params;
  const base::Array<std::string> kids;
  for (const auto& key : n.asObject().keys()) {
    if (key == "block") continue;
    const auto v = n[key];
    if (v.isArray() && v.asArray().length() > 0 && v[0].typeOf() == "object")
      kids.push(describeNode(v));
    else if (v.isObject() && v["block"].isString())
      kids.push(describeNode(v));
    else if (SHOWN().indexOf(key) >= 0)
      params.push(base::cat(key, " ", showValue(v)));
    else if (key == "affects" && v.isArray())
      params.push(v.asArray().map([&](base::Json c) { return base::charAt(c.asString(), 0); }).join(""));
    else if (key == "classes" && v.isArray())
      params.push(v.asArray().join("/"));
  }
  const auto head = base::cat(n["block"], params.length() > 0 ? base::cat("(", params.join(", "), ")") : "");
  return kids.length() > 0 ? base::cat(head, "[", kids.join("; "), "]") : head;
}

/** A Program as one line: its blocks with the parameters that matter. */
std::string describeProgram(base::Ref<sim::ProgramDef> def) {
  const auto root = def->root;
  const base::Array<std::string> parts;
  for (const auto& key : root.asObject().keys()) {
    if (key == "block" || key == "charges" || key == "cost") continue;
    const auto v = root[key];
    if (v.isObject() || v.isArray())
      parts.push(describeNode(v));
    else if (key == "castTime" && v != 0)
      parts.push(base::cat("wind-up ", base::str(v)));
  }
  const auto ch = root["charges"];
  std::string recharge = "";
  if (ch.truthy()) {
    const auto src = ch["sources"].asArray().map([&](base::Json s) { return base::replace(describeNode(s), "rch.", ""); }).join(" + ");
    recharge = base::cat(" | ", !ch["max"].isUndefined() && ch["max"] != 1 ? base::cat(base::str(ch["max"]), "x ") : "", src);
  }
  const auto c = root["cost"];
  const auto costText = c.truthy() ? base::cat(" | ", base::replace(describeNode(c), "res.cost", "cost")) : "";
  const auto kind = root["block"] == "act.active" ? "" : base::replace(root["block"].asString(), "act.", "") + ": ";
  return base::cat(kind, parts.join("; "), recharge, costText, base::truthy(def->proc.orElse(0)) ? base::cat(" | proc ", *def->proc) : "");
}

/** A genome as text: its purchases in order, then the cycle. */
std::string describeGenome(base::Ref<Genome> g) {
  const base::Array<std::string> lines;
  base::Array<std::string> run;
  const auto flush = [&]() {
    if (run.length() > 0) lines.push(base::cat("  augments: ", run.join(", ")));
    run = {};
  };
  for (const auto& s : g->steps) {
    if (const auto a = s.tryAs<bots::StepAugment>())
      run.push(a->augment);
    else if ((s.is<bots::StepProgram>() || s.is<bots::StepReplace>())) {
      flush();
      const auto program = (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program);
      lines.push(base::cat("  ", program->id, ": ", program->id == "uplink" ? "Uplink" : describeProgram(program)));
    } else if (const auto step = s.tryAs<bots::StepStep>()) {
      flush();
      lines.push(base::cat("  step: ", step->step));
    } else {
      flush();
      lines.push(base::cat("  remove: ", s.as<bots::StepRemove>()->remove));
    }
  }
  flush();
  lines.push(base::cat("  then: ", g->plan.join(", "), ", repeating"));
  return lines.join("\n");
}

/** Ids of all blocks a genome uses. */
base::Array<std::string> blocksOf(base::Ref<Genome> g) {
  const base::Record<bool> seen;
  base::Fn<void(base::Json)> walk;
  walk = [&](base::Json node) {
    if (node.isArray()) {
      for (const auto& k : node.asArray()) walk(k);
      return;
    }
    if (!node.isObject()) return;
    const auto n = node;
    if (n["block"].isString()) seen.set(n["block"].asString(), true);
    for (const auto& key : n.asObject().keys())
      if (n[key].isObject() || n[key].isArray()) walk(n[key]);
  };
  for (const auto& p : programsOf(g))
    if (p->id != "uplink") walk(p->root);
  return seen.keys().sort();
}

/** The genome as a build a bot can play: generic tactic, dodging on (prices assume a perfect opponent). */
base::Ref<bots::BuildSpec> toBuildSpec(base::Ref<Genome> g, std::string name) {
  const auto uplink = g->steps.some([&](bots::Step s) {
    return (s.is<bots::StepProgram>() || s.is<bots::StepReplace>()) &&
           (s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program)->id == "uplink";
  });
  return base::make<bots::BuildSpec>({.name = name,
                                      .idea = "found by the league's search",
                                      .opening = clone(g->steps),
                                      .kit = {},
                                      .plans = {g->plan.slice()},
                                      .dodge = true,
                                      .uplink = uplink ? base::Null<std::string>("uplink") : base::none});
}

/** The purchase order of a registered build as a genome (its first Augment plan as the cycle). */
base::Ref<Genome> fromBuildSpec(base::Ref<bots::BuildSpec> spec) {
  return base::make<Genome>({.steps = clone(spec->opening), .plan = spec->plans[0].slice()});
}

/**
 * What a genome owns once `budget` Credits have been spent on it in order: the build, and its price. This is the
 * build "at a given Credit curve"; reports read price terms from it.
 */
base::Ref<BuildAtResult> buildAt(base::Ref<Genome> g, double budget, base::Ref<sim::Preview> preview) {
  const auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  double price = 0;
  const auto tryStep = [&](bots::Step s) -> std::string {
    const auto next = base::make<sim::BuildRequest>({.augments = build->augments.clone(), .programs = build->programs->slice()});
    if ((s.is<bots::StepProgram>() || s.is<bots::StepReplace>()))
      next->programs->push((s.is<bots::StepProgram>() ? s.as<bots::StepProgram>()->program : s.as<bots::StepReplace>()->program));
    else if (const auto a = s.tryAs<bots::StepAugment>())
      next->augments.set(a->augment, next->augments.get(a->augment).orElse(0) + 1);
    else if (const auto step = s.tryAs<bots::StepStep>()) {
      const auto found = preview->findStep(next, step->step);
      if (!found) return "illegal";
      next->augments = found->build->augments;
      next->programs = found->build->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{});
    } else if (const auto remove = s.tryAs<bots::StepRemove>()) {
      next->programs = next->programs->filter([&](base::Ref<sim::ProgramDef> p) { return p->id != remove->remove; });
    }
    const auto p = preview->price(base::toJson(next));
    if (p < 0) return "illegal";
    if (p > budget) return "dear";
    build->augments = next->augments;
    build->programs = next->programs;
    price = p;
    return "ok";
  };
  for (const auto& s : g->steps)
    if (tryStep(s) != "ok") return base::make<BuildAtResult>({.augments = build->augments, .programs = *build->programs, .price = price});
  // The cycle, as the bot's shop walks it: the next Augment of the plan that is not at its highest level.
  for (double i = 0; i < 200; i++) {
    double total = 0;
    for (const auto& id : build->augments.keys()) total += build->augments[id];
    std::string result = "illegal";
    for (double k = 0; k < g->plan.length() && result == "illegal"; k++)
      result = tryStep(base::make<bots::StepAugment>({.augment = g->plan[base::mod(total + k, g->plan.length())]}));
    if (result != "ok") break;
  }
  return base::make<BuildAtResult>({.augments = build->augments, .programs = *build->programs, .price = price});
}
}  // namespace cl::league
