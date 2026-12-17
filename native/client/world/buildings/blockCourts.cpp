#include "client/world/buildings/blockCourts.h"

#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/streetside.h"
#include "client/world/fields.h"
#include "client/world/random.h"
#include "sim/content/data.h"

namespace cl::client {

/** Rear streets share a building line. A utility or garden court breaks up each group of houses. */
void blockCourts(base::Ref<sim::MapData> map, PlaceOnPlot add) {
  const auto random = seededRandom(map->height * 713 + 549);
  const base::Array<base::Array<BuildingKind>> neighbourhoods{
      {BuildingKind::rail_terrace, BuildingKind::tenement, BuildingKind::courtyard, BuildingKind::stair_hall},
      {BuildingKind::service_row, BuildingKind::holdfast, BuildingKind::substation, BuildingKind::vehicle},
      {BuildingKind::wash_terrace, BuildingKind::longwave, BuildingKind::courtyard, BuildingKind::planter},
      {BuildingKind::market_hall, BuildingKind::tenement, BuildingKind::longwave, BuildingKind::bench},
  };
  double row = 0;
  for (double y = 4.25; y < map->height - 2; y += 8.8 + random() * 1.9, row++) {
    double section = base::mod(row, 3);
    for (double x = 4 + random() * 3; x < map->width - 3; x += 17.8 + random() * 6.4, section++) {
      if (exactDistance(map, x, y) < 7.4) continue;
      const auto block = neighbourhoods[base::mod(section + base::floor(y / 20), neighbourhoods.length())];
      const double yaw = (base::mod(row, 3) == 1 ? base::inexact::PI : 0) + (random() - .5) * .10;
      const double s = base::inexact::sin(yaw), c = base::inexact::cos(yaw);
      const auto put = [&](double across, double depth, BuildingKind kind, double scale) {
        const auto site = base::make<Site>({.x = x + c * across + s * depth, .y = y - s * across + c * depth, .yaw = yaw});
        if (exactDistance(map, site->x, site->y) < 4 + envelopes()[base::str(kind)][2] * scale * .5) return false;
        return add(site, kind, .7, scale);
      };
      const double scale = .83 + random() * .20;
      const BuildingKind first = base::mod(section, 4) == 1 ? block[2] : block[0];
      if (!put(0, 0, first, scale)) continue;
      const BuildingKind second = block[1];
      put((envelopes()[base::str(first)][0] * scale + envelopes()[base::str(second)][0]) / 2 + .35, .2, second, .95);
      put(-envelopes()[base::str(first)][0] * scale / 2 - 1.6, .8, block[3], .91);
    }
  }
}

}  // namespace cl::client
