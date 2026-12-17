#include "client/world/placements.h"

#include "base/inexact.h"
#include "client/world/drawnGround.h"
#include "client/world/random.h"

namespace cl::client {

static std::tuple<double, double> toMap(base::Ref<WorldPlacement> p, double lx, double lz);
static base::Array<std::tuple<double, double>> footprintSamples(base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double margin = 0, double n = 4);
static bool clearOfWalkable(base::Ref<Field> walk, base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double hideNorth, double margin = 0.15);

// The native workstations already contain the wash rack, vending cabinet and battery cages.
// The salvage cage stands separately so the hoist retains its working clearance.
base::Record<std::string> CAMP_TELL() {
  static thread_local const base::Record<std::string> value = {{"hounds", "camp_scrap_heap"}};
  return value;
}

base::Ref<WorldPlacement> place(std::string part, Layer layer, double x, double y, double yaw, base::Ref<PlaceOpts> opts) {
  return base::make<WorldPlacement>({.part = opts->part.orElse(part),
                                     .layer = opts->layer.orElse(layer),
                                     .x = opts->x.orElse(x),
                                     .y = opts->y.orElse(y),
                                     .elev = opts->elev.orElse(0),
                                     .yaw = opts->yaw.orElse(yaw),
                                     .sx = opts->sx.orElse(1),
                                     .sy = opts->sy.orElse(1),
                                     .sz = opts->sz.orElse(1),
                                     .floor = opts->floor,
                                     .solid = opts->solid.orElse(false),
                                     .within = opts->within});
}

/** Yaw (three.js, about +Y) that turns a part's +Z towards map direction (nx, ny). */
double yawTowards(double nx, double ny) {
  return base::inexact::atan2(nx, ny);
}

/** Map point of a part's local (x, z), scaled, turned (three.js Ry: local x -> (cos, -sin), z -> (sin, cos)), moved. */
static std::tuple<double, double> toMap(base::Ref<WorldPlacement> p, double lx, double lz) {
  const auto c = base::inexact::cos(p->yaw);
  const auto s = base::inexact::sin(p->yaw);
  const auto x = lx * p->sx;
  const auto z = lz * p->sz;
  return {p->x + x * c + z * s, p->y - x * s + z * c};
}

/** Corners of a part's footprint on the map (its bounding box in local x, z, grown by `margin`). */
base::Array<std::tuple<double, double>> footprint(base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double margin) {
  const auto x0 = k->bbox_min[0] - margin / p->sx;
  const auto x1 = k->bbox_max[0] + margin / p->sx;
  const auto z0 = k->bbox_min[2] - margin / p->sz;
  const auto z1 = k->bbox_max[2] + margin / p->sz;
  return {toMap(p, x0, z0), toMap(p, x1, z0), toMap(p, x1, z1), toMap(p, x0, z1)};
}

/** Sample points inside a footprint (a 5 x 5 lattice over the box). */
static base::Array<std::tuple<double, double>> footprintSamples(base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double margin, double n) {
  const auto x0 = k->bbox_min[0] - margin / p->sx;
  const auto x1 = k->bbox_max[0] + margin / p->sx;
  const auto z0 = k->bbox_min[2] - margin / p->sz;
  const auto z1 = k->bbox_max[2] + margin / p->sz;
  const base::Array<std::tuple<double, double>> out{};
  for (double a = 0; a <= n; a++)
    for (double b = 0; b <= n; b++) out.push(toMap(p, x0 + ((x1 - x0) * a) / n, z0 + ((z1 - z0) * b) / n));
  return out;
}

/** Is every point of a part's footprint (and the floor its height hides to the north) on blocked ground? */
static bool clearOfWalkable(base::Ref<Field> walk, base::Ref<WorldPlacement> p, base::Ref<KitDims> k, double hideNorth, double margin) {
  for (const auto& [x, y] : footprintSamples(p, k, margin)) {
    if (sampleField(walk, x, y) < margin) return false;
    for (double k = 1; k <= 3 && hideNorth > 0; k++)
      if (sampleField(walk, x, y - (hideNorth * k) / 3) < margin) return false;
  }
  return true;
}

/** Height a part hides behind it at the game camera (52 degrees since the look pass, camera.ts): 0.78 of its top above the ground. */
double hidesNorth(double elev, base::Ref<KitDims> k, double sy) {
  return (elev + k->bbox_max[1] * sy) / base::inexact::tan((52 * base::inexact::PI) / 180);
}

/**
 * A part on the block just behind the walkable rim, seen from (cx, cy) along one of `angles`: its front faces back
 * towards (cx, cy), it stands on the roof (`elev`), its footprint and the floor its height hides lie on blocked
 * ground. The first angle that fits wins; null if none does.
 */
base::Null<base::Ref<WorldPlacement>> onBlockBehindRim(base::Ref<Field> walk, double cx, double cy, std::string part, base::Ref<KitDims> k,
                                                       double elev, base::Array<double> angles) {
  const auto depth = k->bbox_max[2] - k->bbox_min[2];
  for (const auto& ang : angles) {
    const auto dx = base::inexact::cos(ang);
    const auto dy = base::inexact::sin(ang);
    // Walk out to the rim.
    double r = 0;
    while (r < 40 && sampleField(walk, cx + dx * r, cy + dy * r) < 0) r += 0.1;
    if (r >= 40) continue;
    for (double extra = WALL_DEPTH * 0.6; extra < 3; extra += 0.15) {
      const auto d = r + extra + depth / 2;
      const auto p = place(part, Layer::camp, cx + dx * d, cy + dy * d, yawTowards(-dx, -dy), base::make<PlaceOpts>({.elev = elev, .solid = true}));
      if (!clearOfWalkable(walk, p, k, 0)) continue;
      // What its height hides to the north must be block as well.
      if (clearOfWalkable(walk, p, k, hidesNorth(elev, k), 0.1)) return p;
      break;
    }
  }
  return base::none;
}

void scenery(base::Ref<sim::MapData> map, base::Ref<Field> walk, base::Record<base::Ref<KitDims>> kit, base::Array<base::Ref<WorldPlacement>> out) {
  const auto rand = seededRandom(map->width * 1000 + map->height * 7 + map->walkable.length());
  const auto open = openDrop(map);
  // Roof clutter and signs on deep block, where nothing walkable is near and nothing walkable lies behind.
  const auto props = base::Array<std::string>{"roof_ac", "roof_tank", "roof_vent"}.filter([&](std::string p) { return kit.has(p); });
  const auto signs = base::Array<std::string>{"sign_bao", "sign_everrest", "sign_meridian", "sign_gloss", "sign_sirene", "sign_opaline"}.filter(
      [&](std::string p) { return kit.has(p); });
  const base::Array<std::tuple<double, double>> taken{};
  const auto free = [&](double x, double y, double r) {
    return taken.every([&](std::tuple<double, double> point) {
      const auto [a, b] = point;
      return base::inexact::hypot(a - x, b - y) > r;
    });
  };
  const auto tries = base::round((map->width * map->height) / 45);
  double signCount = 0;
  for (double k = 0; k < tries; k++) {
    const auto x = rand() * map->width;
    const auto y = rand() * map->height;
    if (sampleField(walk, x, y) < 2.2) continue;
    const auto sign = signs.length() > 0 && signCount < 8 && rand() < 0.16;
    const auto part = sign ? signs.get(base::mod(signCount, signs.length())) : props.get(base::floor(rand() * props.length()));
    if (!part.has() || (*part).empty()) continue;
    if (!free(x, y, sign ? 14 : 5)) continue;
    const auto yaw = sign ? 0 : base::floor(rand() * 4) * (base::inexact::PI / 2);
    const auto p = place(*part, Layer::scenery, x, y, yaw, base::make<PlaceOpts>({.elev = ROOF_Y, .solid = true}));
    // Signs need 2 m of roof behind them; everything keeps 1 m from a block edge and hides nothing walkable.
    if (!clearOfWalkable(walk, p, kit[*part], hidesNorth(ROOF_Y, kit[*part]) + (sign ? 2 : 0), 1.0)) continue;
    taken.push({x, y});
    if (sign) signCount++;
    // The opening over the lower promenade, the drops beside the bases and the quay's edge stay empty; the piece still
    // counts, so the rest of the map keeps its clutter.
    const auto offDeck = [&](std::tuple<double, double> point) {
      const auto [a, b] = point;
      return a < 0 || b < 0 || a > map->width || b > map->height || open(a, b);
    };
    if (!footprint(p, kit[*part]).concat(base::Array<std::tuple<double, double>>{{x, y}}).some(offDeck)) out.push(p);
  }
}

}  // namespace cl::client
