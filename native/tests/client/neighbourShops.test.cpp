#include "client/world/buildings/neighbourShops.h"
#include "base/test.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

CL_TEST("service counters around a crossing keep one ticket office and respect the original lots") {
  const auto booth = envelopes()["transit-booth"];
  const double width = booth[0], depth = booth[1], height = booth[2];
  const auto stops = base::Array<std::tuple<double, double>>{{0, 0}, {12, 0}, {0, 12}, {12, 12}, {120, 0}}.map([&](std::tuple<double, double> point) {
    const auto [x, y] = point;
    return base::make<BuildingPlace>(
        {{.x = x, .y = y, .yaw = .4, .width = width, .depth = depth, .height = height}, BuildingKind::transit_booth, .79});
  });
  const auto original = stops.map([](base::Ref<BuildingPlace> s) { return base::make<BuildingPlace>(*s); });
  neighbourShops(stops, stops.slice(1));
  test::deepEqual(stops[0], original[0]);
  test::deepEqual(stops[4], original[4]);
  test::equal(base::Set<BuildingKind>::from(stops.slice(0, 4).map([](base::Ref<BuildingPlace> s) { return s->kind; })).size(), 4);
  for (const auto& s : stops) {
    test::ok(s->width <= width + 1e-8 && s->depth <= depth + 1e-8 && s->height <= height + 1e-8);
    const auto envelope = envelopes()[base::str(s->kind)];
    const double w = envelope[0], d = envelope[1], h = envelope[2];
    test::ok(base::abs(s->width / w - s->depth / d) < 1e-8 && base::abs(s->height / h - s->depth / d) < 1e-8);
  }
}

}  // namespace cl::client
