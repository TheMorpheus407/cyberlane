#include "client/world/buildings/streetside.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/plates/curb.h"

namespace cl::client {

void washCourtShops(base::Ref<sim::MapData> map, PlaceOnPlot add, base::Array<base::Ref<BuildingPlace>> buildings) {
  for (const auto& yard : map->camps.filter([&](base::Ref<sim::MapCamp> c) { return c->type == "discs"; })) {
    const double out = yard->side == sim::TeamName::A ? -1 : 1;
    // Keep bao-corner as the sole food hall framing the wash court; flank opposite shoulders with planters & service frontage.
    const bool foodHall = buildings.some(
        [&](base::Ref<BuildingPlace> b) { return b->kind == BuildingKind::bao_corner && base::inexact::hypot(b->x - yard->x, b->y - yard->y) < 19; });
    add(base::make<Site>({.x = yard->x + out * 7.8, .y = yard->y + 4.2, .yaw = -out * 0.24}),
        foodHall ? BuildingKind::parcel_window : BuildingKind::bao, 2.2, 0.89);
    add(base::make<Site>({.x = yard->x - out * 6.6, .y = yard->y + 0.4, .yaw = out * 0.18}), BuildingKind::planter, 1, 0.95);
    // Low street planters & seating along the south outer rim keep 01 / SPOTLESS 100% open while dressing the pocket apron.
    add(base::make<Site>({.x = yard->x - 2.8, .y = yard->y + 7.5, .yaw = base::inexact::PI}), BuildingKind::planter_rain, 1.8, 0.92);
    add(base::make<Site>({.x = yard->x + 0.2, .y = yard->y + 7.6, .yaw = base::inexact::PI}), BuildingKind::bench, 1.8, 0.94);
    add(base::make<Site>({.x = yard->x + 3.0, .y = yard->y + 7.5, .yaw = base::inexact::PI}), BuildingKind::planter_hazel, 1.8, 0.92);
  }
}

/** Group seating at planted entrances and reserve room beside the parked service vehicles. */
void forecourtFurniture(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add) {
  for (const auto& s : curbFurniture(map, plan)) {
    const BuildingKind kind = s->kind == "vehicle" ? BuildingKind::vehicle : BuildingKind::planter;
    if (!add(base::make<Site>({.x = s->x, .y = s->y, .yaw = s->yaw}), kind, 1.5, 1)) continue;
    const BuildingKind neighbour = kind == BuildingKind::vehicle ? BuildingKind::meter_room : BuildingKind::bench;
    add(base::make<Site>({.x = s->x + (kind == BuildingKind::vehicle ? 3.2 : 2.1), .y = s->y - .2, .yaw = s->yaw}), neighbour, 1.2, .93);
  }
  for (const auto& base_ : map->bases) {
    const double side = base_->team == sim::TeamName::A ? -1 : 1;
    // Dress the NW shopfront rim with lush planters and benches while keeping the western skyline overlook (1.05..1.65 rad) clear.
    for (const auto& [angle, kind] : base::Array<std::tuple<double, BuildingKind>>{
             {0.48, BuildingKind::planter}, {0.60, BuildingKind::bench}, {0.88, BuildingKind::planter_hazel}, {1.85, BuildingKind::planter}}) {
      const double yaw = -side * angle, radius = base_->r + 1.45;
      add(base::make<Site>({.x = base_->x - base::inexact::sin(yaw) * radius, .y = base_->y - base::inexact::cos(yaw) * radius, .yaw = yaw}), kind,
          1.5, 1);
    }
  }
}

}  // namespace cl::client
