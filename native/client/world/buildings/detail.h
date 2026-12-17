#pragma once

#include "base/base.h"
#include "client/game/render/quality.h"

namespace cl::client {

base::Array<WorldQuality> detailLevels();

/** The index of the finest file wanted for a plot: 0 low, 1 medium, 2 high, 3 the generator's full delivery
 * (`ultra`, where a building has one). Until the settings carry an `ultra` tier of their own,
 * the top setting asks for it. */
double buildingDetail(WorldQuality quality, double metres, double eyeHeight);

}  // namespace cl::client
