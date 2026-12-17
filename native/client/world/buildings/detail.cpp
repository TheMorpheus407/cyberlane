#include "client/world/buildings/detail.h"

namespace cl::client {

base::Array<WorldQuality> detailLevels() {
  static thread_local const base::Array<WorldQuality> value = {WorldQuality::low, WorldQuality::medium, WorldQuality::high};
  return value;
}

/** The index of the finest file wanted for a plot: 0 low, 1 medium, 2 high, 3 the generator's full delivery
 * (`ultra`, where a building has one). Until the settings carry an `ultra` tier of their own,
 * the top setting asks for it. */
double buildingDetail(WorldQuality quality, double metres, double eyeHeight) {
  const double cameraDetail = metres < 46 && eyeHeight < 30 ? 3 : metres < 80 ? 1 : 0;
  const double finest = quality == WorldQuality::high ? 3 : detailLevels().indexOf(quality);
  return base::min(finest, cameraDetail);
}

}  // namespace cl::client
