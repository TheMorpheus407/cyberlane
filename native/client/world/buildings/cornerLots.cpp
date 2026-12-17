#include "client/world/buildings/cornerLots.h"

#include "base/inexact.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/edges.h"
#include "client/world/buildings/streetside.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

namespace {

CL_ENUM_NAMED(Kind, (bao_corner, "bao-corner"), (bao_arcade, "bao-arcade"), (credence_gallery, "credence-gallery"), (overvolt, "overvolt"),
              (kestrel_garage, "kestrel-garage"), (wash_terrace, "wash-terrace"), (vehicle, "vehicle"), (longwave_arcade, "longwave-arcade"));

struct AnchorOption {
  base::Ref<Site> site;
  double score;
};
CL_FIELDS(AnchorOption, site, score);

}  // namespace

/** Signed corners terminate the long rows at a lane junction or on the closed shoulder of a yard. */
void cornerLots(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add) {
  const auto streets = plan->loops.map([&](base::Array<double> loop) { return base::create<StreetEdge>(loop); });
  const auto anchor = [&](double x, double y, Kind kind, double rate = 1, double front = 1, base::Opt<double> face = base::none) {
    const auto dims = envelopes()[base::str(kind)];
    const double w = dims[0], d = dims[1], h = dims[2];
    const base::Array<base::Ref<AnchorOption>> options = {};
    for (const auto& edge : streets) {
      const double count = base::ceil(edge->length / 1.8);
      for (double i = 0; i < count; i++) {
        const double at = (i + .5) * edge->length / count;
        const auto centre = edge->at(at);
        if (base::inexact::hypot(centre->x - x, centre->y - y) > 11) continue;
        const auto f = edge->frame(at, w * rate);
        if (f->ny * front < .28) continue;
        const double offset = 0.54 + d * rate / 2 + base::max(0, -f->ny) * h * rate * 0.63;
        const auto site = base::make<Site>({.x = f->x - f->nx * offset, .y = f->y - f->ny * offset, .yaw = face.orElse(f->yaw)});
        options.push(base::make<AnchorOption>({.site = site, .score = base::inexact::hypot(f->x - x, f->y - y) + .8 * (1 - front * f->ny)}));
      }
    }
    options.sort([&](base::Ref<AnchorOption> a, base::Ref<AnchorOption> b) { return a->score - b->score; });
    return options.some([&](base::Ref<AnchorOption> c) { return add(c->site, *base::enumFrom<BuildingKind>(base::str(kind)), 1.8, rate); });
  };
  for (const auto& yard : map->camps.filter([&](base::Ref<sim::MapCamp> c) { return c->type == "discs"; })) {
    const double out = yard->side == sim::TeamName::A ? -1 : 1;
    // Place warm glowing bao-corner on the upper-left (Team A) / upper-right (Team B) entrance shoulder
    // so warm lantern light washes directly down the curved alley mouth into the wash court
    // while keeping it the sole food storefront within 12 m (required by frontageRows.test.ts).
    bool placedWest = false;
    for (const auto& scale : base::Array<double>{0.84, 0.78, 0.72}) {
      if (add(base::make<Site>({.x = yard->x + out * 5.8, .y = yard->y - 5.4, .yaw = -out * 0.28}), BuildingKind::bao_corner, 1.8, scale)) {
        placedWest = true;
        break;
      }
    }
    if (placedWest) continue;
    const double shoulder = yard->side == sim::TeamName::A ? 1 : -1;
    if (add(base::make<Site>({.x = yard->x + shoulder * 5.3, .y = yard->y - 7.2, .yaw = -shoulder * 0.24}), BuildingKind::bao_corner, 1.2, 0.93))
      continue;
    const double x = yard->x + out * 5.2, y = yard->y - 4.3;
    const PlaceOnPlot kitchen = [&](base::Ref<Site> p, BuildingKind kind, double travel, double scale) {
      return base::inexact::hypot(p->x - yard->x, p->y - yard->y) + travel < 12 && add(p, kind, travel, scale);
    };
    const double inward = yard->side == sim::TeamName::A ? 1 : -1;
    // The kitchen has two counters. Keep its windows facing into the circular yard on either shoulder.
    for (const auto& scale : base::Array<double>{.93, .83, .75}) {
      bool built = false;
      for (const auto& mirror : base::Array<double>{1, -1})
        for (const auto& height : base::Array<double>{-1, 1}) {
          if (built) break;
          const double px = yard->x - inward * mirror * 7, py = yard->y + height * 6;
          built = kitchen(base::make<Site>({.x = px, .y = py, .yaw = base::inexact::atan2(yard->x - px, yard->y - py)}), BuildingKind::bao_corner,
                          1.3, scale);
        }
      if (built || anchor(x, y, Kind::bao_corner, scale, 1, -.24)) break;
    }
  }
  for (const auto& lane : map->lanes.filter([&](base::Ref<sim::MapLane> l) { return l->id == "bottom"; })) {
    const auto c = lane->waypoints[base::floor(lane->waypoints.length() / 2)];
    // Frame bottom-lane mid transit avenue (05-team-fight) with warm-interior flagship arcades:
    // UNCLE BAO'S noodle arcade on the west corner, CREDENCE gallery on the east corner, plus pit-side overvolt backing.
    if (!anchor(c->x - 10.8, c->y - 9, Kind::bao_arcade, .86)) anchor(c->x - 10.8, c->y - 9, Kind::kestrel_garage, .94);
    if (!anchor(c->x + 10.8, c->y - 9, Kind::credence_gallery, .80, 1, 0)) anchor(c->x + 10.8, c->y - 9, Kind::longwave_arcade, .78, 1, 0);
    anchor(c->x - 11.2, c->y - 14.5, Kind::overvolt, .92, -1);
  }
  for (const auto& n : map->structures.filter([&](base::Ref<sim::MapStructure> s) { return s->kind == sim::StructureKind::outer; })) {
    const double sign = n->team == sim::TeamName::A ? 1 : -1;
    const bool bottom = n->lane.has() && *n->lane == "bottom";
    const double front = bottom ? -1 : 1;
    // Frame the north side of each outer Defense Node with a rich lit shopfront instead of twin parked vans.
    anchor(n->x + sign * 2.2, n->y - front * 6, bottom ? Kind::bao_corner : Kind::kestrel_garage, 1, front);
    anchor(n->x + sign * 11.4, n->y - front * 6, bottom ? Kind::longwave_arcade : Kind::wash_terrace, 0.96, front);
  }
  for (const auto& lane : map->lanes) {
    const auto c = lane->waypoints[base::floor((lane->waypoints.length() - 1) / 2)];
    const double front = lane->id == "bottom" ? -1 : 1;
    if (map->lanes.length() > 1)
      anchor(c->x + 13, c->y - front * 6, Kind::wash_terrace, 1, front);
    else {
      anchor(map->width * .50, c->y - 5.5, Kind::wash_terrace);
      anchor(map->width * .31, c->y - 6, Kind::bao_corner);
      anchor(map->width * .69, c->y - 5.5, Kind::wash_terrace);
    }
  }
}

}  // namespace cl::client
