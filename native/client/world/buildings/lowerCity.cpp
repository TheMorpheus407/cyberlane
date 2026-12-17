#include "client/world/buildings/lowerCity.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/fields.h"
#include "client/world/random.h"

namespace cl::client {

base::Ref<CityLevels> cityLevels() {
  static thread_local const auto value = base::make<CityLevels>({.deck = ROOF_Y, .gallery = -4.2, .street = -12, .galleryDepth = 7.1});
  return value;
}

base::Array<base::Ref<BuildingPlace>> lowerCityPlaces(base::Ref<LowerCityPlacesMap> map, base::Array<base::Ref<BuildingPlace>> upperStreet) {
  const auto random = seededRandom(map->width * 733 + map->height);
  const base::Array<base::Ref<BuildingPlace>> places{};
  const base::Array<BuildingKind> galleries{
      BuildingKind::rail_terrace, BuildingKind::longwave_arcade, BuildingKind::wash_terrace,   BuildingKind::service_row, BuildingKind::market_hall,
      BuildingKind::bao_arcade,   BuildingKind::kestrel_garage,  BuildingKind::bao_corner,     BuildingKind::longwave,    BuildingKind::holdfast,
      BuildingKind::kestrel,      BuildingKind::spotless,        BuildingKind::courtyard_west, BuildingKind::trades_house};
  const base::Array<BuildingKind> blocks{
      BuildingKind::courtyard,    BuildingKind::rail_terrace,   BuildingKind::tenement,        BuildingKind::wash_terrace,
      BuildingKind::service_row,  BuildingKind::market_hall,    BuildingKind::brass_walkup,    BuildingKind::laundry_roof,
      BuildingKind::trades_house, BuildingKind::courtyard_west, BuildingKind::substation,      BuildingKind::charge,
      BuildingKind::holdfast,     BuildingKind::kestrel_garage, BuildingKind::longwave_arcade, BuildingKind::bao_arcade};
  const base::Map<BuildingKind, base::Array<base::Ref<BuildingPlace>>> used{};
  const auto reserve = [&](base::Ref<BuildingPlace> place) {
    const auto neighbours = used.get(place->kind);
    if (neighbours)
      (*neighbours).push(place);
    else
      used.set(place->kind, {place});
  };
  // Looking over the quay shows the inner street and both outer terraces in the same frame.
  for (const auto& place : upperStreet) {
    if (base::min(place->x, map->width - place->x) < 46 || base::min(place->y, map->height - place->y) < 33) reserve(place);
  }
  const auto street = [&](double length, base::Fn<std::tuple<double, double>(double, double)> edge, double yaw, bool endStreet,
                          bool skylineFacingInward = true, bool sideOverlook = false) {
    for (double row = 0; row < 2; row++) {
      const auto types = base::truthy(row) ? blocks : galleries;
      // Face outer skyline towers and side-overlook galleries inward toward the base overlooks
      // while staying strictly on their surveyed gallery (cityLevels.gallery) and street (cityLevels.street) decks.
      const double bottom = base::truthy(row) ? cityLevels()->street : cityLevels()->gallery;
      const double baseRowYaw = (base::truthy(row) || sideOverlook) && skylineFacingInward ? yaw + base::inexact::PI : yaw;
      // The side galleries turn each corner and meet the end rows at their party walls.
      const double corner = endStreet ? 0 : base::truthy(row) ? cityLevels()->galleryDepth + 7.2 : cityLevels()->galleryDepth;
      const double end = length + corner - 0.22;
      for (double start = -corner + 0.22; end - start > 4;) {
        const double offset = base::floor(random() * types.length());
        const bool nearMidY = sideOverlook && base::abs(start - length * 0.48) < 28;
        const double size = (base::truthy(row) ? 1.85 : nearMidY ? 1.32 : 0.96) + random() * (base::truthy(row) ? 0.45 : 0.18);
        const double front = (base::truthy(row) ? cityLevels()->galleryDepth + 0.85 : 0.36) + random() * 0.24;
        const auto maxScale = [&](base::Array<double> dims) {
          const double byLen = (end - start) / dims[0];
          // Gallery row footprints must stay strictly within (0, cityLevels.galleryDepth] from the map edge.
          const double byDepth = base::truthy(row) ? base::Infinity : (cityLevels()->galleryDepth - front - 0.12) / dims[1];
          return base::min(base::min(size, byLen), byDepth);
        };
        BuildingKind kind = types[offset];
        double best = -1;
        for (double j = 0; j < types.length(); j++) {
          const auto candidate = types[base::mod(offset + j, types.length())];
          const auto dims = envelopes()[base::str(candidate)];
          const double scale = maxScale(dims);
          if (scale < 0.45) continue;
          const double w = dims[0], d = dims[1];
          const auto [x, y] = edge(start + w * scale / 2, front + d * scale / 2);
          // Both streets and the return around a corner can appear together in the overview camera.
          double distance = 1;
          for (const auto& other : used.get(candidate).orElse(base::Array<base::Ref<BuildingPlace>>{})) {
            distance = base::min(distance, base::inexact::pow((other->x - x) / 46, 2) + base::inexact::pow((other->y - y) / 33, 2));
          }
          if (distance > best) {
            kind = candidate;
            best = distance;
          }
          if (best == 1) break;
        }
        const auto dims = envelopes()[base::str(kind)];
        const double scale = maxScale(dims);
        const double width = dims[0] * scale, depth = dims[1] * scale, height = dims[2] * scale;
        const auto [x, y] = edge(start + width / 2, front + depth / 2);
        const auto place =
            base::make<BuildingPlace>({{.x = x, .y = y, .yaw = baseRowYaw, .width = width, .depth = depth, .height = height}, kind, bottom});
        places.push(place);
        reserve(place);
        start += width + (random() < 0.13 ? 1.05 : 0.25);
      }
    }
  };
  // Outer skyline rows face inward across the retaining terraces (except south camera side, kept low/away).
  street(map->width, [&](double along, double offset) { return std::tuple{along, -offset}; }, base::inexact::PI, true, true, false);
  street(map->width, [&](double along, double offset) { return std::tuple{along, map->height + offset}; }, 0, true, false, false);
  street(map->height, [&](double along, double offset) { return std::tuple{-offset, along}; }, -base::inexact::PI / 2, false, true, true);
  street(map->height, [&](double along, double offset) { return std::tuple{map->width + offset, along}; }, base::inexact::PI / 2, false, true, true);
  return places;
}

}  // namespace cl::client
