#include "client/world/buildings/residences.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/lowerCity.h"

namespace cl::client {

CL_TEST("neighbouring residential lots keep their footprints and carry individually generated rooflines") {
  const auto row = base::Array<double>{2, 7, 12, 17, 22, 27, 62}.map([&](double x) {
    return base::make<BuildingPlace>({{.x = x, .y = 60, .yaw = .4, .width = 5, .depth = 4.5, .height = 5.6}, BuildingKind::tenement, .89});
  });
  const auto lots = row.map([&](base::Ref<BuildingPlace> plot) { return base::make<BuildingPlace>(*plot); });
  residentialLots(row, {{House::tenement, envelopes()["tenement"]},
                        {House::courtyard, envelopes()["courtyard"]},
                        {House::courtyard_west, envelopes()["courtyard-west"]},
                        {House::trades_house, envelopes()["trades-house"]},
                        {House::laundry_roof, envelopes()["laundry-roof"]},
                        {House::brass_walkup, envelopes()["brass-walkup"]}});
  for (double i = 0; i < row.length(); i++) {
    const auto house = row[i];
    const auto limit = lots[i];
    test::deepEqual(base::Array<double>{house->x, house->y, house->yaw, house->bottom},
                    base::Array<double>{limit->x, limit->y, limit->yaw, limit->bottom});
    test::ok(house->width <= limit->width + 1e-8 && house->depth <= limit->depth + 1e-8 && house->height <= limit->height + 1e-8);
    const auto dimensions = envelopes()[base::str(house->kind)];
    const double w = dimensions[0];
    const double d = dimensions[1];
    const double h = dimensions[2];
    test::ok(base::abs(house->width / w - house->depth / d) < 1e-8 && base::abs(house->width / w - house->height / h) < 1e-8);
  }
  test::equal(base::Set<BuildingKind>::from(row.slice(0, 6).map([&](base::Ref<BuildingPlace> p) { return p->kind; })).size(), 6);
  test::equal(row[6]->kind, BuildingKind::tenement);
}

CL_TEST("both levels of the exterior galleries share a screen-width clearance between identical fronts") {
  for (const auto& map : base::Array<base::Ref<LowerCityPlacesMap>>{base::make<LowerCityPlacesMap>({.width = 240, .height = 150}),
                                                                    base::make<LowerCityPlacesMap>({.width = 240, .height = 82})}) {
    const auto places = lowerCityPlaces(map);
    for (double i = 0; i < places.length(); i++) {
      const auto a = places[i];
      for (const auto& b : places.slice(0, i)) {
        if (a->kind == b->kind)
          test::ok(base::inexact::pow((a->x - b->x) / 46, 2) + base::inexact::pow((a->y - b->y) / 33, 2) >= 1, base::str(a->kind));
      }
    }
  }
}

CL_TEST("looking over the quay cannot expose a second copy of a neighbouring upper-street shop") {
  const auto map = base::make<LowerCityPlacesMap>({.width = 240, .height = 150});
  const auto gallery = lowerCityPlaces(map)[2];
  const auto upper = base::make<BuildingPlace>(*gallery);
  upper->y = 3;
  upper->bottom = 0.79;
  const auto opposite = lowerCityPlaces(map, {upper}).filter([&](base::Ref<BuildingPlace> p) { return p->kind == upper->kind; });
  test::ok(opposite.length() > 0);
  test::ok(opposite.every([&](base::Ref<BuildingPlace> p) {
    return base::inexact::pow((p->x - upper->x) / 46, 2) + base::inexact::pow((p->y - upper->y) / 33, 2) >= 1;
  }));
}

}  // namespace cl::client
