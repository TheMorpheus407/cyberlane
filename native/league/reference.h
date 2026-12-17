// Generates docs/design/programs-reference.md from the code and the data: the block register with every
// parameter and its domain, and every coefficient of the price function with its reason. A test compares the
// file in the repository with what this produces, so the reference cannot drift from the rules.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::league {

/** The whole reference as Markdown. */
std::string programsReference(base::Ref<sim::PricingData> pricing);

}  // namespace cl::league
