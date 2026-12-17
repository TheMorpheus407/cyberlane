#include "client/world/buildings/plantedFurniture.h"
#include "base/test.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/lodFiles.h"

namespace cl::client {

CL_TEST("neighbouring troughs have three native forms within the reserved plots") {
  const auto places = base::Array<double>{2, 5, 8, 11, 14, 17}.map([&](double x) {
    return base::make<BuildingPlace>({{.x = x, .y = 3, .yaw = .2, .width = 2.1, .depth = .95, .height = 1.23}, BuildingKind::planter, .32});
  });
  const auto geometry = places.map([&](base::Ref<BuildingPlace> p) {
    const auto rest = base::toJson(p).asObject();
    rest.del("kind");
    return rest;
  });
  plantedFurniture(places);
  test::deepEqual(places.map([&](base::Ref<BuildingPlace> p) {
    const auto rest = base::toJson(p).asObject();
    rest.del("kind");
    return rest;
  }),
                  geometry);
  test::equal(base::Set<BuildingKind>::from(places.slice(0, 3).map([&](base::Ref<BuildingPlace> p) { return p->kind; })).size(), 3);
  for (double i = 1; i < places.length(); i++) test::notEqual(places[i - 1]->kind, places[i]->kind);
}

CL_TESTS() {
  for (const auto& kind : base::Array<std::string>{"planter", "planter-hazel", "planter-rain"}) {
    test::add(kind + " streams its own nursery model at each quality", [=] {
      for (const auto& quality : base::Array<WorldQuality>{WorldQuality::low, WorldQuality::medium, WorldQuality::high}) {
        const auto files = buildingFiles(kind, quality);
        test::ok(files);
        test::equal(CL_GET(*files, family), BuildingFilesResultTag::furniture);
        test::equal(CL_GET(*files, variants).at(-1), base::cat(kind, "-", quality == WorldQuality::high ? "ultra" : base::str(quality), ".glb"));
      }
    });
  }
}

}  // namespace cl::client
