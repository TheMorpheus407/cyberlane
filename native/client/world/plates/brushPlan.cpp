#include "client/world/plates/brushPlan.h"

#include "base/inexact.h"
#include "client/world/random.h"

namespace cl::client {

static double plantingClearance(base::Ref<BrushGrid> grid, double id, double x, double z, double radius);

static base::Record<base::Array<std::string>, Plant> individuals() {
  static thread_local const base::Record<base::Array<std::string>, Plant> value = {
      {Plant::fern, {"fern-spread", "fern-upright"}},
      {Plant::iris, {"iris-fan", "iris-arch"}},
      {Plant::rush, {"rush-fan", "rush-tuft"}},
  };
  return value;
}

std::string specimen(base::Ref<Crown> crown) {
  return individuals()[crown->species][base::mod(crown->seed, 2)];
}

double brushCell(base::Ref<BrushGrid> grid, double x, double z) {
  const double col = base::floor(x / grid->cell), row = base::floor(z / grid->cell);
  return col >= 0 && col < grid->cols && row >= 0 && row < grid->rows ? grid->cover[row * grid->cols + col] : -1;
}

/** Bit 0 is the exact cover mask. The other bits mark soil edges facing bare paving. */
base::Uint8Array soilEdges(base::Ref<BrushGrid> grid) {
  return base::Uint8Array::from(base::Array<double>::from(grid->cover).map([&](double id, double i) -> double {
    if (id < 0) return 0;
    const double column = base::mod(i, grid->cols), row = base::floor(i / grid->cols);
    return base::bitOr(base::bitOr(base::bitOr(base::bitOr(1, column == 0 || grid->cover[i - 1] < 0 ? 2 : 0),
                                               column + 1 == grid->cols || grid->cover[i + 1] < 0 ? 4 : 0),
                                   row == 0 || grid->cover[i - grid->cols] < 0 ? 8 : 0),
                       row + 1 == grid->rows || grid->cover[i + grid->cols] < 0 ? 16 : 0);
  }));
}

static double plantingClearance(base::Ref<BrushGrid> grid, double id, double x, double z, double radius) {
  const double cell = grid->cell;
  double distance = radius;
  for (double row = base::floor((z - radius) / cell); row <= base::floor((z + radius) / cell); row++) {
    for (double col = base::floor((x - radius) / cell); col <= base::floor((x + radius) / cell); col++) {
      if (brushCell(grid, (col + .5) * cell, (row + .5) * cell) == id) continue;
      const double dx = base::max(col * cell - x, 0, x - (col + 1) * cell);
      const double dz = base::max(row * cell - z, 0, z - (row + 1) * cell);
      distance = base::min(distance, base::inexact::hypot(dx, dz));
    }
  }
  return distance;
}

namespace {
struct BrushBedsIsland {
  double x;
  double z;
  Plant kind;
};
CL_FIELDS(BrushBedsIsland, x, z, kind);
}  // namespace

/** A colony follows its neighbours, giving the reed line and sprawling ferns different silhouettes within one bed. */
base::Array<base::Ref<BrushPlanBed>> brushBeds(base::Ref<sim::MapData> map, base::Ref<BrushBedsGrid> grid, WorldQuality quality) {
  const base::Array<base::Ref<BrushPlanBed>> beds;
  for (const auto& rect : map->cover) {
    const auto random = seededRandom((rect->id + 73) * 49781 + map->width * 337);
    const double left = base::floor((rect->x - rect->w / 2) / grid->cell) * grid->cell;
    const double right = base::ceil((rect->x + rect->w / 2) / grid->cell) * grid->cell;
    const double top = base::floor((rect->y - rect->h / 2) / grid->cell) * grid->cell;
    const double bottom = base::ceil((rect->y + rect->h / 2) / grid->cell) * grid->cell;
    const double counts = quality == WorldQuality::low ? 1.3 : quality == WorldQuality::medium ? 1.85 : 2.6;
    const double count = base::round(rect->w * rect->h * counts);
    const base::Array<base::Ref<Crown>> crowns;
    const auto islands = base::Array<double>::filled(5, 0).map([&](double, double i) {
      return base::make<BrushBedsIsland>({
          .x = left + random() * (right - left),
          .z = top + random() * (bottom - top),
          .kind = base::Array<Plant>{Plant::iris, Plant::rush, Plant::fern}[base::mod(rect->id + i, 3)],
      });
    });
    for (double attempt = 0; attempt < count * 5 && crowns.length() < count; attempt++) {
      const double x = left + random() * (right - left), z = top + random() * (bottom - top);
      if (brushCell(grid, x, z) != rect->id) continue;
      const double room = quality == WorldQuality::high ? .32 : .42;
      if (crowns.some([&](base::Ref<Crown> c) { return base::inexact::pow(c->x - x, 2) + base::inexact::pow(c->z - z, 2) < room * room; })) continue;
      const auto near = islands.slice(1).reduce(
          [&](base::Ref<BrushBedsIsland> best, base::Ref<BrushBedsIsland> p) {
            return base::inexact::pow(p->x - x, 2) + base::inexact::pow(p->z - z, 2) <
                           base::inexact::pow(best->x - x, 2) + base::inexact::pow(best->z - z, 2)
                       ? p
                       : best;
          },
          islands[0]);
      const Plant species = random() < .82 ? near->kind : islands[base::floor(random() * islands.length())]->kind;
      // Smaller crowns at the soil lip let the perimeter read between the overhanging leaves.
      const bool edging = base::min(x - left, right - x, z - top, bottom - z) < .42;
      const double size = (.75 + .48 * random()) * (edging ? .71 : 1);
      const double desired = size * (species == Plant::fern ? .57 : species == Plant::iris ? .40 : .27);
      const double radius = plantingClearance(grid, rect->id, x, z, desired + .03) - .03;
      if (radius < desired * .72) continue;
      crowns.push(base::make<Crown>({.x = x,
                                     .z = z,
                                     .species = species,
                                     .radius = radius,
                                     .height = size * (species == Plant::fern   ? .51
                                                       : species == Plant::iris ? .64
                                                                                : .86),
                                     .heading = random() * 2 * base::inexact::PI,
                                     .seed = base::floor(random() * 0xffffffff)}));
    }
    // A cover rectangle can meet a curved wall in just one open cell. Keep a small transplant
    // and the continuous soil receiver even when none of the full-size crowns fit that sliver.
    if (!base::truthy(crowns.length())) {
      for (double z = top + grid->cell / 2; z < bottom; z += grid->cell) {
        for (double x = left + grid->cell / 2; x < right; x += grid->cell) {
          if (brushCell(grid, x, z) != rect->id) continue;
          crowns.push(base::make<Crown>({.x = x,
                                         .z = z,
                                         .species = random() < .45 ? Plant::rush : Plant::iris,
                                         .radius = base::min(grid->cell * .42, .26),
                                         .height = .38,
                                         .heading = random() * 2 * base::inexact::PI,
                                         .seed = base::floor(random() * 0xffffffff)}));
        }
      }
    }
    // Slender beds can reject all the spreading ferns. A cluster of narrow sedges still fits their footprints.
    if (crowns.length() > 12 && crowns.every([&](base::Ref<Crown> c) { return c->species == crowns[0]->species; })) {
      const Plant meadow = crowns[0]->species == Plant::rush ? Plant::iris : Plant::rush;
      const auto nearest = crowns.slice().sort([&](base::Ref<Crown> a, base::Ref<Crown> b) {
        return base::inexact::hypot(a->x - left, a->z - top) - base::inexact::hypot(b->x - left, b->z - top);
      });
      for (const auto& crown : nearest.slice(0, base::ceil(crowns.length() * .2))) crown->species = meadow;
    }
    // The core includes a strip of open cover inside its movement clearance along walls.
    // A low transplant clears the coping there without changing the footprint of the soil.
    for (const auto& crown : crowns) {
      const double cell = base::floor(crown->z / grid->cell) * grid->cols + base::floor(crown->x / grid->cell);
      if (base::truthy(grid->nav[cell])) continue;
      crown->height = base::min(crown->height, .12);
      crown->radius = base::min(crown->radius, .19);
    }
    if (base::truthy(crowns.length()))
      beds.push(base::make<BrushPlanBed>({.id = rect->id, .left = left, .right = right, .top = top, .bottom = bottom, .crowns = crowns}));
  }
  return beds;
}

}  // namespace cl::client
