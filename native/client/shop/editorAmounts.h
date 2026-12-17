#pragma once

#include <string>
#include <variant>

#include "base/base.h"

namespace cl::client {

struct AmountPart {
  std::string key;
  std::string label;
  /** Ratio of one of the owner's stats (shown as a percentage). */
  bool ratio;
};
CL_FIELDS(AmountPart, key, label, ratio);

base::Array<base::Ref<AmountPart>> AMOUNT_PARTS();

/** Largest value the compiler takes for one part of an amount: an engineering limit, amounts have no rule cap. */
double amountCap(std::string key);

/** The parts of an amount as numbers (missing and illegal parts are 0). */
base::Record<double> amountParts(base::Json v);

/** The shortest plain form of an amount: a number if only the flat part is set, else the parts that are not 0. */
std::variant<double, base::Record<double>> amountValue(base::Record<double> parts);

/** "70 + 60% Compute" */
std::string amountSummary(base::Record<double> parts);

}  // namespace cl::client
