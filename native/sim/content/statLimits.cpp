// What a number of Augment levels is worth. Levels have no cap (a player may keep buying only fire rate for
// good; it just gets more and more expensive): every level adds `perLevel`,
// and the price of the build follows the stat as before. A few stats have a limit the simulation or a rule sets
// (an attack interval of whole ticks, a share of 100 %, a body that still fits through the map's narrowest
// passage). Those do not refuse levels either: near the limit the value saturates smoothly towards it.
//
// `maxLevel` in the balance data is no cap any more. It is the reference level of a stat: the range the balance
// was measured on, up to which a level always gives its full step.
#include "sim/content/statLimits.h"

namespace cl::sim {

namespace {
struct LimitOfResult;
}  // namespace

static base::Opt<base::Ref<LimitOfResult>> limitOf(base::Ref<Rules> rules, AugmentStat stat);

/**
 * `x` up to `knee` unchanged, beyond it rising ever more slowly towards `limit` without reaching it. Smooth at
 * the knee (slope 1 on both sides). A rational curve: the rules core uses no transcendental functions, so that
 * replays agree on every machine.
 */
double saturate(double x, double knee, double limit) {
  if (x <= knee) return x;
  const double span = limit - knee;
  if (span <= 0) return knee;
  const double over = x - knee;
  return knee + (span * over) / (span + over);
}

namespace {

struct LimitOfResult {
  double limit;
  double base_;
};
CL_FIELDS(LimitOfResult, limit, base_);

}  // namespace

/** The largest value each limited stat can come close to (totals, in the unit of the stat), or undefined. */
static base::Opt<base::Ref<LimitOfResult>> limitOf(base::Ref<Rules> rules, AugmentStat stat) {
  switch (stat) {
    // An attack every second tick at the most: the attack interval is whole ticks, and one tick is its floor.
    case AugmentStat::attacksPerSecond:
      return base::make<LimitOfResult>({.limit = rules->tickRate / 2, .base_ = rules->operativeAttacksPerSecond});
    // Half a metre a tick: bodies and walls are checked once per tick.
    case AugmentStat::moveSpeed:
      return base::make<LimitOfResult>({.limit = rules->tickRate / 2, .base_ = rules->operativeSpeedPerSecond});
    case AugmentStat::attackRange:
      return base::make<LimitOfResult>({.limit = 30, .base_ = rules->operative->attack->range});
    // Vision sizes the search radius of every sight check in the match.
    case AugmentStat::visionRange:
      return base::make<LimitOfResult>({.limit = 30, .base_ = rules->operative->vision});
    // The widest body that still passes District's narrowest passage (spec v3 section 6).
    case AugmentStat::radius:
      return base::make<LimitOfResult>({.limit = 1.25, .base_ = rules->operative->radius});
    case AugmentStat::critChance:
      return base::make<LimitOfResult>({.limit = 100, .base_ = 0});
    case AugmentStat::lifesteal:
      return base::make<LimitOfResult>({.limit = 80, .base_ = 0});
    case AugmentStat::kineticPen:  // NOLINT(bugprone-branch-clone)
      return base::make<LimitOfResult>({.limit = 60, .base_ = 0});
    case AugmentStat::techPen:
      return base::make<LimitOfResult>({.limit = 60, .base_ = 0});
    case AugmentStat::resilience:
      return base::make<LimitOfResult>({.limit = 80, .base_ = 0});
    case AugmentStat::healPower:  // NOLINT(bugprone-branch-clone)
      return base::make<LimitOfResult>({.limit = 200, .base_ = 0});
    case AugmentStat::rechargeHaste:
      return base::make<LimitOfResult>({.limit = 200, .base_ = 0});
    default:
      return base::none;
  }
}

/**
 * What `level` levels of an Augment add to its stat. Full steps up to the reference level and at least up to
 * half of the room a limit leaves; from there the bonus saturates towards the limit. Stats without a limit grow
 * by full steps for good.
 */
double augmentBonus(base::Ref<Rules> rules, base::Ref<AugmentData> a, double level) {
  const double nominal = level * a->perLevel;
  const auto l = limitOf(rules, a->stat);
  if (!l) return nominal;
  const double room = base::max(0, l->limit - l->base_);
  const double knee = base::min(room, base::max(a->maxLevel * a->perLevel, room / 2));
  return saturate(nominal, knee, room);
}

/**
 * How many full steps a bonus amounts to: what a second number that comes with each level (the Integrity of a
 * chassis level) is counted by, so that it saturates together with the stat itself.
 */
double fullSteps(base::Ref<AugmentData> a, double level, double bonus) {
  if (a->perLevel <= 0 || bonus == level * a->perLevel) return level;
  return base::round((bonus / a->perLevel) * 1e6) / 1e6;
}

/** The largest value a limited stat can come close to at any level, or undefined for a stat without a limit. */
base::Opt<double> statLimit(base::Ref<Rules> rules, AugmentStat stat) {
  const auto l = limitOf(rules, stat);
  return l ? base::Opt<double>(l->limit) : base::none;
}

}  // namespace cl::sim
