// Single source of truth for universal stat scaling across all 23 body stats:
// Amount parts, node-level `scale` maps on valued numeric parameters, bounds, live evaluation, and pricing evaluation.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/rules.h"
#include "sim/programs/types.h"

namespace cl::sim {

struct Entity;
struct Standing;

/** Every purchasable body stat that any valued Program parameter can scale from. */
CL_ENUM(BodyScaleKey, weaponPower, fireRate, attackRange, projectileSpeed, critChance, lifesteal, kineticPen, techPen, maxIntegrity, regen, plating,
        firewall, radius, resilience, healPower, moveSpeed, visionRange, compute, bandwidth, bandwidthRegen, energy, energyRegen, rechargeHaste);

CL_ENUM(ScaleKey, weaponPower, fireRate, attackRange, projectileSpeed, critChance, lifesteal, kineticPen, techPen, maxIntegrity, regen, plating,
        firewall, radius, resilience, healPower, moveSpeed, visionRange, compute, bandwidth, bandwidthRegen, energy, energyRegen, rechargeHaste,
        perStack, perMetre);

CL_ENUM(StatDimension, points, pct, rate, length, speed);

struct BodyScaleStatSpec {
  BodyScaleKey key;
  std::string augmentId;
  std::string label;
  std::string unit;
  StatDimension dim;
  /** Typical mid-match magnitude, used to derive sensible catalogue step sizes and caps. */
  double ref;
  /**
   * Value at regulation base plus the reference Augment level (for estimates such as whether a scaled periodic true sight
   * reaches its interval). Levels go beyond it.
   */
  double maxBuild;
  /** Default step size when scaling an Amount (damage/heal/shield) parameter. */
  double amtStep;
  /** Smaller step size when scaling a per-second Amount (dmg.dot). */
  double dotStep;
  /** Reference coefficient on an Amount parameter: what editors and the search treat as a full investment. No cap. */
  double amtCap;
  /** True for the five classic Amount keys whose pricing stays untouched when `scale` is absent. */
  bool classic;
};
CL_FIELDS(BodyScaleStatSpec, key, augmentId, label, unit, dim, ref, maxBuild, amtStep, dotStep, amtCap, classic);

base::Array<base::Ref<BodyScaleStatSpec>> BODY_SCALE_STATS();

/** Hard build-wide budget of body-stat scaling parts across all Amounts and `node.scale` maps (invariant: Scaling). */
inline constexpr double MAX_BUILD_SCALE_PARTS = 24;

/** Hard per-parameter limit of distinct body stats scaling one Amount or numeric parameter. */
inline constexpr double MAX_PARAM_SCALE_PARTS = 3;

base::Record<base::Ref<BodyScaleStatSpec>, BodyScaleKey> BODY_SCALE_MAP();

base::Array<BodyScaleKey> BODY_SCALE_KEYS();

/** Canonical key order for Amount JSON objects (preserving the classic 8 keys first, followed by the 18 added body stats). */
base::Array<std::string> AMOUNT_KEYS();

base::Set<std::string> AMOUNT_KEY_SET();

base::Set<std::string> BODY_SCALE_KEY_SET();

/** Node-level parameter scaling map: paramName -> { statKey -> coefficient }. */
using NodeScaleMap = base::Record<base::Record<double, BodyScaleKey>>;

/** Allocates a fresh zero-initialised Amount carrying all 26 keys (monomorphic shape for V8). */
base::Ref<Amount> emptyAmount();

/** True if an Amount has any non-zero flat, stat-scaling, or contextual part. */
bool amountHasValue(base::Ref<Amount> a);

/**
 * Engineering limits of an Amount, far above anything a wallet pays for. Bought amounts and their scalings have
 * no rule cap: the price of the build is what bounds them. The limits only keep the
 * numbers finite and small enough for the wire.
 */
inline constexpr double AMOUNT_LIMIT = 1'000'000;

inline constexpr double AMOUNT_COEFFICIENT_LIMIT = 10'000;

/** Compiler upper bound for a single part of an Amount parameter: an engineering limit, not a rule. */
double amountPartMax(std::string key);

/** Reads any of the 23 body stats from a Standing snapshot. */
double readStandingStat(base::Ref<Standing> s, BodyScaleKey key);

/**
 * Reads any of the 23 body stats from an Entity for scaling.
 * Structural rule (Feedback): ALL scaling reads purchased base stats only (regulation Operative + purchased Augments,
 * strictly non-negative), never temporary/standing buffs, debuffs, stances, steals, lifesteal statuses, haste, or boosts.
 */
double readEntityStat(base::Ref<Entity> e, BodyScaleKey key, double tickRate);

/**
 * Upper bound on the body-stat-scaled portion of an Amount relative to its `flat` base: five times the base
 * plus a floor (the parameter's reference `max` for small parameters). Strictly rising in `flat` and without a
 * ceiling of its own, so a small-flat spell cannot explode from scaling alone, and a spell whose base is bought
 * up scales as far as its owner pays.
 */
double amountScaledCap(double flat, double max);

/** Clamps the sum of body-stat scaling terms on an Amount to its hard relative cap. */
double capAmountScaled(base::Ref<Amount> a, double scaledPart, double max);

/** Counts body-stat scaling parts on one compiled node (non-zero body-stat Amount parts + `node.scales` entries). */
double countNodeScaleParts(base::Ref<CNode> n);

/** Counts body-stat scaling parts on one compiled Program (non-zero body-stat Amount parts + `node.scales` entries). */
double countProgramScaleParts(base::Array<base::Ref<CNode>> nodes);

/** Largest sensible change per stat for st.buff, st.debuff, and frm.stance (matches blocks/def.ts; compute is Augment-only). */
base::Record<double> BUFF_STAT_CAP();

/** Natural upper cap for a numeric parameter, respecting per-stat caps on st.buff, st.debuff, and frm.stance. */
double numericParamCap(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p);

/**
 * Hard upper bound on a scaled numeric parameter relative to its purchased base value (invariant: Scaling).
 * Protected/control durations cap at 1.75x base; percentages/shares/thresholds at 1.8x base; control displacements
 * at 2.0x base; all other valued durations, sizes, ranges, speeds, and buff amounts at 2.5x base.
 */
double scaledParamCap(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p,
                      base::Opt<double> baseOverride = base::none);

/** True if parameter `key` of `blockId` supports universal stat scaling via `node.scale[key]`. */
bool isScalableNumberParam(std::string blockId, std::string category, std::string key, ParamSpec ps, base::Record<base::Json> p, bool atCast,
                           bool inHeld);

/** Legal upper bound for a scaling coefficient on a numeric parameter (bounded by the relative scaling cap). */
double scaleCoeffMax(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, BodyScaleKey statKey, base::Record<base::Json> p);

/** Evaluates one numeric parameter with its scaling terms against `read(statKey)` and clamps to `[ps.min, scaledParamCap]`. */
double evalScaledParam(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p,
                       base::Opt<base::Record<double, BodyScaleKey>> terms, base::Fn<double(BodyScaleKey)> read);

/** Returns a shallow node copy with scaled numeric parameters resolved strictly against purchased base stats. */
base::Ref<CNode> resolveScaledNodeForEntity(base::Ref<CNode> n, base::Ref<Entity> owner, double tickRate);

/** Effective stat value used in pricing when a stat starts at 0 at Lv 0 (keeps scaling steps strictly monotonic from Lv 0). */
double pricingStatValue(base::Ref<Standing> stats, base::Ref<Rules> rules, BodyScaleKey key);

/** Normalized scaling-potential weight of all scaling terms on one node (strictly positive & linear in every coefficient). */
double nodeScalePotential(base::Ref<CNode> n);

/** Normalized scaling-potential weight for the 18 non-classic body stat keys on an Amount (leaves classic 5 keys untouched). */
double amountScalePotential(base::Ref<Amount> a, double max);

/** Returns a shallow node copy with scaled numeric parameters resolved for pricing against `stats`. */
base::Ref<CNode> resolveScaledNodeForPricing(base::Ref<CNode> n, base::Ref<Standing> stats, base::Ref<Rules> rules);

}  // namespace cl::sim
