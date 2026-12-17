#include "client/world/buildings/neighbourShops.h"
#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

static base::Array<BuildingKind> shops();
static base::Set<BuildingKind> interchangeable();

static base::Array<BuildingKind> shops() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::transit_booth, BuildingKind::overvolt, BuildingKind::spotless,
                                                               BuildingKind::substation,    BuildingKind::longwave, BuildingKind::holdfast,
                                                               BuildingKind::kestrel,       BuildingKind::kiosk,    BuildingKind::charge};
  return value;
}

static base::Set<BuildingKind> interchangeable() {
  static thread_local const auto value = base::Set<BuildingKind>::from(shops());
  return value;
}

/** A landmark keeps its address. Interchangeable infill lots can use a different native frontage. */
void neighbourShops(base::Array<base::Ref<BuildingPlace>> places, base::Array<base::Ref<BuildingPlace>> infill) {
  const auto available =
      base::Set<base::Ref<BuildingPlace>>::from(infill.filter([&](base::Ref<BuildingPlace> p) { return interchangeable().has(p->kind); }));
  const base::Map<BuildingKind, base::Array<base::Ref<BuildingPlace>>> occupied;
  const auto reserve = [&](base::Ref<BuildingPlace> shop) {
    const auto neighbours = occupied.get(shop->kind);
    if (neighbours)
      (*neighbours).push(shop);
    else
      occupied.set(shop->kind, base::Array<base::Ref<BuildingPlace>>{shop});
  };
  for (const auto& place : places)
    if (!available.has(place)) reserve(place);
  for (const auto& site : available) {
    const auto distance = [&](BuildingKind kind) {
      double nearest = 1;
      for (const auto& p : occupied.get(kind).orElse(base::Array<base::Ref<BuildingPlace>>{})) {
        nearest = base::min(nearest, base::inexact::pow((p->x - site->x) / 39, 2) + base::inexact::pow((p->y - site->y) / 24, 2));
      }
      return nearest;
    };
    double best = distance(site->kind);
    base::Opt<base::Ref<BuildingPlace>> replacement = base::none;
    for (const auto& candidate : shops()) {
      if (best >= 1) break;
      const auto dims = envelopes()[base::str(candidate)];
      const double w = dims[0];
      const double d = dims[1];
      const double h = dims[2];
      const double scale = base::min(site->width / w, site->depth / d, site->height / h);
      // Keep a full-sized shop against its pavement even on a narrow plot.
      if (scale < .66 || scale > 1.34 || w * scale * d * scale < .76 * site->width * site->depth) continue;
      const double next = distance(candidate);
      if (next > best) {
        best = next;
        replacement = base::make<BuildingPlace>(*site);
        (*replacement)->kind = candidate;
        (*replacement)->width = w * scale;
        (*replacement)->depth = d * scale;
        (*replacement)->height = h * scale;
      }
    }
    if (replacement) *site = **replacement;
    reserve(site);
  }
}

}  // namespace cl::client
