#pragma once

#include <string>

#include "base/base.h"
#include "client/world/buildings/streetside.h"
#include "sim/content/data.h"

namespace cl::client {

/** The whole swept silhouette, including the wrecking ball, stays behind the walkable bank. */
base::Record<base::Array<double>> objectiveLandmarkDimensions();

struct Lens {
  double x;
  double y;
  double z;
  double width;
  double height;
  base::Array<double> rgb;
  double power;
};
CL_FIELDS(Lens, x, y, z, width, height, rgb, power);

base::Array<base::Ref<Lens>> objectiveLampSockets(std::string kind);

void objectiveLandmarkPlaces(base::Ref<sim::MapData> map, PlaceOnPlot add);

}  // namespace cl::client
