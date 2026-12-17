#include <string>

#include "base/base.h"
#include "base/host.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/buildings/catalog.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/plots.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

namespace {

struct BuildingFile {
  base::Array<base::Json> nodes;
  base::Array<base::Json> meshes;
  base::Array<base::Json> accessors;
};
CL_FIELDS(BuildingFile, nodes, meshes, accessors);

}  // namespace

CL_TEST("parallel diagonal fronts may share a bounding box while keeping their actual clearance") {
  const auto plots = base::create<Plots>();
  const auto wall = base::make<StreetVolume>({.x = 0, .y = 0, .yaw = base::inexact::PI / 4, .width = 5, .depth = .5, .height = 1});
  plots->add(wall);
  const auto nearby = base::make<StreetVolume>(*wall);
  nearby->x = .45;
  nearby->y = .45;
  test::ok(plots->available(nearby, bayBounds(nearby)));
  const auto inside = base::make<StreetVolume>(*wall);
  inside->x = .25;
  inside->y = .25;
  test::equal(plots->available(inside, bayBounds(inside)), false);
}

CL_TEST("delivered buildings fill at least 90% of each plot dimension with uniform scaling") {
  const auto data = base::readJsonFile(base::contentPath("maps/district.json"));
  const auto map = base::castJson<base::Ref<sim::MapData>>(data);
  const auto table = base::readJsonFile(base::repoPath("art/world/world_table.json")).asObject();
  base::Record<base::Ref<KitDims>> kit;
  for (const auto& [key, value] : table.entries()) {
    if (key != "_doc") kit.set(key, base::castJson<base::Ref<KitDims>>(value));
  }
  const auto plan = planWorld(map, base::make<PlanOptions>({.kit = kit}));
  const auto places = buildingPlaces(map, plan, kit, shopPlan(map, plan, kit));
  for (const auto& name : buildingNames()) {
    const auto site = places.find([&](base::Ref<BuildingPlace> p) { return base::str(p->kind) == base::str(name); });
    test::ok(site.has(), base::str(name));
    for (const auto& lod : base::Array<std::string>{"low", "medium", "high"}) {
      const auto path = base::repoPath(base::cat("art/world/gen/buildings/", base::str(name), "-", lod, ".glb"));
      const auto file = base::readTextFile(path);
      double chunkLength = 0;
      for (double i = 15; i >= 12; --i) {
        chunkLength = chunkLength * 256 + base::bitAnd(file.at(static_cast<std::string::size_type>(i)), 255);
      }
      const auto glb = base::castJson<base::Ref<BuildingFile>>(base::Json::parse(file.substr(20, static_cast<std::string::size_type>(chunkLength))));
      test::ok(glb->nodes.every([&](base::Json n) { return !n["matrix"].truthy() && !n["scale"].truthy() && !n["rotation"].truthy(); }),
               "native blocks have baked transforms");
      const auto bounds = glb->meshes.flatMap([&](base::Json m) {
        return m["primitives"].asArray().map([&](base::Json p) { return glb->accessors[p["attributes"]["POSITION"].asNumber()]; });
      });
      const auto spans = base::Array<double>{0, 1, 2}.map([&](double k) {
        return base::max(bounds.map([&](base::Json b) { return b["max"][k].asNumber(); })) -
               base::min(bounds.map([&](base::Json b) { return b["min"][k].asNumber(); }));
      });
      const auto limits =
          base::Array<double>{(*site)->width, (*site)->height, (*site)->depth}.map([&](double limit, double k) { return limit / spans[k]; });
      const double occupancy = base::min(limits) / base::max(limits);
      test::ok(occupancy >= .90, base::cat(base::str(name), " ", lod, " fills ", base::toFixed(100 * occupancy, 1), "% of its limiting dimension"));
    }
  }
}

}  // namespace cl::client
