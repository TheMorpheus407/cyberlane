// What a number of Augment levels is worth. Levels have no cap (a player may keep buying only fire rate for
// good; it just gets more and more expensive): every level adds `perLevel`,
// and the price of the build follows the stat as before. A few stats have a limit the simulation or a rule sets
// (an attack interval of whole ticks, a share of 100 %, a body that still fits through the map's narrowest
// passage). Those do not refuse levels either: near the limit the value saturates smoothly towards it.
//
// `maxLevel` in the balance data is no cap any more. It is the reference level of a stat: the range the balance
// was measured on, up to which a level always gives its full step.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"

namespace cl::sim {

/** Engineering limit of a level (the wire format's as well, protocol/validate.ts): numbers stay small integers. */
inline constexpr double MAX_AUGMENT_LEVEL = 999;

/**
 * `x` up to `knee` unchanged, beyond it rising ever more slowly towards `limit` without reaching it. Smooth at
 * the knee (slope 1 on both sides). A rational curve: the rules core uses no transcendental functions, so that
 * replays agree on every machine.
 */
double saturate(double x, double knee, double limit);

/**
 * What `level` levels of an Augment add to its stat. Full steps up to the reference level and at least up to
 * half of the room a limit leaves; from there the bonus saturates towards the limit. Stats without a limit grow
 * by full steps for good.
 */
double augmentBonus(base::Ref<Rules> rules, base::Ref<AugmentData> a, double level);

/**
 * How many full steps a bonus amounts to: what a second number that comes with each level (the Integrity of a
 * chassis level) is counted by, so that it saturates together with the stat itself.
 */
double fullSteps(base::Ref<AugmentData> a, double level, double bonus);

/** The largest value a limited stat can come close to at any level, or undefined for a stat without a limit. */
base::Opt<double> statLimit(base::Ref<Rules> rules, AugmentStat stat);

}  // namespace cl::sim
