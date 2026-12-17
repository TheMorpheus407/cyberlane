#include "client/world/buildings/frontageRows.h"

#include "base/inexact.h"
#include "client/world/buildings/catalog.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/edges.h"

namespace cl::client {

static base::Array<BuildingKind> mainStreet();
static base::Array<BuildingKind> sideStreet();
static base::Array<BuildingKind> smallShops();
static base::Array<BuildingKind> pocketShops();
static bool neighbouringFacade(double x, double y, double reach, base::Array<base::Ref<BuildingPlace>> buildings);

static base::Array<BuildingKind> mainStreet() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::longwave_arcade, BuildingKind::bao_arcade, BuildingKind::market_hall,
                                                               BuildingKind::service_row, BuildingKind::rail_terrace};
  return value;
}

static base::Array<BuildingKind> sideStreet() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::service_row, BuildingKind::rail_terrace, BuildingKind::market_hall,
                                                               BuildingKind::bao_arcade, BuildingKind::longwave_arcade};
  return value;
}

static base::Array<BuildingKind> smallShops() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::kestrel,  BuildingKind::longwave, BuildingKind::charge,
                                                               BuildingKind::holdfast, BuildingKind::overvolt, BuildingKind::transit_booth,
                                                               BuildingKind::spotless, BuildingKind::bao};
  return value;
}

static base::Array<BuildingKind> pocketShops() {
  static thread_local const base::Array<BuildingKind> value = {BuildingKind::canteen_window, BuildingKind::stair_hall,   BuildingKind::parcel_window,
                                                               BuildingKind::meter_room,     BuildingKind::cooler_booth, BuildingKind::parts_locker};
  return value;
}

static bool neighbouringFacade(double x, double y, double reach, base::Array<base::Ref<BuildingPlace>> buildings) {
  for (const auto& p : buildings) {
    if (isPocketKind(base::str(p->kind)) ||
        base::Array<std::string>{"bench", "planter", "planter-hazel", "planter-rain", "vehicle", "market-hauler"}.includes(base::str(p->kind)))
      continue;
    const double dx = x - p->x, dz = y - p->y, c = base::inexact::cos(p->yaw), s = base::inexact::sin(p->yaw);
    const double across = base::max(0, base::abs(dx * c - dz * s) - p->width / 2);
    const double forward = base::max(0, base::abs(dx * s + dz * c) - p->depth / 2);
    if (base::inexact::hypot(across, forward) <= reach) return true;
  }
  return false;
}

void frontageRows(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, PlaceOnPlot add, base::Array<base::Ref<BuildingPlace>> buildings) {
  const auto edges = plan->loops.map([&](base::Array<double> loop) { return base::create<StreetEdge>(loop); });
  const auto brandFamily = [&](BuildingKind k) -> std::string {
    if (base::startsWith(base::str(k), "kestrel")) return "kestrel";
    if (base::startsWith(base::str(k), "longwave")) return "longwave";
    if (k == BuildingKind::holdfast || k == BuildingKind::service_row || k == BuildingKind::charge) return "holdfast";
    return base::str(k);
  };
  const auto onBaseOverlook = [&](double x, double y) {
    for (const auto& base_ : map->bases) {
      const double side = base_->team == sim::TeamName::A ? -1 : 1;
      const double dx = (x - base_->x) * side;
      const double dy = y - base_->y;
      const double r = base::inexact::hypot(dx, dy);
      if (r < base_->r - 1.5 || r > base_->r + 7.5) continue;
      const double ang = base::inexact::atan2(dx, -dy);
      // Reserve deg 24°..86° for the open skyline overlooks (24°..51° and 67°..86°) and the hero SHOP bay (59°).
      if (ang > 0.42 && ang < 1.50) return true;
    }
    return false;
  };
  const auto install = [&](base::Ref<StreetEdge> edge, double pos, BuildingKind kind, double scale, double gap, std::string tag = "") {
    const auto envelope = envelopes()[base::str(kind)];
    const double w = envelope[0], d = envelope[1], h = envelope[2];
    const auto frame = edge->frame(pos, w * scale);
    if (onBaseOverlook(frame->x, frame->y)) return false;
    // Along the near side of a street, retain sight over the parapet to units on the far side of the shop.
    // On Backstreet's wide southern curb, pull low urban sheds/kiosks (h <= 3.6 m) closer behind the curb so the
    // southern edge reads dressed and solid below combat sightlines rather than as an empty dark void.
    const bool backstreetLowSouth = map->id == "backstreet" && tag == "lane" && frame->ny < -0.35 && h * scale <= 3.65;
    const double sight = base::max(0, -frame->ny) * (h * scale * (backstreetLowSouth ? 0.22 : 0.46));
    const bool northLane = tag == "lane" && frame->ny > 0.35;
    for (const auto& offset : base::Array<double>{0, .45, 1.0}) {
      // Pull north-facing lane shopfronts closer to the far curb so lit ground-floor windows sit inside the match camera.
      const double setback = (northLane ? 0.52 : 0.64) + d * scale / 2 + sight + gap + offset;
      const auto site = base::make<Site>({.x = frame->x - setback * frame->nx, .y = frame->y - setback * frame->ny, .yaw = frame->yaw});
      const bool small = isPocketKind(base::str(kind));
      const bool isFurn =
          kind == BuildingKind::planter_rain || kind == BuildingKind::planter_hazel || kind == BuildingKind::planter || kind == BuildingKind::bench;
      const double distance = isFurn ? 3.6 : small ? 9 : w > 7 ? 16 : 10;
      const auto fam = brandFamily(kind);
      if (buildings.some([&](base::Ref<BuildingPlace> p) {
            return (p->kind == kind || (w > 7 && brandFamily(p->kind) == fam)) && base::inexact::hypot(site->x - p->x, site->y - p->y) < distance;
          }))
        continue;
      if (small) {
        const bool attach = neighbouringFacade(site->x, site->y, w * scale * .5 + .65, buildings);
        if (!attach && !openBay(base::str(kind))) continue;
        const double interval = attach ? 4.1 : 9.2;
        if (buildings.some([&](base::Ref<BuildingPlace> p) {
              return isPocketKind(base::str(p->kind)) && base::inexact::hypot(site->x - p->x, site->y - p->y) < interval;
            }))
          continue;
      }
      if (add(site, kind, 0, scale)) return true;
    }
    return false;
  };
  // Reserve long frontages before placing anything that could split a continuous shop row into small lots.
  for (double pass = 0; pass < 3; pass++)
    for (double block = 0; block < edges.length(); block++) {
      const auto edge = edges[block];
      const double pitch = base::Array<double>{9.85, 4.3, 2.15}[pass], count = base::max(1, base::floor(edge->length / pitch));
      for (double i = 0; i < count; i++) {
        const double pos = (i + .5) * edge->length / count;
        const auto frame = edge->frame(pos, pitch);
        const auto tag = streetDistrict(map, frame->x, frame->y);
        const bool north = frame->y < map->height / 2;
        const double district = base::floor(frame->x / 25) + (north ? 3 : 0) + block;
        const double scale = base::Array<double>{1, .96, .95}[pass];
        const auto candidates = pass == 0 ? tag == "lane" ? mainStreet() : sideStreet() : pass == 1 ? smallShops() : pocketShops();
        const double first = base::mod(i * 11 + district + base::floor(i / 4), candidates.length());
        bool fitted = false;
        for (double j = 0; j < candidates.length(); j++) {
          const auto kind = candidates[base::mod(first + j, candidates.length())];
          if (install(edge, pos, kind, scale, pass == 1 ? .09 : 0, tag)) {
            fitted = true;
            break;
          }
        }
        // The small ramp landings provide seats and planted troughs for the adjacent counters; lane gaps take low planters.
        if (!fitted && pass == 2 && tag == "link" && !install(edge, pos, BuildingKind::bench, .94, .12)) {
          install(edge, pos, BuildingKind::planter_rain, .9, .08);
        } else if (!fitted && pass == 2 && (tag == "lane" || tag == "trench" || tag == "alley" || tag == "pit" || tag == "pocket")) {
          if (!install(edge, pos, BuildingKind::planter_rain, .92, .08)) install(edge, pos, BuildingKind::bench, .92, .08);
        }
        // The two short ramps have wedge-shaped shoulders. A staggered service desk can occupy
        // the deep end of a shoulder without hanging a building across the thin end.
        if (!fitted && pass == 1 && tag == "link") {
          for (const auto& offset : base::Array<double>{-1.3, 1.3}) {
            if (install(edge, pos + offset, BuildingKind::overvolt, .91, 0) || install(edge, pos + offset, BuildingKind::kiosk, .94, .04)) break;
          }
        }
      }
    }
}

}  // namespace cl::client
