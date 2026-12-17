#include "client/world/streetSigns.h"

#include "base/inexact.h"
#include "client/world/drawnGround.h"
#include "client/world/fields.h"
#include "client/world/overlook.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"
#include "client/world/streetClearance.h"

namespace cl::client {

static base::Set<std::string> SELF_BRANDED();

// Buildings that already display an iconic open shopfront or crisp branded fascia on their ground floor —
// never hang a horizontal sign across their open doorways, counters, or baked brand header (pair with corner blades instead).
/** Scale of the neon street lamp against its surveyed envelope. */
constexpr double LAMP_HEIGHT = 1.3;

static base::Set<std::string> SELF_BRANDED() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "spotless",
      "holdfast",
      "charge",
      "service-row",
      "credence",
      "credence-gallery",
      "credence-bourse",
      "kestrel",
      "kestrel-garage",
      "bao",
      "bao-corner",
      "overvolt",
      "longwave",
  });
  return value;
}

namespace {
struct TryAddNudgedOpts {
  double elev;
  double sx;
  double sy;
  double sz;
  bool solid;
};
CL_FIELDS(TryAddNudgedOpts, elev, sx, sy, sz, solid);
}  // namespace

/**
 * Place illuminated base SHOP bays, layered cyberpunk skyline towers beyond each base railing,
 * glowing neon brand signs at match-camera sightline height, and warm curb bollard lanterns across
 * both District and Backstreet (lanes, alleys, camp entries, and base terraces).
 * Every part is strictly verified against the core's walkable navigation grid and kept clear of
 * neighbouring lanterns, benches, planters, booths, and barrier walls so no two props collide or clip.
 */
base::Array<base::Ref<WorldPlacement>> streetSignPlacements(base::Ref<sim::MapData> map, base::Record<base::Ref<KitDims>> kit,
                                                            base::Array<base::Ref<BuildingPlace>> buildings,
                                                            base::Array<base::Ref<BuildingPlace>> lowerCity,
                                                            base::Array<base::Ref<LampSite>> lanterns, base::Array<base::Ref<WorldPlacement>> walls) {
  const auto grid = sceneryGrid(map);
  const auto overlook = southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}));
  const auto open = openDrop(map);
  const base::Array<base::Ref<WorldPlacement>> out{};
  const auto has = [&](std::string part) {
    return kit.has(part);
  };
  const auto pick = [&](base::Array<std::string> candidates) -> base::Null<std::string> {
    return candidates.find(has);
  };

  const auto isGroundFixture = [&](std::string part) {
    return part == "street_lamp_neon" || part == "street_bollard_lamp" || part == "vending_glow" || part == "neon_signboard" ||
           part == "street_bike" || part == "roof_ac" || part == "roof_vent";
  };

  const auto solidWalls = walls.filter([&](base::Ref<WorldPlacement> w) { return w->layer == Layer::wall; });

  const auto clearOfFurnitureAndLanterns = [&](base::Ref<WorldPlacement> p, base::Ref<KitDims> dims) {
    if (!isGroundFixture(p->part)) return true;
    const auto hw = dims->dims[0] * p->sx * 0.40;
    const auto hd = dims->dims[2] * p->sz * 0.34;
    const auto rad = base::max(hw, hd);
    // Never collide with Victorian quay lanterns (lampSites).
    for (const auto& l : lanterns) {
      if (base::inexact::hypot(l->x - p->x, l->y - p->y) < rad + 1.25) return false;
    }
    // Never collide with placed buildings, benches, planters, booths, or vehicles.
    for (const auto& b : buildings) {
      if (b->bottom < 0) continue;
      const auto dx = p->x - b->x, dz = p->y - b->y;
      const auto c = base::inexact::cos(b->yaw), s = base::inexact::sin(b->yaw);
      const auto localX = base::abs(dx * c - dz * s);
      const auto localZ = base::abs(dx * s + dz * c);
      if (localX < b->width * 0.5 + hw + 0.08 && localZ < b->depth * 0.5 + hd + 0.06) return false;
    }
    // Keep street fixtures clear of the front masonry/rail body of solid barriers so bollards never clip guardrails,
    // while allowing curb fixtures to stand cleanly on the sidewalk deck just behind open frontage railings.
    for (const auto& w : solidWalls) {
      if (base::abs(w->x - p->x) > 3.2 || base::abs(w->y - p->y) > 3.2) continue;
      const auto wd = kit.get(w->part);
      if (!wd) continue;
      const auto isOpenRail = w->part == "frontage_rail_4m" || w->part == "service_fence_2m";
      const auto dx = p->x - w->x, dz = p->y - w->y;
      const auto c = base::inexact::cos(w->yaw), s = base::inexact::sin(w->yaw);
      const auto lx = dx * c - dz * s;
      const auto lz = dx * s + dz * c;
      const auto backDepth = isOpenRail ? -0.18 : wd->bbox_min[2] * w->sz - hd * 0.55;
      const auto minX = wd->bbox_min[0] * w->sx - hw * 0.45;
      const auto maxX = wd->bbox_max[0] * w->sx + hw * 0.45;
      const auto maxZ = wd->bbox_max[2] * w->sz + hd * 0.55;
      if (lx > minX && lx < maxX && lz > backDepth && lz < maxZ) return false;
    }
    return true;
  };

  const auto tryAdd = [&](base::Ref<WorldPlacement> p, double minGap = 4.2, double samePartGap = 19, bool checkOverlap = true,
                          bool checkScene = false) {
    const auto dims = kit.get(p->part);
    if (!dims) return false;
    const auto vol = kitVolume(p, *dims);
    if (occupiedCells(grid, base::make<Volume>({.x = vol->x, .y = vol->y, .width = vol->width, .depth = vol->depth, .yaw = vol->yaw}),
                      OccupiedCellsLayer::open)
            .length() > 0)
      return false;
    // Nothing of the upper city stands in the opening over the lower promenade, and no street piece (signs hang on
    // their buildings) where the deck beside a base is open.
    if (p->elev >= 0 && inOverlook(overlook, p->x, p->y)) return false;
    if (p->elev >= 0 && !base::startsWith(p->part, "sign_") && overDrop(open, vol)) return false;
    if (checkScene && !clearOfFurnitureAndLanterns(p, *dims)) return false;
    if (checkOverlap) {
      for (const auto& prev : out) {
        if (base::startsWith(prev->part, "skyline_tower_") != base::startsWith(p->part, "skyline_tower_")) continue;
        const auto d = base::inexact::hypot(prev->x - p->x, prev->y - p->y);
        if (d < minGap) return false;
        if (prev->part == p->part && d < samePartGap) return false;
      }
    } else if (isGroundFixture(p->part)) {
      for (const auto& prev : out) {
        if (!isGroundFixture(prev->part)) continue;
        if (base::inexact::hypot(prev->x - p->x, prev->y - p->y) < base::max(1.25, minGap)) return false;
      }
    }
    out.push(p);
    return true;
  };

  /** Try placing a sidewalk fixture at (x, y) and fall back to small nearby tangent/setback nudges if blocked by a bench/lantern. */
  const auto tryAddNudged = [&](std::string part, double x, double y, double yaw, base::Ref<TryAddNudgedOpts> opts, double minGap, double samePartGap,
                                base::Array<std::tuple<double, double>> nudges = {
                                    {0, 0},
                                    {0, 0.18},
                                    {0, -0.18},
                                    {-0.9, 0},
                                    {0.9, 0},
                                    {-0.9, 0.18},
                                    {0.9, 0.18},
                                    {-1.7, 0},
                                    {1.7, 0},
                                    {-2.3, 0.15},
                                    {2.3, 0.15},
                                }) {
    const auto c = base::inexact::cos(yaw), s = base::inexact::sin(yaw);
    for (const auto& [tx, nz] : nudges) {
      const auto px = x + c * tx + s * nz;
      const auto py = y - s * tx + c * nz;
      if (tryAdd(place(part, Layer::scenery, px, py, yaw,
                       base::make<PlaceOpts>({.elev = opts->elev, .sx = opts->sx, .sy = opts->sy, .sz = opts->sz, .solid = opts->solid})),
                 minGap, samePartGap, false, true))
        return true;
    }
    return false;
  };

  // 1. Base hero SHOP storefront bay + glowing CREDENCE sign + raised skyline towers + full perimeter sidewalk dressing.
  const auto shopBayPart = pick({"base_shop_bay"});
  const auto towerA = pick({"skyline_tower_a"});
  const auto towerB = pick({"skyline_tower_b"});
  const auto bollardPart = pick({"street_bollard_lamp"});
  const auto vendingPart = pick({"vending_glow"});
  const auto bikePart = pick({"street_bike"});
  const auto signboardPart = pick({"neon_signboard"});
  const auto lampPart = pick({"street_lamp_neon"});
  const auto roofAcPart = pick({"roof_ac"});
  const auto roofVentPart = pick({"roof_vent"});
  const auto credenceSign = pick({"sign_credence", "sign_shop"});
  const auto bladeViolet = pick({"sign_blade_opaline", "sign_opaline"});
  const auto bladeCyan = pick({"sign_blade_sirene", "sign_sirene"});

  for (const auto& base_ : map->bases) {
    const auto west = base_->team == sim::TeamName::A;
    const double side = west ? -1 : 1;
    const auto polar = [&](double deg, double dr) -> std::tuple<double, double> {
      const auto a = side * (deg * base::inexact::PI / 180);
      const auto r = base_->r + dr;
      return {base_->x + base::inexact::sin(a) * r, base_->y - base::inexact::cos(a) * r};
    };

    // Hero illuminated 3-window SHOP bay right along the NW/NE base rim (deg 59°), clear of shop_terminal (53°).
    if (shopBayPart.has()) {
      const auto ang = side * (59 * base::inexact::PI / 180);
      const auto [sx, sz] = polar(59, 1.46);
      tryAdd(place(*shopBayPart, Layer::scenery, sx, sz, -ang,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y,
                       .sx = 0.88,
                       .sy = 0.84,
                       .sz = 0.90,
                       .solid = true,
                   })),
             1.0, 1.0, false);
    }

    // Glowing CREDENCE fascia sign on the adjacent north Credence bay.
    if (credenceSign.has()) {
      const auto bay = buildings
                           .filter([&](base::Ref<BuildingPlace> b) {
                             return (b->kind == BuildingKind::credence || b->kind == BuildingKind::credence_gallery) &&
                                    base::inexact::hypot(b->x - base_->x, b->y - base_->y) < base_->r + 12;
                           })
                           .sort([&](base::Ref<BuildingPlace> a, base::Ref<BuildingPlace> b) {
                             return (a->kind == BuildingKind::credence ? 0 : 1) - (b->kind == BuildingKind::credence ? 0 : 1);
                           })
                           .get(0);
      if (bay) {
        const auto [fx, fz] = bayPoint(*bay, 0, bay->depth * 0.50 + 0.08);
        tryAdd(place(*credenceSign, Layer::scenery, fx, fz, bay->yaw,
                     base::make<PlaceOpts>({.elev = ROOF_Y + 0.85, .sx = 0.90, .sy = 0.90, .sz = 1, .solid = true})),
               1.5, 10);
      }
    }

    // Layered cyberpunk skyline rising unmistakably in the upper-left overlook cut (deg 24°..50° directly above CREDENCE
    // and deg 68°..86° left of SHOP) — elevated so glowing golden/cyan window storeys & neon fins are clearly in frame at 52°!
    if (towerA.has() && towerB.has()) {
      const auto yawIn = west ? 0.46 : -0.46;
      const auto yawIn2 = west ? 0.86 : -0.86;
      const auto [t1x, t1z] = polar(41, 3.0);
      const auto [t2x, t2z] = polar(31, 3.4);
      const auto [t3x, t3z] = polar(70, 3.4);
      const auto [t4x, t4z] = polar(80, 4.0);
      const auto [t5x, t5z] = polar(36, 6.2);
      const auto [t6x, t6z] = polar(27, 8.2);
      const auto [t7x, t7z] = polar(74, 8.2);
      const auto skylineSpecs = base::Array<std::tuple<std::string, double, double, double, double, double>>{
          {*towerB, t1x, t1z, -2.4, 0.94, yawIn},  {*towerA, t2x, t2z, -2.8, 0.92, yawIn * 0.68}, {*towerA, t3x, t3z, -3.2, 0.94, yawIn2},
          {*towerB, t4x, t4z, -3.6, 0.94, yawIn2}, {*towerA, t5x, t5z, -1.8, 1.02, yawIn},        {*towerB, t6x, t6z, -1.4, 1.08, yawIn * 0.65},
          {*towerA, t7x, t7z, -2.2, 1.06, yawIn2},
      };
      const auto raised = skylineSpecs.map([&](std::tuple<std::string, double, double, double, double, double> spec) {
        const auto [part, x, z, elev, sc, yaw] = spec;
        return tryAdd(place(part, Layer::scenery, x, z, yaw,
                            base::make<PlaceOpts>({
                                .elev = elev,
                                .sx = sc,
                                .sy = sc,
                                .sz = sc,
                                .solid = false,
                            })),
                      3.0, 4.0, false);
      });
      // Tall glowing violet & cyan vertical neon blades perched on the two close towers: a blade whose tower could not
      // be placed would hang in the air.
      if (bladeViolet.has() && raised[0]) {
        const auto [bx, bz] = polar(42, 2.3);
        tryAdd(place(*bladeViolet, Layer::scenery, bx, bz, yawIn,
                     base::make<PlaceOpts>({
                         .elev = 2.2,
                         .sx = 1.14,
                         .sy = 1.14,
                         .sz = 1.1,
                         .solid = false,
                     })),
               2.0, 6.0, false);
      }
      if (bladeCyan.has() && raised[1]) {
        const auto [bx, bz] = polar(31, 2.5);
        tryAdd(place(*bladeCyan, Layer::scenery, bx, bz, yawIn * 0.68,
                     base::make<PlaceOpts>({
                         .elev = 2.0,
                         .sx = 1.14,
                         .sy = 1.14,
                         .sz = 1.1,
                         .solid = false,
                     })),
               2.0, 6.0, false);
      }
    }

    // Complete perimeter dressing across EVERY visible stretch of the base rim — north-center, north-east, east wall,
    // south rim, and west overlook: streetlamps, vending machines, neon signboards, parked bikes, and varied bollards
    // (all strictly off walkable ground and collision-checked against buildings, benches, lanterns, and walls).
    if (lampPart.has()) {
      for (const auto& deg : base::Array<double>{-52, -36, -22, -8, 6, 20, 36, 50, 68, 86, 108, 134, 158, -158, -130, -102, -74}) {
        const auto ang = side * (deg * base::inexact::PI / 180);
        const auto [lx, lz] = polar(deg, 0.88);
        tryAddNudged(*lampPart, lx, lz, -ang,
                     base::make<TryAddNudgedOpts>({
                         .elev = ROOF_Y,
                         .sx = 1.0,
                         .sy = 1.0,
                         .sz = 1.0,
                         .solid = true,
                     }),
                     1.5, 2.8);
      }
    }
    if (vendingPart.has()) {
      for (const auto& deg : base::Array<double>{-44, -26, -12, 2, 16, 73, 118, 148, -142, -88}) {
        const auto ang = side * (deg * base::inexact::PI / 180);
        const auto [vx, vz] = polar(deg, 1.12);
        tryAddNudged(*vendingPart, vx, vz, -ang,
                     base::make<TryAddNudgedOpts>({
                         .elev = ROOF_Y,
                         .sx = 0.98,
                         .sy = 0.96,
                         .sz = 0.98,
                         .solid = true,
                     }),
                     1.6, 4.0);
      }
    }
    if (signboardPart.has()) {
      for (const auto& deg : base::Array<double>{-32, -16, 11, 47, 78, 126, 166, -150, -116, -64}) {
        const auto ang = side * (deg * base::inexact::PI / 180);
        const auto [nx, nz] = polar(deg, 0.96);
        tryAddNudged(*signboardPart, nx, nz, -ang,
                     base::make<TryAddNudgedOpts>({
                         .elev = ROOF_Y,
                         .sx = 0.94,
                         .sy = 0.92,
                         .sz = 0.94,
                         .solid = true,
                     }),
                     1.5, 3.8);
      }
    }
    if (bikePart.has()) {
      for (const auto& [deg, dr, yawOff] : base::Array<std::tuple<double, double, double>>{{-40, 1.02, 1.25},
                                                                                           {-18, 1.02, 1.25},
                                                                                           {2, 1.05, 1.30},
                                                                                           {20, 1.02, 1.25},
                                                                                           {66, 1.00, 1.35},
                                                                                           {82, 1.02, 1.45},
                                                                                           {140, 1.05, 1.30},
                                                                                           {-95, 1.02, 1.30}}) {
        const auto ang = side * (deg * base::inexact::PI / 180);
        const auto [bx, bz] = polar(deg, dr);
        tryAddNudged(*bikePart, bx, bz, -ang + side * yawOff,
                     base::make<TryAddNudgedOpts>({
                         .elev = ROOF_Y,
                         .sx = 1.0,
                         .sy = 1.0,
                         .sz = 1.0,
                         .solid = true,
                     }),
                     1.4, 3.6);
      }
    }
    if (bollardPart.has()) {
      for (const auto& deg : base::Array<double>{-48, -28, -14, -2, 14, 30, 44, 71, 92, 114, 144, 172, -164, -136, -108, -80}) {
        const auto ang = side * (deg * base::inexact::PI / 180);
        const auto [px, pz] = polar(deg, 0.78);
        tryAddNudged(*bollardPart, px, pz, -ang,
                     base::make<TryAddNudgedOpts>({
                         .elev = ROOF_Y,
                         .sx = 1.0,
                         .sy = 1.0,
                         .sz = 1.0,
                         .solid = true,
                     }),
                     1.3, 2.2);
      }
    }

    // Preserve extra glowing neon accents on lower-city outer skyline towers visible at wider zooms.
    const auto skylineTowers =
        lowerCity
            .filter([&](base::Ref<BuildingPlace> t) {
              return (west ? t->x < -1.5 && t->x > -15 : t->x > map->width + 1.5 && t->x < map->width + 15) && base::abs(t->y - (base_->y - 6)) < 16;
            })
            .sort([&](base::Ref<BuildingPlace> a, base::Ref<BuildingPlace> b) {
              return base::inexact::hypot(a->x - base_->x, a->y - (base_->y - 8)) - base::inexact::hypot(b->x - base_->x, b->y - (base_->y - 8));
            });
    const auto skylineYaw = west ? 0.62 : -0.62;
    const auto skylineBlue = pick({"sign_overvolt", "sign_sirene"});
    if (skylineBlue.has() && skylineTowers.get(1)) {
      const auto t = skylineTowers[1];
      const auto topY = base::max(1.8, t->bottom + t->height * 0.54);
      tryAdd(place(*skylineBlue, Layer::scenery, t->x + (west ? t->depth * 0.45 : -t->depth * 0.45), t->y, skylineYaw,
                   base::make<PlaceOpts>({
                       .elev = topY,
                       .sx = 1.32,
                       .sy = 1.32,
                       .sz = 1.1,
                       .solid = true,
                   })),
             2.0, 8);
    }
  }

  // 2. Camp accents: fiery vertical BAO sign beside the upper-left noodle corner of each discs wash court.
  const auto bladeBao = pick({"sign_blade_bao", "sign_bao"});
  const auto overvoltSign = pick({"sign_overvolt", "sign_sirene"});
  for (const auto& camp : map->camps) {
    if (camp->type == "discs" && bladeBao.has()) {
      const double outDir = camp->side == sim::TeamName::A ? -1 : 1;
      const auto baoShop = buildings.find([&](base::Ref<BuildingPlace> b) {
        return (b->kind == BuildingKind::bao_corner || b->kind == BuildingKind::bao) &&
               base::inexact::hypot(b->x - (camp->x + outDir * 5.9), b->y - (camp->y - 5.1)) < 5.5;
      });
      if (baoShop) {
        const auto [fx, fz] = bayPoint(*baoShop, baoShop->width * 0.34 * -outDir, baoShop->depth * 0.50 + 0.12);
        tryAdd(place(*bladeBao, Layer::scenery, fx, fz, baoShop->yaw,
                     base::make<PlaceOpts>({.elev = ROOF_Y + 0.28, .sx = 0.92, .sy = 0.92, .sz = 1, .solid = true})),
               2.0, 12);
      }
    } else if (camp->type == "vendor" && overvoltSign.has()) {
      const auto shop = buildings.find([&](base::Ref<BuildingPlace> b) {
        return !SELF_BRANDED().has(base::str(b->kind)) && base::inexact::hypot(b->x - camp->x, b->y - camp->y) < 12 &&
               base::inexact::cos(b->yaw) > 0.45;
      });
      if (shop) {
        const auto [fx, fz] = bayPoint(*shop, 0, shop->depth * 0.50 + 0.08);
        tryAdd(place(*overvoltSign, Layer::scenery, fx, fz, shop->yaw,
                     base::make<PlaceOpts>({.elev = ROOF_Y + 0.68, .sx = 0.84, .sy = 0.84, .sz = 1, .solid = true})),
               2.5, 22);
      }
    }
  }

  // 3. Objective arena accents (LONGWAVE RELAY north framing banks).
  const auto sireneSign = pick({"sign_sirene"});
  const auto opalineSign = pick({"sign_opaline"});
  for (const auto& obj : map->objectives) {
    if (obj->type != "relay") continue;
    const auto frameShops =
        buildings
            .filter([&](base::Ref<BuildingPlace> b) {
              return b->y < obj->y - 4 && base::inexact::hypot(b->x - obj->x, b->y - obj->y) < 16 && base::inexact::cos(b->yaw) > 0.35;
            })
            .sort([&](base::Ref<BuildingPlace> a, base::Ref<BuildingPlace> b) { return a->x - b->x; });
    if (sireneSign.has() && frameShops.get(0)) {
      const auto b = frameShops[0];
      const auto [fx, fz] = bayPoint(b, 0, b->depth * 0.50 + 0.08);
      tryAdd(place(*sireneSign, Layer::scenery, fx, fz, b->yaw,
                   base::make<PlaceOpts>({.elev = ROOF_Y + 0.68, .sx = 0.84, .sy = 0.84, .sz = 1, .solid = true})),
             2.5, 14);
    }
    if (opalineSign.has() && frameShops.get(frameShops.length() - 1) && frameShops.length() > 1) {
      const auto b = frameShops[frameShops.length() - 1];
      const auto [fx, fz] = bayPoint(b, 0, b->depth * 0.50 + 0.08);
      tryAdd(place(*opalineSign, Layer::scenery, fx, fz, b->yaw,
                   base::make<PlaceOpts>({.elev = ROOF_Y + 0.68, .sx = 0.84, .sy = 0.84, .sz = 1, .solid = true})),
             2.5, 14);
    }
  }

  // 4. Lane & streetfront fascia signs + rhythmic vertical neon blades (3 blade varieties: OPALINE, SIRENE, BAO!).
  const auto isBackstreet = map->id == "backstreet";
  const auto laneCycle =
      base::Array<base::Null<std::string>>{
          pick({"sign_overvolt", "sign_sirene"}),
          pick({"sign_opaline"}),
          pick({"sign_kestrel", "sign_sirene"}),
          pick({"sign_credence", "sign_gloss"}),
          pick({"sign_meridian"}),
          pick({"sign_bao"}),
          pick({"sign_sirene"}),
          pick({"sign_gloss"}),
          pick({"sign_everrest"}),
      }
          .filter([&](base::Null<std::string> p) { return p.has(); })
          .map([&](base::Null<std::string> p) { return *p; });

  const auto bladeCycle =
      base::Array<base::Null<std::string>>{
          pick({"sign_blade_opaline", "sign_opaline"}),
          pick({"sign_blade_sirene", "sign_sirene"}),
          pick({"sign_blade_bao", "sign_meridian"}),
      }
          .filter([&](base::Null<std::string> p) { return p.has(); })
          .map([&](base::Null<std::string> p) { return *p; });

  const auto southFacing =
      buildings
          .filter([&](base::Ref<BuildingPlace> b) {
            return base::inexact::cos(b->yaw) > 0.68 && b->width >= 3.1 && b->height >= 2.2 &&
                   !base::Array<std::string>{"planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler"}.includes(
                       base::str(b->kind));
          })
          .sort([&](base::Ref<BuildingPlace> a, base::Ref<BuildingPlace> b) { return base::truthyOr(a->x - b->x, a->y - b->y); });

  double cycleIdx = 0;
  double bladeIdx = 0;
  for (const auto& b : southFacing) {
    base::Null<std::string> signPart = base::none;
    if (!SELF_BRANDED().has(base::str(b->kind)) && base::truthy(laneCycle.length())) {
      if (b->kind == BuildingKind::longwave_arcade)
        signPart = pick({"sign_sirene", "sign_overvolt"});
      else if (b->kind == BuildingKind::bao_arcade || b->kind == BuildingKind::canteen_window)
        signPart = pick({"sign_bao"});
      else
        signPart = laneCycle[base::mod(cycleIdx++, laneCycle.length())];
    }

    if (signPart.has()) {
      const auto [fx, fz] = bayPoint(b, 0, b->depth * 0.50 + 0.08);
      // Skip automatic fascia sign on District bottom-lane mid (handled cleanly by heroNorthSpecs with zero duplication).
      const auto districtBotMid = !isBackstreet && b->y > 110 && b->y < 121 && b->x >= 96 && b->x <= 146;
      if (!districtBotMid) {
        const auto elev =
            ROOF_Y + (isBackstreet ? base::min(1.08, base::max(0.68, b->height * 0.25)) : base::min(1.58, base::max(1.18, b->height * 0.35)));
        const auto scale = base::min(0.86, base::max(0.68, (b->width * 0.52) / 2.5));
        tryAdd(
            place(*signPart, Layer::scenery, fx, fz, b->yaw, base::make<PlaceOpts>({.elev = elev, .sx = scale, .sy = scale, .sz = 1, .solid = true})),
            isBackstreet ? 4.8 : 5.8, 28);
      }
    }

    if (base::truthy(bladeCycle.length()) && b->width >= 3.3 && b->kind != BuildingKind::spotless) {
      const auto districtBotMid = !isBackstreet && b->y > 110 && b->y < 121 && b->x >= 96 && b->x <= 146;
      if (!districtBotMid) {
        const auto bladePart = base::startsWith(base::str(b->kind), "bao") ? (pick({"sign_blade_bao"}).orElse(bladeCycle[0]))
                               : (base::startsWith(base::str(b->kind), "kestrel") || base::startsWith(base::str(b->kind), "longwave") ||
                                  b->kind == BuildingKind::overvolt)
                                   ? (base::mod(bladeIdx, 2) == 0 ? (pick({"sign_blade_sirene"}).orElse(bladeCycle[0]))
                                                                  : (pick({"sign_blade_opaline"}).orElse(bladeCycle[0])))
                                   : bladeCycle[base::mod(bladeIdx, bladeCycle.length())];
        const auto sideX = (base::mod(bladeIdx, 2) == 0 ? 1 : -1) * (b->width * 0.47);
        const auto [bx, bz] = bayPoint(b, sideX, b->depth * 0.50 + 0.16);
        const auto added = tryAdd(place(bladePart, Layer::scenery, bx, bz, b->yaw,
                                        base::make<PlaceOpts>({
                                            .elev = ROOF_Y + (isBackstreet ? 0.22 : 0.44),
                                            .sx = 0.90,
                                            .sy = 0.90,
                                            .sz = 1,
                                            .solid = true,
                                        })),
                                  3.0, 26);
        if (added) bladeIdx++;
      }
    }
  }

  // 5. East/West-facing alley & side-street storefronts (dresses Backstreet's SERVICE 01 alley AND District cross-alleys!).
  const auto sideFacing =
      buildings
          .filter([&](base::Ref<BuildingPlace> b) {
            return base::abs(base::inexact::sin(b->yaw)) > 0.65 && b->width >= 3.2 && b->height >= 2.2 &&
                   !base::Array<std::string>{"planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler", "spotless"}.includes(
                       base::str(b->kind));
          })
          .sort([&](base::Ref<BuildingPlace> a, base::Ref<BuildingPlace> b) { return base::truthyOr(a->y - b->y, a->x - b->x); });

  for (const auto& b : sideFacing) {
    // Projecting vertical blade signs angled cleanly into the alley so the 52° camera reads vivid neon along SERVICE 01!
    if (base::truthy(bladeCycle.length())) {
      const auto bladePart = bladeCycle[base::mod(bladeIdx, bladeCycle.length())];
      const auto [bx, bz] = bayPoint(b, 0, b->depth * 0.50 + 0.16);
      // Slight southward cant (+0.38 toward +Z camera) keeps vertical alley blades clearly legible from the match camera.
      const auto cantYaw = base::inexact::sin(b->yaw) > 0 ? 0.45 : -0.45;
      const auto added = tryAdd(place(bladePart, Layer::scenery, bx, bz, cantYaw,
                                      base::make<PlaceOpts>({
                                          .elev = ROOF_Y + 0.32,
                                          .sx = 0.88,
                                          .sy = 0.88,
                                          .sz = 1,
                                          .solid = true,
                                      })),
                                3.6, 22);
      if (added) bladeIdx++;
    }
    if (!SELF_BRANDED().has(base::str(b->kind)) && base::truthy(laneCycle.length())) {
      const auto signPart = laneCycle[base::mod(cycleIdx++, laneCycle.length())];
      const auto [fx, fz] = bayPoint(b, 0, b->depth * 0.50 + 0.10);
      tryAdd(place(signPart, Layer::scenery, fx, fz, b->yaw,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y + 0.82,
                       .sx = 0.78,
                       .sy = 0.78,
                       .sz = 1,
                       .solid = true,
                   })),
             4.6, 24);
    }
  }

  // 6. In-frame curbside neon streetlamps, illuminated vending machines, sidewalk neon signboards,
  // parked bikes, and varied-colour bollards along EVERY lane on both Backstreet and District!
  const auto findCurb = [&](double x, double startY, double dir, double maxSpan = 10.5) -> base::Null<double> {
    const auto probeDims = base::make<KitDims>({.dims = {0.4, 1.0, 0.4}, .bbox_min = {-0.2, 0, -0.2}, .bbox_max = {0.2, 1.0, 0.2}});
    for (double d = 2.0; d <= maxSpan; d += 0.35) {
      const auto y = startY + dir * d;
      if (y < 2 || y > map->height - 2) return base::none;
      const auto vol =
          kitVolume(place("probe", Layer::scenery, x, y, 0, base::make<PlaceOpts>({.elev = 0, .sx = 1, .sy = 1, .sz = 1, .solid = true})), probeDims);
      if (occupiedCells(grid, base::make<Volume>({.x = vol->x, .y = vol->y, .width = vol->width, .depth = vol->depth, .yaw = vol->yaw}),
                        OccupiedCellsLayer::open)
              .length() == 0)
        return y;
    }
    return base::none;
  };

  if (isBackstreet) {
    // Backstreet north curb (seated cleanly ON the elevated sidewalk at elev=ROOF_Y, y=31.85..32.12, strictly clear of
    // buildings, walls, and lanterns) — continuous in-frame emitters including right at the center hedge gap x=120!
    const auto northSlots = base::Array<double>{
        42, 47, 52, 57, 62, 67, 72, 85, 90, 95, 100, 107.2, 113.5, 120.0, 126.5, 132.8, 140, 145, 150, 155, 168, 173, 178, 183, 188, 193, 198,
    };
    for (double i = 0; i < northSlots.length(); i++) {
      const auto x = northSlots[i];
      // Iconic warm golden center streetlamp standing in the open gap between the two north mid stealth hedges!
      if (x == 120.0 && lampPart.has()) {
        tryAddNudged(*lampPart, x, 31.95, 0, base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 1.04, .sy = 1.00, .sz = 1.04, .solid = true}), 1.4,
                     4.0);
        continue;
      }
      if (lampPart.has() && (base::mod(i, 3) == 0 || x == 113.5 || x == 126.5)) {
        tryAddNudged(*lampPart, x, 32.02, 0, base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 1.0, .sy = 0.96, .sz = 1.0, .solid = true}), 1.5,
                     5.0);
      } else if (vendingPart.has() && base::mod(i, 3) == 1) {
        tryAddNudged(*vendingPart, x, 31.88, 0, base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.90, .sz = 0.94, .solid = true}),
                     1.5, 9.0);
      } else if (signboardPart.has()) {
        tryAddNudged(*signboardPart, x, 32.00, 0, base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.90, .sz = 0.94, .solid = true}),
                     1.5, 8.0);
      }
      if (bollardPart.has() && base::mod(i, 2) == 0) {
        tryAddNudged(*bollardPart, x + 2.5, 32.10, 0,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 1.00, .sy = 0.98, .sz = 1.00, .solid = true}), 1.3, 4.5);
      }
      if (bikePart.has() && base::mod(i, 5) == 2) {
        tryAddNudged(*bikePart, x + 2.2, 31.92, base::inexact::PI * 0.44,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.94, .sz = 0.94, .solid = true}), 1.4, 12.0);
      }
    }

    // Continuous Backstreet southern edge (seated ON the south sidewalk at elev=ROOF_Y, y=52.32..53.9 cleanly behind
    // the south wall y=51.50, collision-checked against benches, planters, booths, and Victorian lanterns).
    for (double x = 44, idx = 0; x <= 196; x += 5.5, idx++) {
      if (lampPart.has() && base::mod(idx, 3) == 0) {
        tryAddNudged(*lampPart, x, 52.36, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.96, .sy = 0.92, .sz = 0.96, .solid = true}), 1.5, 7.0);
      } else if (signboardPart.has() && base::mod(idx, 3) == 1) {
        tryAddNudged(*signboardPart, x, 52.38, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.90, .sy = 0.86, .sz = 0.90, .solid = true}), 1.5, 9.0);
      } else if (bollardPart.has()) {
        tryAddNudged(*bollardPart, x, 52.34, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 1.00, .sy = 0.98, .sz = 1.00, .solid = true}), 1.4, 4.5);
      }
      if (bikePart.has() && base::mod(idx, 4) == 2) {
        tryAddNudged(*bikePart, x + 2.6, 52.62, -base::inexact::PI * 0.46,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.96, .sy = 0.96, .sz = 0.96, .solid = true}), 1.4, 11.0);
      } else if (vendingPart.has() && base::mod(idx, 5) == 1) {
        tryAddNudged(*vendingPart, x + 2.6, 52.95, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.90, .sy = 0.86, .sz = 0.90, .solid = true}), 1.5, 14.0);
      }
      // Sidewalk utility hardware (vents / AC units) tucked cleanly further back behind the south sidewalk (y = 53.85)
      if (roofVentPart.has() && base::mod(idx, 2) == 0) {
        tryAddNudged(*roofVentPart, x + 1.6, 53.85, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.92, .sy = 0.82, .sz = 0.92, .solid = true}), 1.5, 6.0);
      } else if (roofAcPart.has() && base::mod(idx, 4) == 3) {
        tryAddNudged(*roofAcPart, x + 1.6, 53.95, base::inexact::PI,
                     base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.88, .sy = 0.80, .sz = 0.88, .solid = true}), 1.5, 9.0);
      }
    }

    // Glowing curb-top brand signs seated cleanly on Backstreet's north sidewalk (elev=ROOF_Y+0.02, right inside the 52° top band!).
    const auto curbSigns = base::Array<std::tuple<double, std::string>>{
        {50, "sign_overvolt"}, {64, "sign_bao"},       {88, "sign_opaline"},  {98, "sign_kestrel"},  {108, "sign_credence"}, {117, "sign_bao"},
        {123, "sign_sirene"},  {132, "sign_meridian"}, {142, "sign_opaline"}, {152, "sign_kestrel"}, {172, "sign_overvolt"}, {186, "sign_bao"},
    };
    for (const auto& [cx, partName] : curbSigns) {
      if (!has(partName)) continue;
      tryAdd(place(partName, Layer::scenery, cx, 31.96, 0,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y - 0.14,
                       .sx = 0.82,
                       .sy = 0.62,
                       .sz = 1,
                       .solid = true,
                   })),
             3.0, 14, false);
    }

    // SERVICE 01 / 02 alleys: varied bollards, neon signboards, parked bikes, and projecting blades along BOTH rims.
    for (const auto& ax : base::Array<double>{79, 161}) {
      if (bollardPart.has()) {
        for (const auto& ay : base::Array<double>{16.5, 21.5, 26.5, 30.8}) {
          tryAdd(place(*bollardPart, Layer::scenery, ax - 2.95, ay, base::inexact::PI / 2,
                       base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.0, .sy = 1.0, .sz = 1.0, .solid = true})),
                 1.4, 3.8, false);
          tryAdd(place(*bollardPart, Layer::scenery, ax + 2.95, ay, -base::inexact::PI / 2,
                       base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.0, .sy = 1.0, .sz = 1.0, .solid = true})),
                 1.4, 3.8, false);
        }
      }
      if (signboardPart.has()) {
        tryAdd(place(*signboardPart, Layer::scenery, ax - 3.15, 23.6, base::inexact::PI / 2,
                     base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.88, .sy = 0.88, .sz = 0.88, .solid = true})),
               1.4, 8, false);
        tryAdd(place(*signboardPart, Layer::scenery, ax + 3.15, 19.2, -base::inexact::PI / 2,
                     base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.88, .sy = 0.88, .sz = 0.88, .solid = true})),
               1.4, 8, false);
      }
      if (bikePart.has()) {
        tryAdd(place(*bikePart, Layer::scenery, ax - 3.35, 28.4, 0.25,
                     base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.96, .sy = 0.96, .sz = 0.96, .solid = true})),
               1.4, 8, false);
      }
      if (bladeCyan.has()) {
        tryAdd(place(*bladeCyan, Layer::scenery, ax + 3.05, 22.8, -0.42,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y + 0.55,
                         .sx = 0.94,
                         .sy = 0.94,
                         .sz = 1.0,
                         .solid = true,
                     })),
               1.8, 10, false);
      }
      if (bladeViolet.has()) {
        tryAdd(place(*bladeViolet, Layer::scenery, ax - 3.05, 25.4, 0.42,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y + 0.55,
                         .sx = 0.94,
                         .sy = 0.94,
                         .sz = 1.0,
                         .solid = true,
                     })),
               1.8, 10, false);
      }
      if (credenceSign.has()) {
        tryAdd(place(*credenceSign, Layer::scenery, ax + 3.05, 27.6, -0.58,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y + 0.85,
                         .sx = 0.86,
                         .sy = 0.86,
                         .sz = 1.0,
                         .solid = true,
                     })),
               1.8, 10, false);
      }
      const auto roofSign = ax < 120 ? pick({"sign_credence", "sign_meridian"}) : pick({"sign_kestrel", "sign_overvolt"});
      if (roofSign.has()) {
        const auto rx = ax < 120 ? ax + 6.4 : ax - 6.4;
        tryAdd(place(*roofSign, Layer::scenery, rx, 24.4, 0,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y + 3.85,
                         .sx = 1.15,
                         .sy = 1.15,
                         .sz = 1.1,
                         .solid = false,
                     })),
               2.0, 14, false);
      }
      const auto alleySign = ax < 120 ? pick({"sign_sirene", "sign_overvolt"}) : pick({"sign_opaline", "sign_meridian"});
      if (alleySign.has()) {
        tryAdd(place(*alleySign, Layer::scenery, ax, 14.4, 0,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y + 0.55,
                         .sx = 0.92,
                         .sy = 0.92,
                         .sz = 1,
                         .solid = true,
                     })),
               2.5, 18);
      }
    }
  } else {
    // District Top Lane (y ≈ 26.2) & Bottom Lane (y ≈ 125.0): curb-hugging in-frame streetlamps, glowing OVERVOLT
    // vending machines, neon signboards, parked bikes, and varied-colour bollards feeding honest wet-road puddles!
    for (const auto& laneCenterY : base::Array<double>{26.2, 125.0}) {
      for (double x = 58, idx = 0; x <= 182; x += 9, idx++) {
        // Leave District's bottom-lane hero storefront avenue (x=101..139) clean for curated flagship facades below.
        const auto inBottomHero = laneCenterY > 100 && x >= 101 && x <= 139;
        // North curb (facing south +Z into the wet road -> direct planar + baked reflections into mid-lane puddles!)
        const auto ny = inBottomHero ? base::Null<double>{} : findCurb(x, laneCenterY, -1, 9.5);
        if (ny != base::none) {
          if (lampPart.has() && base::mod(idx, 2) == 0) {
            tryAdd(place(*lampPart, Layer::scenery, x, *ny - 0.55, 0,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.98, .sy = 0.95, .sz = 0.98, .solid = true})),
                   1.8, 10.0, false);
          } else if (vendingPart.has() && base::mod(idx, 4) == 1) {
            tryAdd(place(*vendingPart, Layer::scenery, x, *ny - 0.85, 0,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.92, .sz = 0.94, .solid = true})),
                   1.8, 16.0, false);
          } else if (signboardPart.has() && base::mod(idx, 4) == 3) {
            tryAdd(place(*signboardPart, Layer::scenery, x, *ny - 0.65, 0,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.92, .sy = 0.92, .sz = 0.92, .solid = true})),
                   1.8, 14.0, false);
          }
          if (bollardPart.has() && base::mod(idx, 2) == 1) {
            tryAdd(place(*bollardPart, Layer::scenery, x + 4.2, *ny - 0.42, 0,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.0, .sy = 1.0, .sz = 1.0, .solid = true})),
                   1.4, 7.0, false);
          }
          if (bikePart.has() && base::mod(idx, 3) == 2) {
            tryAdd(place(*bikePart, Layer::scenery, x + 3.2, *ny - 0.85, base::inexact::PI * 0.45,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.96, .sy = 0.96, .sz = 0.96, .solid = true})),
                   1.4, 16.0, false);
          }
        }
        // South curb (low bollards, signboards, parked bikes, and lamps facing north into the road's south shoulder)
        // Leave District bottom-lane hero foreground (x=101..139) clean for curated south rail lamps & GLOSS/MERIDIAN framing.
        const auto sy = inBottomHero ? base::Null<double>{} : findCurb(x + 4.5, laneCenterY, 1, 9.5);
        if (sy != base::none) {
          if (bollardPart.has() && base::mod(idx, 2) == 0) {
            tryAdd(place(*bollardPart, Layer::scenery, x + 4.5, *sy + 0.42, base::inexact::PI,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.0, .sy = 1.0, .sz = 1.0, .solid = true})),
                   1.4, 7.0, false);
          } else if (signboardPart.has() && base::mod(idx, 4) == 1) {
            tryAdd(place(*signboardPart, Layer::scenery, x + 4.5, *sy + 0.62, base::inexact::PI,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.86, .sy = 0.84, .sz = 0.86, .solid = true})),
                   1.6, 16.0, false);
          } else if (lampPart.has() && base::mod(idx, 4) == 3) {
            tryAdd(place(*lampPart, Layer::scenery, x + 4.5, *sy + 0.55, base::inexact::PI,
                         base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.88, .sz = 0.94, .solid = true})),
                   1.8, 14.0, false);
          }
        }
      }
    }
    // District Bottom-Lane Transit Avenue hero dressing (05-team-fight, x=100..142, y=108..135):
    // Tall two-storey flagship 3D illuminated storefronts (UNCLE BAO'S Ramen Bar + red-lantern annex, SIRENE Lounge &
    // CREDENCE Gallery, KESTREL holographic corner tower, OVERVOLT alley kiosks), backlit central alley blades,
    // glowing curb props, parked bike, and unobstructed south foreground brand accents.
    const auto heroBaoFront = pick({"hero_bao_front"});
    const auto heroSireneFront = pick({"hero_sirene_front"});
    const auto heroKestrelHolo = pick({"hero_kestrel_holo"});
    const auto heroBaoAnnex = pick({"hero_bao_annex"});
    const auto heroOvervoltKiosk = pick({"hero_overvolt_kiosk"});
    const auto baoSign = pick({"sign_bao"});
    const auto kestrelSign = pick({"sign_kestrel"});
    const auto meridianSign = pick({"sign_meridian"});

    // 1) Primary north-curb TWO-STOREY hero storefronts (seated strictly on solid north-curb blocks x=104..113.5 & 126.5..136;
    //    elev=ROOF_Y-0.16 & sy=0.90/0.85 drops UNCLE BAO'S, SIRENE, and KESTREL cleanly into py=14..132 with ZERO roof visible!).
    if (heroBaoAnnex.has()) {
      tryAdd(place(*heroBaoAnnex, Layer::scenery, 104.95, 116.86, 0,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y - 0.16,
                       .sx = 0.90,
                       .sy = 0.89,
                       .sz = 0.96,
                       .solid = false,
                   })),
             0.5, 0.5, false, false);
    }
    if (heroBaoFront.has()) {
      tryAdd(place(*heroBaoFront, Layer::scenery, 109.25, 117.00, 0,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y - 0.16,
                       .sx = 0.88,
                       .sy = 0.90,
                       .sz = 1.0,
                       .solid = false,
                   })),
             0.5, 0.5, false, false);
    }
    if (heroSireneFront.has()) {
      tryAdd(place(*heroSireneFront, Layer::scenery, 129.05, 117.04, 0,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y - 0.16,
                       .sx = 1.0,
                       .sy = 0.90,
                       .sz = 1.0,
                       .solid = false,
                   })),
             0.5, 0.5, false, false);
    }
    if (heroKestrelHolo.has()) {
      tryAdd(place(*heroKestrelHolo, Layer::scenery, 133.48, 116.86, 0,
                   base::make<PlaceOpts>({
                       .elev = ROOF_Y - 0.18,
                       .sx = 0.96,
                       .sy = 0.84,
                       .sz = 0.96,
                       .solid = false,
                   })),
             0.5, 0.5, false, false);
    }
    if (heroOvervoltKiosk.has()) {
      // Electric-cyan OVERVOLT kiosks angled cleanly along the inner central-alley shoulders
      for (const auto& [kx, ky, yaw, sx, sy] : base::Array<std::tuple<double, double, double, double, double>>{
               {111.9, 113.8, 0.72, 0.98, 1.04},
               {127.8, 113.8, -0.72, 0.98, 1.04},
           }) {
        tryAdd(place(*heroOvervoltKiosk, Layer::scenery, kx, ky, yaw,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y - 0.04,
                         .sx = sx,
                         .sy = sy,
                         .sz = 0.98,
                         .solid = false,
                     })),
               0.5, 0.5, false, false);
      }
    }

    // 2) Illuminated alley blades, prominent OVERVOLT alley-shoulder marquee, and deep central-alley wall beacons
    //    (all anchored strictly on solid alley walls so vibrant warm-amber & cyan reflections flow down center road!).
    const auto heroNorthSpecs = base::Array<std::tuple<base::Null<std::string>, double, double, double, double, double, double>>{
        {overvoltSign, 112.10, 113.20, 0.35, ROOF_Y + 1.55, 1.18, 1.04},
        // Far-left electric-cyan corner blade framing the left edge & casting a crisp sapphire-cyan reflection column on far-left road!
        {bladeCyan, 104.85, 117.75, 0.16, ROOF_Y + 0.40, 0.96, 1.12},
        // Vertical alley corner blades framing the central cross-alley mouth (cast crisp warm amber & cyan into mid-road!)
        {bladeBao, 113.45, 117.65, 0.22, ROOF_Y + 0.10, 0.96, 1.04},
        {bladeCyan, 126.55, 117.65, -0.22, ROOF_Y + 0.10, 0.96, 1.04},
        // Deep central-alley warm golden & cyan beacons mounted squarely on solid alley walls (x=112.5..113.1 & x=126.7..127.3)
        {baoSign, 112.9, 116.0, 0.56, ROOF_Y + 0.62, 1.08, 1.02},
        {credenceSign, 126.8, 116.0, -0.56, ROOF_Y + 0.62, 1.08, 1.02},
        {baoSign, 112.6, 113.6, 0.48, ROOF_Y + 1.45, 1.14, 1.04},
        {sireneSign, 127.1, 113.6, -0.48, ROOF_Y + 1.45, 1.14, 1.04},
        {bladeBao, 112.6, 111.8, 0.52, ROOF_Y + 0.28, 1.10, 1.14},
        {bladeCyan, 127.1, 111.8, -0.52, ROOF_Y + 0.28, 1.10, 1.14},
        {overvoltSign, 112.4, 109.6, 0.68, ROOF_Y + 0.72, 1.08, 0.96},
        {kestrelSign, 127.2, 109.6, -0.68, ROOF_Y + 0.72, 1.08, 0.96},
        // Upper-storey alley corner signs (above viewport top -> reflect honestly straight down the center lane in mirrorMap!)
        {baoSign, 113.0, 115.2, 0.32, ROOF_Y + 3.15, 1.24, 1.10},
        {credenceSign, 126.8, 115.2, -0.32, ROOF_Y + 3.15, 1.24, 1.10},
        {baoSign, 111.8, 95.5, 0.15, ROOF_Y + 2.40, 1.45, 1.25},
        {overvoltSign, 128.0, 95.5, -0.15, ROOF_Y + 2.40, 1.45, 1.25},
        // Far outer avenue accents framing far-left & far-right edge reflections
        {overvoltSign, 97.6, 116.8, 0.18, ROOF_Y + 0.62, 0.96, 0.86},
        {credenceSign, 142.4, 116.8, -0.18, ROOF_Y + 0.62, 0.96, 0.86},
    };
    for (const auto& [part, x, y, yaw, elev, sx, sy] : heroNorthSpecs) {
      if (!part.has()) continue;
      tryAdd(place(*part, Layer::scenery, x, y, yaw, base::make<PlaceOpts>({.elev = elev, .sx = sx, .sy = sy, .sz = 1, .solid = false})), 1.0, 1.0,
             false, false);
    }
    // Curated streetlamps strictly at alley corners & outer flanks (NEVER standing in front of UNCLE BAO'S or SIRENE glass!)
    // + evenly spaced warm golden pillar lanterns across the visible south foreground guardrail (x=110.2..129.3).
    if (lampPart.has()) {
      for (const auto& [lx, ly, yaw] : base::Array<std::tuple<double, double, double>>{
               {104.0, 117.75, 0},
               {135.7, 117.75, 0},
               {112.6, 112.4, 0.85},
               {127.0, 112.4, -0.85},
           }) {
        tryAddNudged(*lampPart, lx, ly, yaw, base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 0.96, .sy = 0.94, .sz = 0.96, .solid = true}), 1.2,
                     4.2);
      }
    }
    // Low lanterns before the two flagship fronts, as the key image has them. The fronts stand at the very edge of the
    // deck: the lanterns sit on the head of the curb wall, the only ground between the glass and the road.
    if (bollardPart.has()) {
      for (const auto& lx : base::Array<double>{105.4, 107.6, 109.8, 111.6, 128.4, 130.6, 132.8, 135.0}) {
        tryAdd(place(*bollardPart, Layer::scenery, lx, 118.22, base::inexact::PI,
                     base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.9, .sy = 0.8, .sz = 0.9, .solid = true})),
               0.9, 2.2, false, false);
      }
    }
    if (overvoltSign.has()) {
      tryAdd(place(*overvoltSign, Layer::scenery, 104.35, 117.45, 0.14,
                   base::make<PlaceOpts>({.elev = ROOF_Y + 0.88, .sx = 0.72, .sy = 0.68, .sz = 1, .solid = false})),
             1.2, 4.0, false, false);
    }

    // The lower promenade under the bottom lane's south balustrade (overlook.ts): lit two-storey fronts stand with
    // their backs to the wall under the lane, their signs just below the rail; between them brand signs hang on the
    // wall itself. The key image shows MERIDIAN below the balustrade on the left and GLOSS on the right.
    if (overlook) {
      const auto lean = base::inexact::atan(overlook->slope);
      // The fronts are flattened against the wall: seen from the lane's steep camera a deep roof would hide the facade.
      const auto SLAB = 0.1;
      const auto front = [&](base::Null<std::string> part, double x, double sx) {
        const auto dims = part.has() ? kit.get(*part) : base::Opt<base::Ref<KitDims>>{};
        if (!part.has() || !dims) return;
        const auto yaw = x < overlook->apexX ? -lean : lean;
        const auto y = overlookNorth(*overlook, x) + dims->bbox_max[2] * SLAB + 0.05;
        // Tall enough that the sign stands just under the rail.
        const auto sy = (ROOF_Y - 0.25 - overlook->floor) / dims->bbox_max[1];
        tryAdd(
            place(*part, Layer::scenery, x, y, yaw, base::make<PlaceOpts>({.elev = overlook->floor, .sx = sx, .sy = sy, .sz = SLAB, .solid = false})),
            0.5, 0.5, false, false);
      };
      const auto row = base::Array<std::tuple<std::string, double, double>>{
          {"hero_sirene_front", 96.2, 0.92},   {"hero_everrest_front", 102.4, 0.92}, {"hero_kestrel_holo", 107.3, 0.92},
          {"hero_opaline_front", 116.6, 0.92}, {"hero_longwave_front", 122.8, 0.92}, {"hero_gloss_front", 128.9, 0.96},
          {"hero_bao_annex", 133.7, 0.92},     {"hero_everrest_front", 138.5, 0.92}, {"hero_opaline_front", 144.6, 0.92},
      };
      for (const auto& [part, x, sx] : row) front(pick({part}), x, sx);
      // On the bare stretch of wall between KESTREL and OPALINE.
      if (meridianSign.has()) {
        const auto x = 111.6;
        tryAdd(place(*meridianSign, Layer::scenery, x, overlookNorth(*overlook, x) + 0.22, -lean,
                     base::make<PlaceOpts>({
                         .elev = ROOF_Y - 1.75,
                         .sx = 1.25,
                         .sy = 1.25,
                         .sz = 1,
                         .solid = false,
                     })),
               0.5, 0.5, false, false);
      }
    }

    // Lanterns along the whole bottom lane, gate to gate: low pillar lanterns on the north curb between the lit
    // fronts, and a few tall lamps on the south side, widely spaced (the key image's balustrade carries four in the
    // frame). They follow the lane's centre line (the loop above probes from one fixed y and so never reaches the
    // curbs where the lane bends north).
    const auto lane = map->lanes.find([&](base::Ref<sim::MapLane> l) { return l->id == "bottom"; });
    const auto bottom = lane ? lane->waypoints : base::Array<base::Ref<sim::Point>>{};
    if (bollardPart.has() && bottom.length() > 1) {
      const auto centreY = [&](double x) {
        for (double i = 1; i < bottom.length(); i++) {
          const auto a = bottom[i - 1], b = bottom[i];
          if (x >= a->x && x <= b->x && b->x > a->x) return a->y + ((b->y - a->y) * (x - a->x)) / (b->x - a->x);
        }
        return bottom[bottom.length() - 1]->y;
      };
      for (double x = 50; x <= 190; x += 6.6) {
        const auto curb = findCurb(x, centreY(x), -1, 9.5);
        if (curb != base::none)
          tryAddNudged(*bollardPart, x, *curb - 0.42, 0,
                       base::make<TryAddNudgedOpts>({.elev = ROOF_Y, .sx = 1.1, .sy = 1.12, .sz = 1.1, .solid = true}), 0.9, 2.6);
      }
      // Unevenly spaced, as lamps along a real quay are: between 5 and 8.5 metres apart.
      for (double x = 53; x <= 190; x += 5 + 3.5 * base::mod(base::abs(base::inexact::sin(x * 12.9898) * 43758.5453), 1)) {
        const auto curb = findCurb(x, centreY(x), 1, 9.5);
        // On the balustrade itself: behind it the deck is open over the lower promenade.
        if (curb == base::none) continue;
        const auto y = overlook && x > overlook->west && x < overlook->east ? overlookNorth(*overlook, x) - 0.12 : *curb + 0.52;
        tryAdd(place(*bollardPart, Layer::scenery, x, y, base::inexact::PI,
                     base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.1, .sy = 1.3, .sz = 1.1, .solid = true})),
               1.2, 4.2, false, false);
      }
    }

    // What stands on the south balustrade of the middle block besides its lanterns, as the key image has it: a HOLDFAST
    // service booth at the west corner. It breaks the rail's straight line and gives the near curb height.
    if (overlook) {
      const auto onRail = [&](base::Null<std::string> part, double x, double elev, double size, double sz) {
        if (part.has())
          tryAdd(place(*part, Layer::scenery, x, overlookNorth(*overlook, x) - 0.1, 0,
                       base::make<PlaceOpts>({.elev = elev, .sx = size, .sy = size, .sz = sz, .solid = true})),
                 0.5, 0.5, false, false);
      };
      // The booth stands in the line of the balustrade from the road up, tall enough that its sign clears the
      // interface's corner panel.
      onRail(pick({"street_holdfast_booth"}), 110.75, 0, 1.3, 0.62);
    }

    // Lit two-storey fronts on the north curb of the rest of the lane, one brand each, turned to the lane where it
    // bends (the lane's direction there, in radians) and set behind its edge like the fronts of the middle block.
    for (const auto& [part, x, bend] : base::Array<std::tuple<std::string, double, double>>{
             {"hero_bao_annex", 57.2, -0.16},
             {"hero_gloss_front", 63.6, -0.16},
             {"hero_everrest_front", 70.5, -0.16},
             {"hero_longwave_front", 76.6, -0.16},
             // The sponsor's shop, whole and at its own depth, where the lane straightens before the fight (OPALINE stood here
             // a second time).
             {"hero_higgsfield_front", 94.5, -0.04},
             {"hero_gloss_front", 145.5, 0.04},
             {"hero_kestrel_holo", 163.4, 0.16},
             {"hero_bao_annex", 169.5, 0.16},
             {"hero_opaline_front", 176.4, 0.16},
             {"hero_longwave_front", 182.8, 0.16},
         }) {
      const auto front = pick({part});
      if (!front.has() || bottom.length() < 2) continue;
      const auto a = bottom.slice().reverse().find([&](base::Ref<sim::Point> w) { return w->x <= x; }).orElse(bottom[0]);
      const auto b = bottom.find([&](base::Ref<sim::Point> w) { return w->x > x; }).orElse(bottom[bottom.length() - 1]);
      const auto laneY = a->y + ((b->y - a->y) * (x - a->x)) / base::max(1e-6, b->x - a->x);
      // Where the lane bends, a front turned to it needs more room behind the curb: step back until it stands clear.
      // A front deeper than the flat ones (2.2 m) keeps its face on their line and takes its depth behind it.
      const auto deeper = base::max(0, ((kit.has(*front) ? kit[*front]->dims.get(2).orElse(2.2) : 2.2) - 2.2) / 2);
      for (double back = 7.57 + deeper; back <= 10.6 + deeper; back += 0.5) {
        const auto placed = tryAdd(place(*front, Layer::scenery, x - base::inexact::sin(bend) * back, laneY - base::inexact::cos(bend) * back, bend,
                                         base::make<PlaceOpts>({
                                             .elev = ROOF_Y - 0.16,
                                             .sx = 0.9,
                                             .sy = 0.9,
                                             .sz = 1.0,
                                             .solid = false,
                                         })),
                                   0.5, 0.5, false, false);
        if (placed) break;
      }
    }

    // The central alley gets its own lanterns, on the corners and along the edges of the two blocks that flank it
    // (nothing may stand on walkable ground): its wet floor returns what really stands there, into the depth.
    if (bollardPart.has()) {
      // They stand among the planting at the blocks' corners, which the furniture check would refuse.
      for (const auto& [bx, by] : base::Array<std::tuple<double, double>>{
               {113.6, 117.2},
               {126.9, 117.2},
               {113.6, 113.8},
               {126.9, 113.8},
               {111.8, 110.6},
               {128.7, 110.6},
               {110.7, 108.9},
               {129.8, 108.9},
           }) {
        tryAdd(
            place(*bollardPart, Layer::scenery, bx, by, 0, base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 1.1, .sy = 1.12, .sz = 1.1, .solid = true})),
            0.9, 2.2, false, false);
      }
    }

    // Camp apron edge lanterns & bikes (strictly clear of the 01/SPOTLESS southern pit rim!)
    for (const auto& camp : map->camps) {
      if (camp->type == "discs") {
        const double outDir = camp->side == sim::TeamName::A ? -1 : 1;
        if (lampPart.has()) {
          tryAdd(place(*lampPart, Layer::scenery, camp->x + outDir * 6.8, camp->y - 3.6, 0,
                       base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.92, .sy = 0.90, .sz = 0.92, .solid = true})),
                 1.5, 6.0, false);
        }
        if (signboardPart.has()) {
          tryAdd(place(*signboardPart, Layer::scenery, camp->x - outDir * 6.4, camp->y - 3.8, 0,
                       base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.88, .sy = 0.86, .sz = 0.88, .solid = true})),
                 1.5, 8.0, false);
        }
        if (bikePart.has()) {
          tryAdd(place(*bikePart, Layer::scenery, camp->x + outDir * 6.9, camp->y - 0.8, outDir * -0.4,
                       base::make<PlaceOpts>({.elev = ROOF_Y, .sx = 0.94, .sy = 0.94, .sz = 0.94, .solid = true})),
                 1.4, 8.0, false);
        }
      }
    }
  }

  const auto mayStand = [&](base::Ref<WorldPlacement> p, bool moved) {
    const auto vol = kitVolume(p, kit[p->part]);
    // A piece that moves keeps a hand's width from the walkable ground.
    const auto kept = moved ? base::make<StreetVolume>(*vol) : vol;
    if (moved) {
      kept->width = vol->width + 0.5;
      kept->depth = vol->depth + 0.5;
    }
    return occupiedCells(grid, base::make<Volume>({.x = kept->x, .y = kept->y, .width = kept->width, .depth = kept->depth, .yaw = kept->yaw}),
                         OccupiedCellsLayer::open)
                   .length() == 0 &&
           !inOverlook(overlook, p->x, p->y) && !overDrop(open, vol);
  };
  // A street lamp stands over the figures it lights (1.7 to 2.3 m tall): in its old envelope it was 2.0 to 2.2 m,
  // barely a head above them. Where the larger lamp would reach onto walkable ground it grows in height alone.
  const auto sized = out.map([&](base::Ref<WorldPlacement> p) {
    if (p->part != lampPart) return p;
    const auto whole = base::make<WorldPlacement>(*p);
    whole->sx = p->sx * LAMP_HEIGHT;
    whole->sy = p->sy * LAMP_HEIGHT;
    whole->sz = p->sz * LAMP_HEIGHT;
    if (mayStand(whole, false)) return whole;
    const auto copy = base::make<WorldPlacement>(*p);
    copy->sy = p->sy * LAMP_HEIGHT;
    return copy;
  });
  // Free-standing pieces step out of house fronts, towers, lanterns, benches and each other, or are left out. The
  // base's and the camps' own machines (terminal, cradle, crate) and the plan's roof boxes are bodies as well.
  const auto machines = walls.flatMap([&](base::Ref<WorldPlacement> w) {
    return (w->layer == Layer::base_ || w->layer == Layer::camp || w->layer == Layer::scenery) && w->solid && kit.has(w->part)
               ? base::Array<base::Ref<StreetVolume>>{kitVolume(w, kit[w->part])}
               : base::Array<base::Ref<StreetVolume>>{};
  });
  return clearStreetPieces(sized, kit,
                           buildings.filter([&](base::Ref<BuildingPlace> b) { return b->bottom >= 0; })
                               .map([&](base::Ref<BuildingPlace> b) {
                                 return base::make<Footprint>({.x = b->x, .y = b->y, .width = b->width, .depth = b->depth, .yaw = b->yaw});
                               })
                               .concat(lanterns.map([&](base::Ref<LampSite> l) {
                                 return base::make<Footprint>({.x = l->x, .y = l->y, .width = l->width, .depth = l->depth, .yaw = l->yaw});
                               }))
                               .concat(machines.map([&](base::Ref<StreetVolume> v) {
                                 return base::make<Footprint>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw});
                               })),
                           mayStand);
}

}  // namespace cl::client
