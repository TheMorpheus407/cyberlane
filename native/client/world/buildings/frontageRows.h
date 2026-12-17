#pragma once

#include "base/base.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/streetside.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

void frontageRows(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add, base::Array<base::Ref<BuildingPlace>> buildings);

}  // namespace cl::client
