#include "client/world/buildings/interiorLots.h"

#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/streetside.h"
#include "client/world/fields.h"
#include "client/world/random.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Array<base::Array<BuildingKind>> trades();

static base::Array<base::Array<BuildingKind>> trades() {
  static thread_local const base::Array<base::Array<BuildingKind>> value = {
      {BuildingKind::courtyard, BuildingKind::wash_terrace, BuildingKind::kestrel, BuildingKind::rail_terrace, BuildingKind::substation,
       BuildingKind::tenement},
      {BuildingKind::service_row, BuildingKind::holdfast, BuildingKind::courtyard, BuildingKind::charge, BuildingKind::market_hall,
       BuildingKind::overvolt},
      {BuildingKind::market_hall, BuildingKind::longwave, BuildingKind::rail_terrace, BuildingKind::tenement, BuildingKind::spotless,
       BuildingKind::substation},
      {BuildingKind::wash_terrace, BuildingKind::bao_arcade, BuildingKind::courtyard, BuildingKind::substation, BuildingKind::tenement,
       BuildingKind::longwave},
  };
  return value;
}

/** One surviving corner apartment marks the home-side service district. Other blocks have their own roofline. */
void heritageCorner(base::Ref<sim::MapData> map, PlaceOnPlot add) {
  const auto point = base::make<sim::Point>({.x = map->width * .13, .y = map->height * .17});
  for (double radius = 0; radius < 26; radius += 2) {
    for (double j = 0; j < 12; j++) {
      const double x = point->x + radius * base::inexact::cos(j * base::inexact::PI / 6);
      const double y = point->y + radius * base::inexact::sin(j * base::inexact::PI / 6);
      if (exactDistance(map, x, y) < 6.5) continue;
      if (add(base::make<Site>({.x = x, .y = y, .yaw = .08}), BuildingKind::corner_house, .5, 1)) return;
    }
  }
}

void interiorLots(base::Ref<sim::MapData> map, base::Array<base::Ref<BuildingPlace>> places, PlaceOnPlot add) {
  const auto random = seededRandom(map->width * 47 + map->height * 113);
  double row = 0;
  for (double y = 3.6; y < map->height - 2; y += 5.8 + random() * 2.2, row++) {
    for (double x = 3.4 + random() * 2; x < map->width - 3; x += 6.9 + random() * 3.8) {
      const double z = y + (random() - .5) * 1.8;
      const double clearance = exactDistance(map, x, z);
      if (clearance < 4.6) continue;
      const double index = base::mod(base::floor(x / 28) + base::floor(z / 19), trades().length());
      const auto kinds = trades()[index];
      const double turn = base::floor(random() * kinds.length());
      const double rotation = base::mod(row, 3) == 1 ? base::inexact::PI / 2 : base::mod(row, 3) == 2 ? base::inexact::PI : 0;
      const double yaw = rotation + (random() - .5) * .13;
      const double scale = .80 + random() * .27;
      bool built = false;
      for (double k = 0; k < kinds.length(); k++) {
        const BuildingKind kind = kinds[base::mod(k + turn, kinds.length())];
        if (clearance < 4 + envelopes()[base::str(kind)][2] * scale * .62) continue;
        const double reach = base::max(12, envelopes()[base::str(kind)][0] * 1.7);
        if (places.some([&](base::Ref<BuildingPlace> p) {
              return p->kind == kind && base::inexact::pow(p->x - x, 2) + base::inexact::pow(p->y - z, 2) < reach * reach;
            }))
          continue;
        if (add(base::make<Site>({.x = x, .y = z, .yaw = yaw}), kind, .45, scale)) {
          built = true;
          break;
        }
      }
      // A failed infill plot becomes a small yard beside the building that constrained it.
      if (!built && random() < .43) {
        add(base::make<Site>({.x = x, .y = z, .yaw = yaw}), base::mod(row, 3) == 0 ? BuildingKind::planter : BuildingKind::vehicle, .35, .9);
      }
    }
  }
}

}  // namespace cl::client
