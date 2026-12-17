#include "client/world/buildings/residences.h"

#include "base/inexact.h"

namespace cl::client {

static base::Array<House> rooflines();

base::Record<base::Array<double>> residentialEnvelopes() {
  static thread_local const base::Record<base::Array<double>> value = {
      {"courtyard-west", {5.1, 4.49, 6.48}},
      {"trades-house", {5.1, 5.05, 6.67}},
      {"laundry-roof", {4.8, 4.17, 5.83}},
      {"brass-walkup", {4.5, 4.21, 7.86}},
  };
  return value;
}

static base::Array<House> rooflines() {
  static thread_local const base::Array<House> value = base::Array<House>{House::tenement, House::courtyard}.concat(
      residentialEnvelopes().keys().map([](std::string key) { return *base::enumFrom<House>(key); }));
  return value;
}

void residentialLots(base::Array<base::Ref<BuildingPlace>> places, Envelopes envelopes) {
  const base::Map<std::string, base::Array<base::Ref<BuildingPlace>>> neighbours;
  for (const auto& place : places) {
    if (place->kind != BuildingKind::tenement && place->kind != BuildingKind::courtyard) continue;
    const auto distance = [&](std::string kind) {
      double nearest = base::Infinity;
      for (const auto& other : neighbours.get(kind).orElse(base::Array<base::Ref<BuildingPlace>>{})) {
        nearest = base::min(nearest, base::inexact::pow((other->x - place->x) / 33, 2) + base::inexact::pow((other->y - place->y) / 22, 2));
      }
      return nearest;
    };
    double best = distance(base::str(place->kind));
    if (best < 1) {
      const double offset = base::mod(base::abs(base::round(place->x * 5 + place->y * 3)), rooflines().length());
      for (double i = 0; i < rooflines().length(); i++) {
        const House kind = rooflines()[base::mod(i + offset, rooflines().length())];
        const double next = distance(base::str(kind));
        if (next > best) {
          place->kind = *base::enumFrom<BuildingKind>(base::str(kind));
          best = next;
        }
      }
    }
    // The reservation may have housed a wider, lower building. Its replacement must keep its own proportions.
    const auto dimensions = envelopes[*base::enumFrom<House>(base::str(place->kind))];
    const double width = dimensions[0];
    const double depth = dimensions[1];
    const double height = dimensions[2];
    const double scale = base::min(place->width / width, place->depth / depth, place->height / height);
    place->width = width * scale;
    place->depth = depth * scale;
    place->height = height * scale;
    const auto row = neighbours.get(base::str(place->kind));
    if (row)
      row->push(place);
    else
      neighbours.set(base::str(place->kind), {place});
  }
}

}  // namespace cl::client
