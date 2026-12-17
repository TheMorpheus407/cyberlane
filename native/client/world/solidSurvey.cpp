#include "client/world/solidSurvey.h"

#include "client/world/lampSites.h"
#include "client/world/streetSigns.h"

namespace cl::client {

base::Ref<SurveySolidsResult> surveySolids(base::Ref<SceneryGrid> grid, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                           base::Array<base::Ref<BuildingPlace>> places, base::Array<base::Ref<BuildingPlace>> lowerCity,
                                           base::Opt<base::Ref<sim::MapData>> map) {
  const base::Array<base::Ref<Crossing>> crossings = {};
  double contours = 0, objects = 0;
  const auto inspect = [&](base::Ref<StreetVolume> volume, std::string kind, CrossingLayer layer) {
    if (layer == CrossingLayer::nav)
      contours++;
    else
      objects++;
    const auto cells =
        occupiedCells(grid, base::make<Volume>({.x = volume->x, .y = volume->y, .width = volume->width, .depth = volume->depth, .yaw = volume->yaw}),
                      *base::enumFrom<OccupiedCellsLayer>(base::str(layer)));
    if (base::truthy(cells.length())) crossings.push(base::make<Crossing>({*volume, kind, layer, cells}));
  };
  for (const auto& v : places) inspect(v, base::str(v->kind), CrossingLayer::open);
  for (const auto& lamp : lampSites(grid, plan->placements, base::Array<base::Ref<StreetVolume>>::from(places))) {
    inspect(lamp, "street lantern", CrossingLayer::open);
  }
  for (const auto& v : lowerCity) inspect(v, base::str(v->kind), CrossingLayer::open);
  if (map) {
    for (const auto& s : streetSignPlacements(*map, kit, places, lowerCity)) {
      if (kit.get(s->part)) inspect(kitVolume(s, kit[s->part]), s->part, CrossingLayer::open);
    }
  }
  for (const auto& p : plan->placements) {
    // Grass is traversable cover. Continuous deck pixels have a separate renderer-vs-grid test.
    if (p->part == "cover_grass_1m" || p->layer == Layer::roof) continue;
    const auto v = kitVolume(p, kit[p->part]);
    if (v->height > .18) inspect(v, p->part, p->layer == Layer::wall ? CrossingLayer::nav : CrossingLayer::open);
  }
  return base::make<SurveySolidsResult>({.buildingsAndFurniture = places.length(),
                                         .lowerCity = lowerCity.length(),
                                         .testedFreeStanding = objects,
                                         .testedContourParts = contours,
                                         .crossings = crossings});
}

}  // namespace cl::client
