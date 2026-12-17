#include "client/world/buildings/layout.h"

#include "base/inexact.h"
#include "client/world/buildings/blockCourts.h"
#include "client/world/buildings/cornerLots.h"
#include "client/world/buildings/dimensions.h"
#include "client/world/buildings/frontageRows.h"
#include "client/world/buildings/interiorLots.h"
#include "client/world/buildings/lodFiles.h"
#include "client/world/buildings/neighbourShops.h"
#include "client/world/buildings/objectiveLandmarks.h"
#include "client/world/buildings/plantedFurniture.h"
#include "client/world/buildings/plots.h"
#include "client/world/buildings/residences.h"
#include "client/world/buildings/streetside.h"
#include "client/world/drawnGround.h"
#include "client/world/fields.h"
#include "client/world/furniturePlan.h"
#include "client/world/overlook.h"
#include "client/world/placements.h"
#include "client/world/plates/commercial.h"
#include "client/world/plates/landmarks.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

namespace {

struct BlocksCampSouthB {
  double x;
  double y;
  double width;
  double depth;
  double height;
  double bottom;
};
CL_FIELDS(BlocksCampSouthB, x, y, width, depth, height, bottom);

struct NearbyS {
  double x;
  double y;
};
CL_FIELDS(NearbyS, x, y);

}  // namespace

base::Array<base::Ref<BuildingPlace>> buildingPlaces(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                                     base::Array<base::Ref<ShopBay>> shops) {
  const auto grid = sceneryGrid(map);
  const base::Array<base::Ref<BuildingPlace>> places;
  const auto taken = base::create<Plots>();
  const auto overlook = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  for (const auto& p : plan->placements) {
    if (p->solid && p->layer != Layer::scenery && kit.get(p->part)) taken->add(kitVolume(p, kit[p->part]));
  }

  // Keep tall foreground roofs strictly south of every wash-court camp pit (e.g. 01 / SPOTLESS) so the
  // southern pit wall and camp stencil read 100% unobstructed at the 52 deg match camera.
  const auto discCamps = map->camps.filter([&](base::Ref<sim::MapCamp> c) { return c->type == "discs"; });
  const double tanPitch = base::inexact::tan((52 * base::inexact::PI) / 180);
  const auto blocksCampSouth = [&](base::Ref<BlocksCampSouthB> b) {
    if (b->height <= 2.05) return false;
    for (const auto& c : discCamps) {
      if (b->y <= c->y + 2.0 || b->y > c->y + 12.2) continue;
      if (base::abs(b->x - c->x) > 6.0 + b->width * 0.28) continue;
      const double northFace = b->y - b->depth * 0.5;
      const double projNorth = northFace - (b->bottom + b->height) / tanPitch;
      if (projNorth < c->y + 6.25) return true;
    }
    return false;
  };

  const auto add = [&](base::Ref<Site> site, BuildingKind kind, double travel = 2, double scale = 1, double exterior = 0) {
    if (kind == BuildingKind::vehicle) {
      const auto vehicles =
          places.filter([&](base::Ref<BuildingPlace> p) { return p->kind == BuildingKind::vehicle || p->kind == BuildingKind::market_hauler; });
      const auto nearest = vehicles.reduce(
          [&](base::Opt<base::Ref<BuildingPlace>> a, base::Ref<BuildingPlace> p) -> base::Opt<base::Ref<BuildingPlace>> {
            return !a || base::inexact::hypot(site->x - p->x, site->y - p->y) < base::inexact::hypot(site->x - a->x, site->y - a->y)
                       ? base::Opt<base::Ref<BuildingPlace>>(p)
                       : a;
          },
          base::Opt<base::Ref<BuildingPlace>>{base::none});
      if (nearest && nearest->kind == BuildingKind::vehicle) kind = BuildingKind::market_hauler;
    }
    if (isPocketKind(base::str(kind)) && places.some([&](base::Ref<BuildingPlace> p) {
          return p->kind == kind && base::inexact::hypot(site->x - p->x, site->y - p->y) < 16 + travel;
        }))
      return false;
    if ((kind == BuildingKind::bao || kind == BuildingKind::bao_arcade || kind == BuildingKind::canteen_window) &&
        (places.some([&](base::Ref<BuildingPlace> p) {
          return p->kind == BuildingKind::bao_corner && base::inexact::hypot(site->x - p->x, site->y - p->y) < 19 + travel;
        }) ||
         discCamps.some([&](base::Ref<sim::MapCamp> c) { return base::inexact::hypot(site->x - c->x, site->y - c->y) < 13 + travel; })))
      return false;
    const auto width = envelopes()[base::str(kind)][0];
    const auto depth = envelopes()[base::str(kind)][1];
    const auto height = envelopes()[base::str(kind)][2];
    const auto placed = fitSolid<BuildingPlace>(
        grid,
        base::make<BuildingPlace>(
            {{.x = site->x, .y = site->y, .yaw = site->yaw, .width = width * scale, .depth = depth * scale, .height = height * scale}, kind, ROOF_Y}),
        travel, [&](base::Ref<BuildingPlace> b) {
          const auto a = bayBounds(b);
          if (blocksCampSouth(base::make<BlocksCampSouthB>(
                  {.x = b->x, .y = b->y, .width = b->width, .depth = b->depth, .height = b->height, .bottom = b->bottom})))
            return false;
          return a->left >= -exterior && a->top >= 0 && a->right <= map->width + exterior && a->bottom <= map->height && taken->available(b, a);
        });
    if (placed) {
      taken->add(*placed);
      places.push(*placed);
    }
    return placed != base::none;
  };

  // Frame the north and south-west rims of each starting base with dense architecture while keeping deg 48°..88° clear
  // for the illuminated SHOP storefront (base_shop_bay at 54°) and open skyline overlook over the western/eastern rail.
  for (const auto& base_ : map->bases) {
    const double direction = base_->team == sim::TeamName::A ? -1 : 1;
    const auto quay = [&](double degrees, BuildingKind kind, double scale) {
      const double angle = direction * degrees * base::inexact::PI / 180;
      const double radius = base_->r + 0.48 + envelopes()[base::str(kind)][1] * scale / 2;
      const auto site =
          base::make<Site>({.x = base_->x + base::inexact::sin(angle) * radius, .y = base_->y - base::inexact::cos(angle) * radius, .yaw = -angle});
      add(site, kind, 2.5, scale, 3.5);
    };
    quay(-4, BuildingKind::credence, 1.0);
    quay(22, BuildingKind::credence_gallery, 1.04);
    quay(-34, BuildingKind::longwave, 0.98);
    // Low rail planters keep the open skyline overlooks dressed without blocking the skyline towers behind the railing.
    quay(44, BuildingKind::planter_rain, 0.92);
    quay(72, BuildingKind::planter_rain, 0.92);
    // Off-screen west-south-west / south-east base rims carry dense architecture with exterior=3.5
    // while keeping deg 37°..84° open for base_shop_bay (59°) and both glowing skyline overlooks.
    quay(96, BuildingKind::rail_terrace, 1.02);
    quay(124, BuildingKind::credence_bourse, 1.02);
    quay(152, BuildingKind::longwave_arcade, 0.96);
    quay(-146, BuildingKind::bao_arcade, 0.96);
    quay(-54, BuildingKind::kiosk, 0.95);
  }
  cornerLots(map, plan, add);
  objectiveLandmarkPlaces(map, add);
  washCourtShops(map, add, places);
  for (const auto& s : yardLandmarks(map, plan)) {
    const auto kind = s->counter == ProxyCounter::charge    ? BuildingKind::charge
                      : s->counter == ProxyCounter::salvage ? BuildingKind::holdfast
                      : s->retail.has()                     ? *base::enumFrom<BuildingKind>(base::str(*s->retail))
                                                            : BuildingKind::holdfast;
    add(base::make<Site>({.x = s->x, .y = s->y, .yaw = s->yaw}), kind, 4, s->width / 4.8);
  }
  const auto brandFamily = [&](BuildingKind k) -> std::string {
    return base::startsWith(base::str(k), "kestrel")                                                    ? "kestrel"
           : base::startsWith(base::str(k), "longwave")                                                 ? "longwave"
           : k == BuildingKind::holdfast || k == BuildingKind::service_row || k == BuildingKind::charge ? "holdfast"
           : base::startsWith(base::str(k), "bao") || k == BuildingKind::canteen_window                 ? "bao"
                                                                                                        : base::str(k);
  };
  const auto nearby = [&](base::Ref<NearbyS> s, BuildingKind kind, double r) {
    return places.some([&](base::Ref<BuildingPlace> p) {
      return brandFamily(p->kind) == brandFamily(kind) && base::inexact::pow(p->x - s->x, 2) + base::inexact::pow(p->y - s->y, 2) < r * r;
    });
  };
  for (const auto& s : commercialBays(map, plan)) {
    const auto pick = *base::enumFrom<BuildingKind>(base::str(s->retail.orElse(ShopName::kestrel)));
    if (!nearby(base::make<NearbyS>({.x = s->x, .y = s->y}), pick, 18)) add(base::make<Site>({.x = s->x, .y = s->y, .yaw = s->yaw}), pick, 2);
  }
  // Lay continuous shopfront rows along the lanes BEFORE parking forecourt furniture and service vans,
  // so prime north frontage holds lit facades instead of dead gaps behind Defense Nodes.
  const double firstInfill = places.length();
  frontageRows(map, plan, add, places);
  const auto infill = places.slice(firstInfill);
  forecourtFurniture(map, plan, add);
  for (const auto& s : shops) {
    if (!nearby(base::make<NearbyS>({.x = s->x, .y = s->y}), *base::enumFrom<BuildingKind>(base::str(s->brand)), 12))
      add(base::make<Site>({.x = s->x, .y = s->y, .yaw = s->yaw}), *base::enumFrom<BuildingKind>(base::str(s->brand)), .5);
  }
  heritageCorner(map, add);
  blockCourts(map, add);
  interiorLots(map, places, add);
  // A van needs more room than the bench its site was laid out with: it may look further for a free plot.
  for (const auto& s : furniturePlan(map, plan, kit, shops))
    add(base::make<Site>({.x = s->x, .y = s->y, .yaw = s->yaw}),
        s->kind == StreetPropKind::truck ? BuildingKind::vehicle : *base::enumFrom<BuildingKind>(base::str(s->kind)),
        s->kind == StreetPropKind::truck ? 3 : .5);
  plantedFurniture(places);
  residentialLots(places, {{House::tenement, envelopes()["tenement"]},
                           {House::courtyard, envelopes()["courtyard"]},
                           {House::courtyard_west, envelopes()["courtyard-west"]},
                           {House::trades_house, envelopes()["trades-house"]},
                           {House::laundry_roof, envelopes()["laundry-roof"]},
                           {House::brass_walkup, envelopes()["brass-walkup"]}});
  neighbourShops(places, infill);
  // Nothing of the upper city stands in the opening over the lower promenade. The buildings are planned as if the
  // opening were not there and then left out, so that the rest of the map is laid out exactly as without it.
  // Furniture stands on the deck, so none where the deck is open beside a base; buildings there get a foundation.
  const auto open = openDrop(map);
  return places.filter([&](base::Ref<BuildingPlace> p) {
    const auto box = bayBounds(p);
    return !boxInOverlook(overlook, base::make<BoxInOverlookBox>({.left = box->left, .right = box->right, .top = box->top, .bottom = box->bottom})) &&
           !(isStreetFurniture(base::str(p->kind)) && overDrop(open, p));
  });
}

}  // namespace cl::client
