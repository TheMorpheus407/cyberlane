// Pure scaling utilities: normalising Amount parts, universal parameter scaling steps, evaluating against
// standing stats, and formatting readable breakdowns such as "20 + 50% Weapon power = 45" or
// "3 s + 0.1 s per m Attack range = 3.6 s" for shops, tooltips, and Lua scripts.
#pragma once

#include <string>
#include <variant>

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"

namespace cl::sim {

struct AmountPartSpec {
  std::string key;
  std::string label;
  /** True for same-dimension points ratios displayed as percentages (Weapon power, Compute, Max integrity, etc.). */
  bool ratio;
  /** True for any of the 23 body stats (contributes directly to the standing-stat total). */
  bool bodyStat;
  /** Unit of the scaled body stat when `ratio` is false (e.g. "/s", "m", "m/s", "%"). */
  std::string unit;
};
CL_FIELDS(AmountPartSpec, key, label, ratio, bodyStat, unit);

base::Array<base::Ref<AmountPartSpec>> AMOUNT_PART_SPECS();

/** Removes binary floating-point noise deterministically without forbidden Math methods. */
double tidyNumber(double v);

/** Formats a number to at most two decimal places with trailing zeros trimmed. */
std::string fmtNum(double v);

/** Formats a number to at most four decimal places with trailing zeros trimmed (for small scaling coefficients). */
std::string fmtTrim(double v);

/** Formats a ratio as a percentage ("50%", "2.5%"). */
std::string fmtPct(double v);

/** Compiler upper bound for a single part of an Amount parameter. */
double amountPartCap(std::string key);

/** Normalises a raw number or object into a complete Amount record. */
base::Ref<Amount> amountPartsOf(base::Json raw);

/** Shortest valid JSON representation of an Amount (plain number if unscaled, object of non-zero parts otherwise). */
std::variant<double, base::Record<double>> compactAmount(base::Ref<Amount> parts);

/** Formats one Amount scaling term cleanly ("30% Weapon power", "2 per /s Fire rate", "5 per stack"). */
std::string formatAmountPartShort(base::Ref<AmountPartSpec> spec, double coeff);

/** True when a numeric parameter and a body stat share the same physical dimension (shown as a percentage ratio). */
bool isSameDimScale(std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec);

/** Short coefficient label for a numeric-parameter scaling step's `before`/`after` fields ("0%", "10%", "0.1 s per m"). */
std::string formatScaleShort(double coeff, std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec);

/** Full scaling term for a numeric-parameter breakdown ("10% Attack range", "0.1 s per m Attack range", "5% per 100 Compute"). */
std::string formatScaleTerm(double coeff, std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec);

/** Picks a clean, dimensionally sensible catalogue step size for scaling `blockId.key` from `statKey`. */
double paramScaleStep(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p, BodyScaleKey statKey,
                      base::Opt<double> paramStep = base::none);

/**
 * Evaluates an Amount against standing stats and formats it for display:
 * e.g. `{ flat: 20, weaponPower: 0.5 }` at 50 Weapon power -> `"20 + 50% Weapon power = 45"`,
 * or `{ flat: 12, fireRate: 2, attackRange: 0.5 }` -> `"12 + 2 per /s Fire rate + 0.5 per m Attack range = 17"`.
 */
base::Ref<AmountBreakdown> describeAmount(base::Json raw, base::Ref<Standing> standing, double max = 5000);

/** Evaluates any valued parameter (Amount or scalable numeric parameter) against standing stats into a unified ValueBreakdown. */
base::Ref<ValueBreakdown> describeValue(std::string blockId, std::string key, ParamSpec ps, base::Record<base::Json> p,
                                        base::Opt<NodeScaleMap> scales, base::Ref<Standing> standing);

/** Collects resolved Amount breakdowns for every Amount parameter in a compiled Program. */
base::Array<base::Ref<ProgramAmountView>> programAmounts(base::Ref<CompiledProgram> prog, base::Ref<Standing> standing);

/** Collects resolved ValueBreakdowns for every Amount and scalable numeric parameter in a compiled Program. */
base::Array<base::Ref<ProgramValueView>> programValues(base::Ref<CompiledProgram> prog, base::Ref<Standing> standing,
                                                       base::Opt<base::Ref<CatalogueData>> data = base::none);

/** Builds a canonical plain `scale` object (sorted keys, zero entries omitted), or undefined if empty. */
base::Opt<base::Record<base::Record<double>>> canonicalScaleJson(base::Opt<NodeScaleMap> scales);

/** Convenience re-export helper for describing a single CNode parameter directly. */
base::Ref<ValueBreakdown> describeNodeValue(base::Ref<CNode> n, std::string key, base::Ref<Standing> standing);

}  // namespace cl::sim
