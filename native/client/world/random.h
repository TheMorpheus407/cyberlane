#pragma once

#include "base/base.h"

namespace cl::client {

/** Deterministic pseudo-random numbers (mulberry32), so a map always looks the same. */
base::Fn<double()> seededRandom(double seed);

}  // namespace cl::client
