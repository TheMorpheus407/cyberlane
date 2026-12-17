#include <tuple>

#include "base/inexact.h"
#include "base/test.h"
#include "client/world/buildings/bankPlan.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/solidFootprints.h"
#include "sim/content/data.h"

namespace cl::client {

CL_TEST("the podium follows the bank building footprint and supports it down to street level") {
  const auto building =
      base::make<BuildingPlace>({{.x = 0, .y = 60, .yaw = .5, .width = 5, .depth = 4, .height = 6}, BuildingKind::credence, cityLevels()->deck});
  const auto copy = base::make<BuildingPlace>(*building);
  copy->x = 10;
  const auto courses = foundationSites(
      {base::make<FoundationSitesPlaces>({*building, building->bottom}), base::make<FoundationSitesPlaces>({*copy, copy->bottom})}, 240, 150);
  test::equal(courses.length(), 3);
  double top = cityLevels()->street;
  for (const auto& p : courses) {
    test::deepEqual(base::Array<double>{p->x, p->y, p->yaw, p->width, p->depth},
                    base::Array<double>{building->x, building->y, building->yaw, building->width, building->depth});
    test::ok(p->bottom <= top && p->bottom + p->height > top);
    top = p->bottom + p->height;
  }
  test::ok(base::abs(top - building->bottom) < .00001);
}

CL_TESTS() {
  for (const auto& id : base::Array<std::string>{"district", "backstreet"}) {
    const auto map = base::fromJson<base::Ref<sim::MapData>>(base::readJsonFile(base::contentPath(base::cat("maps/", id, ".json"))));
    test::add(id + " exterior galleries turn the corners and stay on their own pavement", [=] {
      double upper = 0, lower = 0;
      for (const auto& site : lowerCityPlaces(base::make<LowerCityPlacesMap>({.width = map->width, .height = map->height}))) {
        test::notEqual(site->kind, BuildingKind::corner_house);
        const double dx = (base::abs(base::inexact::cos(site->yaw)) * site->width + base::abs(base::inexact::sin(site->yaw)) * site->depth) / 2;
        const double dz = (base::abs(base::inexact::sin(site->yaw)) * site->width + base::abs(base::inexact::cos(site->yaw)) * site->depth) / 2;
        const auto corners = base::Array<double>{-dx, dx}.flatMap([&](double x) {
          return base::Array<double>{-dz, dz}.map(
              [&](double z) { return base::max(-site->x - x, site->x + x - map->width, -site->y - z, site->y + z - map->height); });
        });
        if (site->bottom == cityLevels()->gallery) {
          upper++;
          test::ok(corners.every([&](double d) { return d > 0 && d <= cityLevels()->galleryDepth; }));
        } else {
          lower++;
          test::equal(site->bottom, cityLevels()->street);
          test::ok(corners.every([&](double d) { return d > cityLevels()->galleryDepth; }));
        }
      }
      test::ok(upper > 40 && lower > 40);
    });

    test::add(id + " generated retaining bays support both pavements continuously beyond playable cells", [=] {
      using Span = base::Array<double>;
      const auto grid = sceneryGrid(map);
      const auto sites = quaySites(map->width, map->height);
      for (const auto& [offset, top, bottom] : base::Array<std::tuple<double, double, double>>{
               {0, cityLevels()->deck, cityLevels()->gallery}, {cityLevels()->galleryDepth, cityLevels()->gallery, cityLevels()->street}}) {
        const base::Array<base::Array<Span>> spans = {{}, {}, {}, {}};
        for (const auto& p : sites) {
          if (base::abs(p->bottom + p->height - top) > .001) continue;
          test::ok(p->bottom <= bottom);
          test::deepEqual(occupiedCells(grid, base::make<Volume>({.x = p->x, .y = p->y, .width = p->width, .depth = p->depth, .yaw = p->yaw})),
                          base::Array<double>{});
          const double side = base::Array<double>{-base::inexact::PI / 2, base::inexact::PI / 2, base::inexact::PI, 0}.indexOf(p->yaw);
          test::ok(side >= 0);
          const double along = side < 2 ? p->y : p->x;
          spans[side].push({along - p->width / 2, along + p->width / 2});
        }
        for (double side = 0; side < spans.length(); side++) {
          const auto segments = spans[side];
          double end = -offset;
          for (const auto& span : segments.sort([&](Span a, Span b) { return a[0] - b[0]; })) {
            const double first = span[0], last = span[1];
            test::ok(first <= end + .0001);
            end = base::max(end, last);
          }
          test::ok(end >= (side < 2 ? map->height : map->width) + offset - .0001);
        }
      }
    });
  }
}

}  // namespace cl::client
