// Public entry point for the unified shop catalogue (data + pure functions).
#pragma once

#include "base/base.h"
#include "sim/shop/offers.h"
#include "sim/shop/programSteps.h"
#include "sim/shop/scaling.h"
#include "sim/shop/tree.h"
#include "sim/shop/types.h"

namespace cl::sim {

base::Ref<CatalogueData> DEFAULT_CATALOGUE();

}  // namespace cl::sim
