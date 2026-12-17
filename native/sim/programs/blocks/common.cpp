// Parameter specs, runtime factories, and price helpers shared by several blocks.
#include "sim/programs/blocks/common.h"
#include "sim/programs/api.h"
#include "sim/programs/status.h"

namespace cl::sim {

static base::Array<std::string> UNIT_CLASSES();

/** Unit classes a delivery can be told to affect. */
static base::Array<std::string> UNIT_CLASSES() {
  static thread_local const base::Array<std::string> value = {"operative", "drone", "neutral", "structure"};
  return value;
}
/** Target classes a recharge source can count (spec v3 section 7). */
base::Array<std::string> RECHARGE_CLASSES() {
  static thread_local const base::Array<std::string> value = {"enemyOperative", "enemyDrone", "ownDrone", "neutral", "summon"};
  return value;
}

ParamSpec ENEMY_ONLY() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .values = {"enemy"},
      .def = "enemy",
      .doc = "Targeted at enemies.",
  });
  return value;
}
ParamSpec ALLY_ONLY() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .values = {"ally"},
      .def = "ally",
      .doc = "Targeted at allies.",
  });
  return value;
}

ParamSpec SIDE() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .values = {"enemy", "ally", "any"},
      .def = "enemy",
      .doc = "Which side the delivery touches. There is no friendly fire: hostile effects skip allies, helpful ones skip enemies.",
  });
  return value;
}

ParamSpec AFFECTS() {
  static thread_local const ParamSpec value = base::make<ParamSpecSet>({
      .values = UNIT_CLASSES(),
      .def = base::Array<std::string>{"operative", "drone", "neutral"},
      .doc = "Unit classes the delivery touches. Structures take reduced Program damage and no control.",
  });
  return value;
}

ParamSpec seconds(double min, double max, std::string doc, base::Opt<double> def) {
  return !def.has() ? base::make<ParamSpecNumber>({.min = min, .max = max, .unit = "s", .doc = doc})
                    : base::make<ParamSpecNumber>({.min = min, .max = max, .def = *def, .unit = "s", .doc = doc});
}

ParamSpec metres(double min, double max, std::string doc, base::Opt<double> def) {
  return !def.has() ? base::make<ParamSpecNumber>({.min = min, .max = max, .unit = "m", .doc = doc})
                    : base::make<ParamSpecNumber>({.min = min, .max = max, .def = *def, .unit = "m", .doc = doc});
}

/** Slot for what happens to each unit a delivery hits. */
base::Ref<SlotSpec> unitSlot(std::string doc, bool required) {
  return base::make<SlotSpec>({
      .accepts = {Category::effect, Category::action, Category::delivery, Category::condition},
      .many = true,
      .required = required,
      .target = SlotSpecTarget::unit,
      .doc = doc,
  });
}

/** Slot for things that happen at a place, without a unit. */
base::Ref<SlotSpec> placeSlot(std::string doc) {
  return base::make<SlotSpec>({
      .accepts = {Category::action, Category::delivery, Category::effect, Category::condition},
      .many = true,
      .target = SlotSpecTarget::none,
      .doc = doc,
  });
}

/** Duration of a status in ticks: its seconds, or without end when an always-on passive or a toggle holds it. */
double holdTicks(base::Ref<Rt> rt, base::Ref<FxCtx> c, double secs) {
  return c->hold ? FOREVER : ticksOf(rt, secs);
}

// ---- pricing ----------------------------------------------------------------------------------------------------

/** Value of being able to reach a unit at `range` metres, relative to the reference range. */
double reach(base::Ref<Pricer> pr, double range) {
  const double b = pr->k("reachBase");
  return (b + range) / (b + pr->k("refRange"));
}

/** Weight of a delivery of which the share `safe` cannot be dodged: the rest counts as pressure only. */
double dodgeWeight(base::Ref<Pricer> pr, double safe) {
  const double s = base::max(0, base::min(1, safe));
  return s + pr->k("pressure") * (1 - s);
}

/**
 * Share of an instant area that lands under perfect dodging. The target stands `exit` metres from the nearest
 * edge and learns of the hit `warning` seconds before it: it needs exit / speed plus its reaction time.
 */
double areaSafe(base::Ref<Pricer> pr, double exit, double warning) {
  if (warning <= 0) return 1;
  const double needed = (exit + pr->k("refTargetRadius")) / pr->k("refTargetSpeed") + pr->reaction;
  return base::min(1, needed / warning);
}

/**
 * Expected number of units of value inside an area of `area` square metres, the intended one included. Never
 * more than the mode has enemy Operatives: an area in a duel is priced for one.
 */
double areaTargets(base::Ref<Pricer> pr, double area) {
  return 1 + extraTargets(pr, area * pr->k("unitDensity"));
}

/** Further units of value beyond the first that a delivery is priced for: capped by the coefficient and by the mode. */
double extraTargets(base::Ref<Pricer> pr, double wanted) {
  return base::max(0, base::min(pr->k("maxExtraTargets"), pr->foes - 1, wanted));
}

/**
 * Target-class factor (invariant: Target classes).
 * An effect's price never falls when target classes are changed or narrowed (`affects` never grants a discount);
 * touching waves or structures adds non-negative `pve` and `siege` value on top.
 */
double affectsFactor(base::Ref<Pricer> /*pr*/, base::Ref<CNode> /*n*/) {
  return 1;
}

/**
 * How much more a point of Integrity is worth on this build than on the regulation Operative: damage meets
 * Plating and Firewall before it meets Integrity, so every point healed or shielded undoes more incoming damage
 * the better the build is armoured. Heals and shields are priced with it, as Integrity itself is (the defence
 * term is a product of Integrity and defences).
 */
double armourFactor(base::Ref<Pricer> pr) {
  const double base_ = pr->rules->mitigationBase;
  const double ks = pr->k("kineticShare");
  const double have = ks * base::max(0, pr->stats->plating) + (1 - ks) * base::max(0, pr->stats->firewall);
  const double regulation = ks * pr->rules->operative->plating + (1 - ks) * pr->rules->operative->firewall;
  return (base_ + have) / (base_ + regulation);
}

/** True if a delivery touches enemy structures. */
bool touchesStructures(base::Ref<CNode> n) {
  return n->p["side"] != "ally" && n->p["affects"].asArray().indexOf("structure") >= 0;
}

/** True if a delivery touches enemy units that do not dodge: Drones and camps. */
bool touchesWaves(base::Ref<CNode> n) {
  const auto a = n->p["affects"];
  return n->p["side"] != "ally" && (a.asArray().indexOf("drone") >= 0 || a.asArray().indexOf("neutral") >= 0);
}

/**
 * Expected number of Drones' worth of damage that one hit of an area of `area` square metres deals on a wave.
 * Under the wave rule `areaDroneHits` an area has that many Drones' worth of damage for the Drones it touches,
 * however many they are, and the price follows the rule.
 */
double areaDrones(base::Ref<Pricer> pr, double area) {
  const double drones = 1 + base::min(pr->k("maxDrones") - 1, area * pr->k("droneDensity"));
  const double hits = pr->rules->waves->areaDroneHits;
  return hits > 0 ? base::min(drones, hits) : drones;
}

/** The same environment with every weight multiplied by `f` (conditions, repetitions, drawbacks of a cast). */
base::Ref<PriceEnv> scale(base::Ref<PriceEnv> env, double f) {
  const auto copy = base::make<PriceEnv>(*env);
  copy->w = env->w * f;
  copy->wFull = env->wFull * f;
  copy->n = env->n * f;
  copy->pve = env->pve * f;
  copy->siege = env->siege * f;
  copy->fire = env->fire * f;
  return copy;
}

/**
 * Environment for one branch (`then` or `else`) of a condition block: floors every branch at `conditionFloor`,
 * floors cumulative nested condition discounts at `conditionFloor`, and refuses double-discounting duplicate
 * ancestor conditions.
 */
base::Ref<PriceEnv> branchEnv(base::Ref<Pricer> pr, base::Ref<PriceEnv> env, double rawProb, std::string key) {
  const double floor = pr->k("conditionFloor");
  const bool duplicate = env->condKeys.indexOf(key) >= 0;
  const double local = duplicate ? 1 : base::max(floor, base::min(1, rawProb));
  const double nextCond = base::max(floor, env->condScale * local);
  const double eff = env->condScale > 0 ? nextCond / env->condScale : local;
  const auto copy = base::make<PriceEnv>(*scale(env, eff));
  copy->condScale = nextCond;
  copy->condKeys = duplicate ? env->condKeys : env->condKeys.concat(base::Array<std::string>{key});
  return copy;
}

/**
 * Environment for the children of a delivery. `safe` is the share that cannot be dodged and `units` the expected
 * number of units of value (Operatives); `waveUnits` is the number of Drones it reaches when used on a wave.
 * Drones do not dodge, so their part carries no reliability factor.
 */
base::Ref<PriceEnv> deliver(base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env, double reachValue, double safe, double units,
                            double waveUnits, base::Opt<double> maxRange) {
  const double s = base::max(0, base::min(1, safe));
  const bool ally = n->p["side"] == "ally";
  const double f = reachValue * units * affectsFactor(pr, n);
  const bool gated = s < 1 && env->gate < 0 && !ally;
  const double baseW = env->w > 0 ? env->w : env->fire;
  const double baseWFull = env->wFull > 0 ? env->wFull : env->fire;
  const double baseN = env->n > 0 ? env->n : env->fire;
  return base::make<PriceEnv>({
      .w = baseW * f * (ally ? 1 : dodgeWeight(pr, s)),
      .wFull = baseWFull * f,
      .rel = env->rel * (ally ? 1 : s),
      .gate = gated ? n->idx : env->gate,
      .self = false,
      .every = env->every,
      .cast = env->cast,
      .n = baseN * units * (ally ? 1 : s),
      .units = env->units * base::max(1, units),
      .pve = touchesWaves(n) ? env->pve * base::min(reachValue, 1.5) * waveUnits : 0,
      // One structure at a time, and it stands where it stands: neither reach nor reliability nor area matter.
      .siege = touchesStructures(n) ? env->siege : 0,
      .fire = env->fire,
      .condScale = env->condScale,
      .condKeys = env->condKeys,
      .maxRange = maxRange.has() ? base::min(env->maxRange, *maxRange) : env->maxRange,
  });
}

/**
 * Achievable fight uptime share (0..1) of a timed self/ally buff or defence with duration `secs`.
 * Accounts for 100%-uptime periodic timers and long-duration active buffs with smooth saturation toward 1.0.
 */
double buffUptime(base::Ref<Pricer> pr, double secs, base::Ref<PriceEnv> env) {
  const double effW = env->w > 0 ? env->w : env->fire;
  const double wClamp = base::min(1, effW);
  if (pr->holding) return wClamp;
  const double rawSteady = pr->sustained ? secs / 60 : (secs * pr->uses) / 60;
  if (pr->isPeriodic) {
    const double pSat = rawSteady <= 0.95 ? rawSteady : 0.95 + (0.05 * (rawSteady - 0.95)) / (rawSteady - 0.95 + 0.25);
    return pSat * wClamp;
  }
  const auto sat = [&](double x) {
    return x <= 0.88 ? x : 0.88 + (0.12 * (x - 0.88)) / (x - 0.88 + 2.5);
  };
  const double steady = sat(rawSteady);
  const double fightTime = 60 * pr->k("fightShare");
  // Scripts time short combat steroids right onto the opening burst of an exchange (like shieldBase for shields),
  // so shrinking a 3.5 s buff to 2.35 s does not lose a third of its realised fight value (run-09 h2-17).
  const double appSecs = appliedSeconds(pr, secs, env);
  const double effSecs = appSecs + (1.4 * appSecs) / (appSecs + 1.2);
  const double app = (base::min(effSecs, pr->k("fightSeconds")) / fightTime) * pr->k("buffShare");
  const double rawFight = app * (pr->sustained ? 1 : pr->g);
  const double fight = sat(rawFight);
  return base::max(fight, steady) * wClamp;
}

/**
 * Seconds of a status that one application really adds. Below one refresh cycle every second counts in full;
 * beyond it, extra duration still lingers after disengaging or switching targets with smooth diminishing returns.
 */
double appliedSeconds(base::Ref<Pricer> pr, double secs, base::Ref<PriceEnv> env) {
  double cap = env->every > 0 ? env->every : base::Infinity;
  if (!pr->sustained && pr->uses > 0) {
    // On-hit Daemons report raw attack speed (`uses = fireRate * 60`) across all targets while only `g` hits
    // land on Operatives; cap overlap against per-target refresh cadence rather than raw attack speed.
    const double refreshRate = pr->g > 0 ? base::min(pr->uses, base::max(pr->g * 2, 1)) : pr->uses;
    cap = base::min(cap, 60 / refreshRate);
  }
  if (secs <= cap) return secs;
  const double extra = secs - cap;
  return cap + 0.55 * (base::sqrt(1 + extra) - 1);
}

/** Smooth mobility speed factor: exact `slowShare + (1 - slowShare) * (speed / 30)` below 30 m/s and strictly increasing above. */
double speedFactor(double speed, double slowShare) {
  if (speed <= 30) return slowShare + (1 - slowShare) * (speed / 30);
  return 1 + (0.38 * (speed - 30)) / (speed + 10);
}

/** Smooth area coverage ease multiplier so wider areas strictly raise price even in 1v1 when dodge safety hits 1. */
double areaEase(base::Ref<Pricer> pr, double area) {
  return 1 + pr->k("areaEase") * base::sqrt(base::max(0, area));
}

/** Homing delivery speed multiplier: instant (`speed === 0`) is 1.0, finite speeds rise smoothly with `speed` below 1.0. */
double homingSpeedMul(base::Ref<Pricer> pr, double speed) {
  if (speed <= 0) return 1;
  const double disc = pr->k("homingFlightDiscount");
  return 1 - disc + disc * 0.78 * (speed / (speed + 25));
}

/** C¹-smooth saturation against `cap`: exact `x` up to 85% of `cap`, then strictly increasing toward `cap`. */
double softCap(double x, double cap) {
  if (x <= 0 || cap <= 0) return 0;
  const double knee = 0.85 * cap;
  if (x <= knee) return x;
  const double rem = cap - knee;
  const double over = x - knee;
  return knee + (rem * over) / (rem + over);
}

/**
 * How much of the follow-up window a control of `secs` covers, 0 to 1. Applied once it must last as long as a
 * skillshot flies; re-applied by a zone on every pulse it only needs to cover until the next pulse.
 */
double lockShare(base::Ref<Pricer> pr, base::Opt<base::Ref<PriceEnv>> env, double secs) {
  const double need = env.has() && env->every > 0 ? env->every : pr->k("lockSeconds");
  return base::min(1, secs / need);
}

/** True if Drones or neutrals can stand in front of a line shot carrying hit rule `hit`. */
bool blockable(base::Ref<Pricer> pr, base::Ref<CNode> hit) {
  const auto a = pr->node(hit->parent)->p["affects"];
  return a.asArray().indexOf("drone") >= 0 || a.asArray().indexOf("neutral") >= 0;
}

/** Share of raw damage of `type` that arrives on the reference target, with penetration and the premium for Override. */
double arrives(base::Ref<Pricer> pr, std::string type) {
  const double base_ = pr->rules->mitigationBase;
  if (type == "kinetic") {
    const double pen = base::min(0.6, base::max(0, pr->stats->kineticPen / 100));
    return base_ / (base_ + pr->k("refTargetPlating") * (1 - pen));
  }
  if (type == "tech") {
    const double pen = base::min(0.6, base::max(0, pr->stats->techPen / 100));
    return base_ / (base_ + pr->k("refTargetFirewall") * (1 - pen));
  }
  return pr->k("overridePremium");
}

/** Cast-aimed ground point clamped to `range` metres from `(c.x, c.y)` when `n.atCast` is set, else `(c.x, c.y)`. */
std::tuple<double, double> aimPoint(base::Ref<CNode> n, base::Ref<FxCtx> c, double range) {
  if (!n->atCast) return {c->x, c->y};
  const double dx = c->ax - c->x;
  const double dy = c->ay - c->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  if (d <= range || d < 1e-6) return {c->ax, c->ay};
  return {c->x + (dx / d) * range, c->y + (dy / d) * range};
}

/** Shared builder for forced-movement control blocks (`cc.fear`, `cc.charm`). */
base::Ref<BlockSpec> makeForcedControlBlock(base::Ref<MakeForcedControlBlockCfg> cfg) {
  return base::make<BlockSpec>({
      .id = base::str(cfg->id),
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = cfg->summary,
      .note = cfg->note,
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.25, 4, "Duration.", 1.5)},
              {"slowPct", base::make<ParamSpecNumber>({.min = 0, .max = 0.75, .def = cfg->slowDef, .unit = "share", .doc = cfg->slowDoc})},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            // Pit boss Wrecker (neutral without campId) and Relay (inert) are excluded; camp monsters and marching Wrecker mech are capped at 2 s.
            if (t->kind == EntityKind::neutral && t->campId < 0) return;
            double ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber())));
            if (t->kind == EntityKind::neutral || (t->kind == EntityKind::drone && t->subtype == "wrecker")) {
              ticks = base::min(ticks, ticksOf(rt, 2));
            }
            addStatus(rt, x, n, *t, *base::enumFrom<StatusKind>(base::str(cfg->status)),
                      base::make<StatusOptions>({.value = n->p["slowPct"].asNumber(), .ticks = ticks, .anchorId = x->ownerId}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            return pr->k(base::str(cfg->coeff)) * (1 + 0.25 * n->p["slowPct"].asNumber()) * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
          },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Opt<base::Ref<PriceEnv>> env) { return cfg->lockMul * lockShare(pr, env, n->p["seconds"].asNumber()); },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv> env) { return cfg->holdMul * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
}

/** Shared builder for basic-attack denial control blocks (`cc.blind`, `cc.disarm`). */
base::Ref<BlockSpec> makeAttackLockBlock(base::Ref<MakeAttackLockBlockCfg> cfg) {
  return base::make<BlockSpec>({
      .id = base::str(cfg->id),
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = cfg->summary,
      .note = cfg->note,
      .hostile = true,
      .params = {{"seconds", seconds(0.5, 6, "Duration.", 2)}},
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, *base::enumFrom<StatusKind>(base::str(cfg->status)),
                      base::make<StatusOptions>({.value = 1, .ticks = ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber()))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n,
                   base::Ref<PriceEnv> env) { return pr->k(base::str(cfg->coeff)) * appliedSeconds(pr, n->p["seconds"].asNumber(), env); },
  });
}

}  // namespace cl::sim
