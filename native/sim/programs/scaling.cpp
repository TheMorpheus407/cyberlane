// Single source of truth for universal stat scaling across all 23 body stats:
// Amount parts, node-level `scale` maps on valued numeric parameters, bounds, live evaluation, and pricing evaluation.
#include "sim/programs/scaling.h"

#include "sim/content/rules.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static base::Set<std::string> NON_SCALABLE_CATEGORIES();
static base::Set<std::string> NON_SCALABLE_PARAMS();
static base::Set<std::string> ZERO_IS_INDESTRUCTIBLE();
static base::Set<std::string> HELD_SECONDS_SET();
static base::Set<std::string> CAST_RANGE_BLOCKS();
static base::Set<std::string> PROTECTED_DURATION_BLOCKS();

base::Array<base::Ref<BodyScaleStatSpec>> BODY_SCALE_STATS() {
  static thread_local const base::Array<base::Ref<BodyScaleStatSpec>> value = {
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::weaponPower,
                                     .augmentId = "weapon",
                                     .label = "Weapon power",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 100,
                                     .maxBuild = 1500,
                                     .amtStep = 0.1,
                                     .dotStep = 0.1,
                                     .amtCap = 5,
                                     .classic = true}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::fireRate,
                                     .augmentId = "fireRate",
                                     .label = "Fire rate",
                                     .unit = "/s",
                                     .dim = StatDimension::rate,
                                     .ref = 1.5,
                                     .maxBuild = 6,
                                     .amtStep = 5,
                                     .dotStep = 2,
                                     .amtCap = 150,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::attackRange,
                                     .augmentId = "attackRange",
                                     .label = "Attack range",
                                     .unit = "m",
                                     .dim = StatDimension::length,
                                     .ref = 6,
                                     .maxBuild = 14,
                                     .amtStep = 1,
                                     .dotStep = 0.5,
                                     .amtCap = 40,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::projectileSpeed,
                                     .augmentId = "projectileSpeed",
                                     .label = "Projectile speed",
                                     .unit = "m/s",
                                     .dim = StatDimension::speed,
                                     .ref = 25,
                                     .maxBuild = 80,
                                     .amtStep = 0.2,
                                     .dotStep = 0.1,
                                     .amtCap = 12,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::critChance,
                                     .augmentId = "critChance",
                                     .label = "Critical strike",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 25,
                                     .maxBuild = 100,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 12,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::lifesteal,
                                     .augmentId = "lifesteal",
                                     .label = "Lifesteal",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 10,
                                     .maxBuild = 80,
                                     .amtStep = 1,
                                     .dotStep = 0.5,
                                     .amtCap = 15,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::kineticPen,
                                     .augmentId = "kineticPen",
                                     .label = "Plating penetration",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 15,
                                     .maxBuild = 60,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 15,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::techPen,
                                     .augmentId = "techPen",
                                     .label = "Firewall penetration",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 15,
                                     .maxBuild = 60,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 15,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::maxIntegrity,
                                     .augmentId = "integrity",
                                     .label = "Max integrity",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 1000,
                                     .maxBuild = 6000,
                                     .amtStep = 0.02,
                                     .dotStep = 0.02,
                                     .amtCap = 0.6,
                                     .classic = true}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::regen,
                                     .augmentId = "integrityRegen",
                                     .label = "Integrity regen",
                                     .unit = "/s",
                                     .dim = StatDimension::rate,
                                     .ref = 5,
                                     .maxBuild = 150,
                                     .amtStep = 1,
                                     .dotStep = 0.5,
                                     .amtCap = 40,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::plating,
                                     .augmentId = "plating",
                                     .label = "Plating",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 50,
                                     .maxBuild = 750,
                                     .amtStep = 0.1,
                                     .dotStep = 0.1,
                                     .amtCap = 5,
                                     .classic = true}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::firewall,
                                     .augmentId = "firewall",
                                     .label = "Firewall",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 50,
                                     .maxBuild = 750,
                                     .amtStep = 0.1,
                                     .dotStep = 0.1,
                                     .amtCap = 5,
                                     .classic = true}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::radius,
                                     .augmentId = "chassis",
                                     .label = "Chassis size",
                                     .unit = "m",
                                     .dim = StatDimension::length,
                                     .ref = 0.5,
                                     .maxBuild = 1.5,
                                     .amtStep = 10,
                                     .dotStep = 5,
                                     .amtCap = 300,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::resilience,
                                     .augmentId = "resilience",
                                     .label = "Control resilience",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 20,
                                     .maxBuild = 80,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 15,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::healPower,
                                     .augmentId = "healPower",
                                     .label = "Heal & shield power",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 20,
                                     .maxBuild = 80,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 15,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::moveSpeed,
                                     .augmentId = "mobility",
                                     .label = "Move speed",
                                     .unit = "m/s",
                                     .dim = StatDimension::speed,
                                     .ref = 5,
                                     .maxBuild = 15,
                                     .amtStep = 2,
                                     .dotStep = 1,
                                     .amtCap = 40,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::visionRange,
                                     .augmentId = "vision",
                                     .label = "Vision range",
                                     .unit = "m",
                                     .dim = StatDimension::length,
                                     .ref = 15,
                                     .maxBuild = 26,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 20,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::compute,
                                     .augmentId = "compute",
                                     .label = "Compute",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 100,
                                     .maxBuild = 1500,
                                     .amtStep = 0.1,
                                     .dotStep = 0.1,
                                     .amtCap = 5,
                                     .classic = true}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::bandwidth,
                                     .augmentId = "bandwidth",
                                     .label = "Bandwidth",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 500,
                                     .maxBuild = 1500,
                                     .amtStep = 0.02,
                                     .dotStep = 0.01,
                                     .amtCap = 0.6,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::bandwidthRegen,
                                     .augmentId = "bandwidthRegen",
                                     .label = "Bandwidth regen",
                                     .unit = "/s",
                                     .dim = StatDimension::rate,
                                     .ref = 5,
                                     .maxBuild = 80,
                                     .amtStep = 1,
                                     .dotStep = 0.5,
                                     .amtCap = 40,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::energy,
                                     .augmentId = "energy",
                                     .label = "Energy",
                                     .unit = "",
                                     .dim = StatDimension::points,
                                     .ref = 100,
                                     .maxBuild = 500,
                                     .amtStep = 0.05,
                                     .dotStep = 0.02,
                                     .amtCap = 3,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::energyRegen,
                                     .augmentId = "energyRegen",
                                     .label = "Energy regen",
                                     .unit = "/s",
                                     .dim = StatDimension::rate,
                                     .ref = 15,
                                     .maxBuild = 100,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 20,
                                     .classic = false}),
      base::make<BodyScaleStatSpec>({.key = BodyScaleKey::rechargeHaste,
                                     .augmentId = "rechargeHaste",
                                     .label = "Recharge haste",
                                     .unit = "%",
                                     .dim = StatDimension::pct,
                                     .ref = 20,
                                     .maxBuild = 100,
                                     .amtStep = 0.5,
                                     .dotStep = 0.2,
                                     .amtCap = 15,
                                     .classic = false}),
  };
  return value;
}

base::Record<base::Ref<BodyScaleStatSpec>, BodyScaleKey> BODY_SCALE_MAP() {
  static thread_local const base::Record<base::Ref<BodyScaleStatSpec>, BodyScaleKey> value = [] {
    const base::Record<base::Ref<BodyScaleStatSpec>, BodyScaleKey> m;
    for (const auto& s : BODY_SCALE_STATS()) m.set(s->key, s);
    return m;
  }();
  return value;
}

base::Array<BodyScaleKey> BODY_SCALE_KEYS() {
  static thread_local const base::Array<BodyScaleKey> value = BODY_SCALE_STATS().map([](base::Ref<BodyScaleStatSpec> s) { return s->key; });
  return value;
}

base::Array<std::string> AMOUNT_KEYS() {
  static thread_local const base::Array<std::string> value = {
      "flat",        "weaponPower",     "compute",     "maxIntegrity", "plating",        "firewall", "perStack",    "perMetre",      "fireRate",
      "attackRange", "projectileSpeed", "critChance",  "lifesteal",    "kineticPen",     "techPen",  "regen",       "radius",        "resilience",
      "healPower",   "moveSpeed",       "visionRange", "bandwidth",    "bandwidthRegen", "energy",   "energyRegen", "rechargeHaste",
  };
  return value;
}

base::Set<std::string> AMOUNT_KEY_SET() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(AMOUNT_KEYS());
  return value;
}

base::Set<std::string> BODY_SCALE_KEY_SET() {
  static thread_local const base::Set<std::string> value =
      base::Set<std::string>::from(BODY_SCALE_KEYS().map([](BodyScaleKey k) { return base::str(k); }));
  return value;
}

/** Allocates a fresh zero-initialised Amount carrying all 26 keys (monomorphic shape for V8). */
base::Ref<Amount> emptyAmount() {
  return base::make<Amount>({
      .flat = 0,
      .weaponPower = 0,
      .compute = 0,
      .maxIntegrity = 0,
      .plating = 0,
      .firewall = 0,
      .perStack = 0,
      .perMetre = 0,
      .fireRate = 0,
      .attackRange = 0,
      .projectileSpeed = 0,
      .critChance = 0,
      .lifesteal = 0,
      .kineticPen = 0,
      .techPen = 0,
      .regen = 0,
      .radius = 0,
      .resilience = 0,
      .healPower = 0,
      .moveSpeed = 0,
      .visionRange = 0,
      .bandwidth = 0,
      .bandwidthRegen = 0,
      .energy = 0,
      .energyRegen = 0,
      .rechargeHaste = 0,
  });
}

/** True if an Amount has any non-zero flat, stat-scaling, or contextual part. */
bool amountHasValue(base::Ref<Amount> a) {
  for (double i = 0; i < AMOUNT_KEYS().length(); i++) {
    if (base::field<double>(a, AMOUNT_KEYS()[i]) > 0) return true;
  }
  return false;
}

/** Compiler upper bound for a single part of an Amount parameter: an engineering limit, not a rule. */
double amountPartMax(std::string key) {
  return key == "flat" || key == "perStack" || key == "perMetre" ? AMOUNT_LIMIT : AMOUNT_COEFFICIENT_LIMIT;
}

/** Reads any of the 23 body stats from a Standing snapshot. */
double readStandingStat(base::Ref<Standing> s, BodyScaleKey key) {
  switch (key) {
    case BodyScaleKey::weaponPower:
      return s->weaponPower;
    case BodyScaleKey::fireRate:
      return s->fireRate;
    case BodyScaleKey::attackRange:
      return s->attackRange;
    case BodyScaleKey::projectileSpeed:
      return s->projectileSpeed;
    case BodyScaleKey::critChance:
      return s->critChance;
    case BodyScaleKey::lifesteal:
      return s->lifesteal;
    case BodyScaleKey::kineticPen:
      return s->kineticPen;
    case BodyScaleKey::techPen:
      return s->techPen;
    case BodyScaleKey::maxIntegrity:
      return s->integrity;
    case BodyScaleKey::regen:
      return s->regen;
    case BodyScaleKey::plating:
      return s->plating;
    case BodyScaleKey::firewall:
      return s->firewall;
    case BodyScaleKey::radius:
      return s->radius;
    case BodyScaleKey::resilience:
      return s->resilience;
    case BodyScaleKey::healPower:
      return s->healPower;
    case BodyScaleKey::moveSpeed:
      return s->moveSpeed;
    case BodyScaleKey::visionRange:
      return s->visionRange;
    case BodyScaleKey::compute:
      return s->compute;
    case BodyScaleKey::bandwidth:
      return s->bandwidth;
    case BodyScaleKey::bandwidthRegen:
      return s->bandwidthRegen;
    case BodyScaleKey::energy:
      return s->energy;
    case BodyScaleKey::energyRegen:
      return s->energyRegen;
    case BodyScaleKey::rechargeHaste:
      return s->rechargeHaste;
  }
}

/**
 * Reads any of the 23 body stats from an Entity for scaling.
 * Structural rule (Feedback): ALL scaling reads purchased base stats only (regulation Operative + purchased Augments,
 * strictly non-negative), never temporary/standing buffs, debuffs, stances, steals, lifesteal statuses, haste, or boosts.
 */
double readEntityStat(base::Ref<Entity> e, BodyScaleKey key, double tickRate) {
  switch (key) {
    case BodyScaleKey::weaponPower:
      return base::max(0, e->baseAtkDamage);
    case BodyScaleKey::fireRate:
      return base::max(0, e->baseAps);
    case BodyScaleKey::attackRange:
      return base::max(0, e->atkRange);
    case BodyScaleKey::projectileSpeed:
      return base::max(0, e->projSpeed * tickRate);
    case BodyScaleKey::critChance:
      return base::max(0, e->critChance * 100);
    case BodyScaleKey::lifesteal:
      return base::max(0, e->baseLifesteal * 100);
    case BodyScaleKey::kineticPen:
      return base::max(0, e->kineticPen * 100);
    case BodyScaleKey::techPen:
      return base::max(0, e->techPen * 100);
    case BodyScaleKey::maxIntegrity:
      return base::max(0, e->maxHp);
    case BodyScaleKey::regen:
      return base::max(0, e->baseRegen * tickRate);
    case BodyScaleKey::plating:
      return base::max(0, e->basePlating);
    case BodyScaleKey::firewall:
      return base::max(0, e->baseFirewall);
    case BodyScaleKey::radius:
      return base::max(0, e->radius);
    case BodyScaleKey::resilience:
      return base::max(0, e->resilience);
    case BodyScaleKey::healPower:
      return base::max(0, e->healPower * 100);
    case BodyScaleKey::moveSpeed:
      return base::max(0, e->baseSpeed * tickRate);
    case BodyScaleKey::visionRange:
      return base::max(0, e->vision);
    case BodyScaleKey::compute:
      return base::max(0, e->baseCompute);
    case BodyScaleKey::bandwidth:
      return base::max(0, e->bwMax);
    case BodyScaleKey::bandwidthRegen:
      return base::max(0, e->bwRegen * tickRate);
    case BodyScaleKey::energy:
      return base::max(0, e->enMax);
    case BodyScaleKey::energyRegen:
      return base::max(0, e->enRegen * tickRate);
    case BodyScaleKey::rechargeHaste:
      return base::max(0, e->baseRechargeHaste * 100);
  }
}

/**
 * Upper bound on the body-stat-scaled portion of an Amount relative to its `flat` base: five times the base
 * plus a floor (the parameter's reference `max` for small parameters). Strictly rising in `flat` and without a
 * ceiling of its own, so a small-flat spell cannot explode from scaling alone, and a spell whose base is bought
 * up scales as far as its owner pays.
 */
double amountScaledCap(double flat, double max) {
  return base::max(0, flat) * 5 + base::min(max, 350);
}

/** Clamps the sum of body-stat scaling terms on an Amount to its hard relative cap. */
double capAmountScaled(base::Ref<Amount> a, double scaledPart, double max) {
  if (scaledPart <= 0) return 0;
  return base::min(scaledPart, amountScaledCap(a->flat, max));
}

/** Counts body-stat scaling parts on one compiled node (non-zero body-stat Amount parts + `node.scales` entries). */
double countNodeScaleParts(base::Ref<CNode> n) {
  double count = 0;
  const auto amt = n->p.get("amount").orElse(base::Json{});
  if (amt.truthy() && amt.typeOf() == "object") {
    const auto rec = amt.isArray() ? base::JsonObject{} : amt.asObject();
    for (double k = 0; k < BODY_SCALE_KEYS().length(); k++) {
      if (rec.get(base::str(BODY_SCALE_KEYS()[k])).orElse(0).asNumber() > 0) count++;
    }
  }
  if (n->scales) {
    for (const auto& pName : n->scales->keys()) {
      const auto terms = n->scales->get(pName);
      if (!terms) continue;
      for (const auto& sk : terms->keys()) {
        if (terms->get(sk).orElse(0) > 0) count++;
      }
    }
  }
  return count;
}

/** Counts body-stat scaling parts on one compiled Program (non-zero body-stat Amount parts + `node.scales` entries). */
double countProgramScaleParts(base::Array<base::Ref<CNode>> nodes) {
  double count = 0;
  for (double i = 0; i < nodes.length(); i++) count += countNodeScaleParts(nodes[i]);
  return count;
}

// ---- Scalable numeric parameters & natural caps -----------------------------------------------------------------

base::Record<double> BUFF_STAT_CAP() {
  static thread_local const base::Record<double> value = {
      {"weaponPower", 1000}, {"plating", 500}, {"firewall", 500}, {"fireRate", 3}, {"regen", 100}};
  return value;
}

static base::Set<std::string> NON_SCALABLE_CATEGORIES() {
  static thread_local const base::Set<std::string> value = {"root", "charges", "source", "cost", "recast", "stage", "trigger", "condition"};
  return value;
}

/** Specific numeric parameters that are structural counts, drawbacks, delays, or caps rather than valued effect magnitudes. */
static base::Set<std::string> NON_SCALABLE_PARAMS() {
  static thread_local const base::Set<std::string> value = {
      "del.delay.seconds",
      "del.delay.repeat",
      "del.delay.interval",
      "del.circle.delay",
      "del.chain.delay",
      "del.chain.jumps",
      "del.split.count",
      "del.split.speed",
      "del.target_enemy.speed",
      "del.attack.count",
      "hit.pierce.max",
      "hit.bounce.bounces",
      "hit.stick.delay",
      "dmg.direct.pctCap",
      "dmg.dot.pctCap",
      "dmg.dot.interval",
      "cc.stun.perMetre",
      "cc.stun.maxSeconds",
      "cc.knockback.speed",
      "cc.pull.gap",
      "cc.pull.speed",
      "cc.tether.seconds",
      "def.heal.seconds",
      "def.revive.delay",
      "def.evasion.hits",
      "def.spell_shield.charges",
      "st.buff.perStack",
      "st.debuff.perStack",
      "frm.stance.tradeAmount",
      "stk.stack.add",
      "stk.stack.max",
      "stk.stack.threshold",
      "cd.reset.charges",
      "vis.camouflage.detectRadius",
      "vis.remote_view.maxActive",
      "wld.trap.arm",
      "wld.trap.revealRange",
      "wld.trap.maxActive",
      "wld.sensor.count",
      "wld.sensor.orbitSeconds",
      "wld.turret.maxActive",
      "wld.pet.maxActive",
      "wld.clone.damageTakenMul",
      "wld.zone.interval",
      "ter.brush.maxActive",
  };
  return value;
}

static base::Set<std::string> ZERO_IS_INDESTRUCTIBLE() {
  static thread_local const base::Set<std::string> value = {
      "def.projectile_block.integrity",
      "wld.trap.integrity",
      "wld.wall.integrity",
      "wld.enclosure.integrity",
  };
  return value;
}

static base::Set<std::string> HELD_SECONDS_SET() {
  static thread_local const base::Set<std::string> value = {
      "st.buff",     "st.debuff", "st.boost",  "st.heal_reduction", "vis.camouflage",   "def.lifesteal", "def.spell_shield", "def.damage_reduction",
      "def.evasion", "cc.slow",   "cc.ground", "mob.haste",         "mob.terrain_pass", "frm.stance",    "stk.stack",        "wld.zone",
  };
  return value;
}

static base::Set<std::string> CAST_RANGE_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "del.circle", "wld.trap",  "def.projectile_block", "vis.remote_view", "wld.turret", "wld.wall", "wld.enclosure", "wld.pickup",
      "wld.smoke",  "ter.brush", "cc.time_stop",
  };
  return value;
}

static base::Set<std::string> PROTECTED_DURATION_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "def.invulnerable", "def.stasis",    "def.untargetable", "def.health_floor", "def.damage_reduction",
      "def.revive",       "def.cc_immune", "vis.stealth",      "vis.true_sight",
  };
  return value;
}

/** Natural upper cap for a numeric parameter, respecting per-stat caps on st.buff, st.debuff, and frm.stance. */
double numericParamCap(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p) {
  if ((blockId == "st.buff" || blockId == "st.debuff") && key == "amount" && p.get("stat").orElse(base::Json{}).isString()) {
    return BUFF_STAT_CAP().get(p["stat"].asString()).orElse(ps->max);
  }
  if (blockId == "frm.stance" && key == "gainAmount" && p.get("gainStat").orElse(base::Json{}).isString()) {
    return BUFF_STAT_CAP().get(p["gainStat"].asString()).orElse(ps->max);
  }
  return ps->max;
}

/**
 * Hard upper bound on a scaled numeric parameter relative to its purchased base value (invariant: Scaling).
 * Protected/control durations cap at 1.75x base; percentages/shares/thresholds at 1.8x base; control displacements
 * at 2.0x base; all other valued durations, sizes, ranges, speeds, and buff amounts at 2.5x base.
 */
double scaledParamCap(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p,
                      base::Opt<double> baseOverride) {
  const double nat = numericParamCap(blockId, key, ps, p);
  const double base_ = baseOverride.has() ? *baseOverride : p.get(key).orElse(base::Json{}).isNumber() ? p[key].asNumber() : ps->def.orElse(ps->min);
  if (base_ <= 0) return base::min(nat, base::max(ps->min, 0));
  double mul = 2.5;
  if (key == "seconds" || ps->unit == "s") {
    mul = base::startsWith(blockId, "cc.") || PROTECTED_DURATION_BLOCKS().has(blockId) ? 1.75 : 2.5;
  } else if (key == "pct" || key == "threshold" || key == "falloff" || ps->unit == "share") {
    mul = 1.8;
  } else if ((blockId == "cc.pull" || blockId == "cc.knockback") && key == "distance") {  // NOLINT(bugprone-branch-clone)
    mul = 2.0;
  } else if (blockId == "mob.grapple" && key == "range") {
    mul = 2.0;
  }
  return base::min(nat, base::max(ps->min, base_ * mul));
}

/** True if parameter `key` of `blockId` supports universal stat scaling via `node.scale[key]`. */
bool isScalableNumberParam(std::string blockId, std::string category, std::string key, ParamSpec ps, base::Record<base::Json> p, bool atCast,
                           bool inHeld) {
  const auto psNumber = ps.tryAs<ParamSpecNumber>();
  if (!psNumber) return false;
  if (NON_SCALABLE_CATEGORIES().has(category)) return false;
  if (psNumber->integer.orElse(false) && !(blockId == "del.cone" && key == "angle")) return false;
  const auto full = base::cat(blockId, ".", key);
  if (NON_SCALABLE_PARAMS().has(full)) return false;
  const double base_ = p.get(key).orElse(base::Json{}).isNumber() ? p[key].asNumber() : psNumber->def.orElse(psNumber->min);
  if (ZERO_IS_INDESTRUCTIBLE().has(full) && base_ == 0) return false;
  if (base_ <= 0) return false;
  if (key == "seconds" && inHeld && HELD_SECONDS_SET().has(blockId)) return false;
  if (blockId == "stk.stack" && key == "seconds" && p.get("op").orElse(base::Json{}) == "consume") return false;
  if (blockId == "hit.pierce" && key == "falloff" && (p.get("max").orElse(base::Json{}).isNumber() ? p["max"].asNumber() : 5) <= 1) return false;
  if ((blockId == "dmg.direct" || blockId == "dmg.dot") && key == "pct" && (p.get("pctOf").orElse(base::Json{}).isNullish() || p["pctOf"] == "none"))
    return false;
  if (key == "range" && CAST_RANGE_BLOCKS().has(blockId)) {
    if (!atCast) return false;
    if (blockId == "def.projectile_block" && p.get("follow").orElse(base::Json{}) == true) return false;
  }
  return true;
}

/** Legal upper bound for a scaling coefficient on a numeric parameter (bounded by the relative scaling cap). */
double scaleCoeffMax(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, BodyScaleKey statKey, base::Record<base::Json> p) {
  const double cap = scaledParamCap(blockId, key, ps, p);
  const double ref = BODY_SCALE_MAP()[statKey]->ref;
  const double raw = (cap * 2) / base::max(0.1, ref);
  return base::max(0.01, base::round(raw * 1000000) / 1000000);
}

/** Evaluates one numeric parameter with its scaling terms against `read(statKey)` and clamps to `[ps.min, scaledParamCap]`. */
double evalScaledParam(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p,
                       base::Opt<base::Record<double, BodyScaleKey>> terms, base::Fn<double(BodyScaleKey)> read) {
  const double base_ = p.get(key).orElse(base::Json{}).isNumber() ? p[key].asNumber() : ps->def.orElse(ps->min);
  if (!terms) return base_;
  double total = base_;
  for (const auto& statKey : terms->keys()) {
    const auto c = terms->get(statKey);
    if (c.has() && *c > 0) total += *c * base::max(0, read(statKey));
  }
  const double cap = scaledParamCap(blockId, key, ps, p, base_);
  double clamped = base::min(cap, base::max(ps->min, total));
  if (ps->integer.orElse(false)) clamped = base::round(clamped);
  return clamped;
}

/** Returns a shallow node copy with scaled numeric parameters resolved strictly against purchased base stats. */
base::Ref<CNode> resolveScaledNodeForEntity(base::Ref<CNode> n, base::Ref<Entity> owner, double tickRate) {
  const auto scales = n->scales;
  if (!scales) return n;
  const auto nextP = n->p.clone();
  for (const auto& key : scales->keys()) {
    const auto ps = n->spec->params.get(key);
    if (!ps.has() || !(*ps).is<ParamSpecNumber>()) continue;
    nextP.set(key, evalScaledParam(n->block, key, (*ps).as<ParamSpecNumber>(), n->p, scales->get(key),
                                   [&](BodyScaleKey k) { return readEntityStat(owner, k, tickRate); }));
  }
  const auto copy = base::make<CNode>(*n);
  copy->p = nextP;
  return copy;
}

/** Effective stat value used in pricing when a stat starts at 0 at Lv 0 (keeps scaling steps strictly monotonic from Lv 0). */
double pricingStatValue(base::Ref<Standing> stats, base::Ref<Rules> rules, BodyScaleKey key) {
  const double val = readStandingStat(stats, key);
  if (val > 0) return val;
  const auto aug = rules->augments.get(BODY_SCALE_MAP()[key]->augmentId);
  return aug ? 0.5 * aug->perLevel : 0;
}

/** Normalized scaling-potential weight of all scaling terms on one node (strictly positive & linear in every coefficient). */
double nodeScalePotential(base::Ref<CNode> n) {
  const auto scales = n->scales;
  if (!scales) return 0;
  double sum = 0;
  for (const auto& key : scales->keys()) {
    const auto ps = n->spec->params.get(key);
    if (!ps.has() || !(*ps).is<ParamSpecNumber>()) continue;
    const double cap = scaledParamCap(n->block, key, (*ps).as<ParamSpecNumber>(), n->p);
    const auto span = base::max(1e-6, cap - (*ps).as<ParamSpecNumber>()->min);
    const auto terms = scales->get(key);
    if (!terms) continue;
    for (const auto& sk : terms->keys()) {
      const auto c = terms->get(sk);
      if (c.has() && *c > 0) sum += (*c * BODY_SCALE_MAP()[sk]->ref) / span;
    }
  }
  return sum;
}

/** Normalized scaling-potential weight for the 18 non-classic body stat keys on an Amount (leaves classic 5 keys untouched). */
double amountScalePotential(base::Ref<Amount> a, double max) {
  double sum = 0;
  const auto norm = base::max(50, base::min(500, max * 0.1));
  for (double i = 0; i < BODY_SCALE_STATS().length(); i++) {
    const auto s = BODY_SCALE_STATS()[i];
    if (s->classic) continue;
    const auto c = base::field<double>(a, base::str(s->key));
    if (c > 0) sum += (c * s->ref) / norm;
  }
  return sum;
}

/** Returns a shallow node copy with scaled numeric parameters resolved for pricing against `stats`. */
base::Ref<CNode> resolveScaledNodeForPricing(base::Ref<CNode> n, base::Ref<Standing> stats, base::Ref<Rules> rules) {
  const base::Opt<NodeScaleMap> scales = n->scales;
  if (!scales) return n;
  const base::Record<base::Json> nextP = n->p.clone();
  for (const auto& key : scales->keys()) {
    const auto ps = n->spec->params.get(key);
    if (!ps.has() || !(*ps).is<ParamSpecNumber>()) continue;
    nextP.set(key, evalScaledParam(n->block, key, (*ps).as<ParamSpecNumber>(), n->p, scales->get(key),
                                   [&](BodyScaleKey k) { return pricingStatValue(stats, rules, k); }));
  }
  const auto copy = base::make<CNode>(*n);
  copy->p = nextP;
  return copy;
}

}  // namespace cl::sim
