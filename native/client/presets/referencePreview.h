// The shop a build order is made and checked against outside a match: the shipped content with the human
// command window. A match charges its own prices; an order carries none.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/preview.h"

namespace cl::client {

base::Ref<sim::BalanceData> REFERENCE_BALANCE();

base::Ref<sim::Preview> referencePreview();

}  // namespace cl::client
