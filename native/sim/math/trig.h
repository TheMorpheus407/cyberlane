// Table-based trigonometry for the rules core. The core may not call the engine's trigonometric functions,
// because their last bits can differ between engines and a replay must give the same result everywhere
// (docs/architecture.md, section 2). Angles in Program definitions are whole or half degrees, so a table of
// literals in half-degree steps covers every value the rules ever ask for.
#pragma once
#include "base/base.h"

namespace cl::sim {

/** Cosine of an angle in degrees (half-degree resolution). */
double cosDeg(double deg);

/** Sine of an angle in degrees (half-degree resolution). */
double sinDeg(double deg);

}  // namespace cl::sim
