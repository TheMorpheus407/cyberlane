#include "client/world/cityPlan.h"

#include "client/world/fields.h"
#include "client/world/random.h"

namespace cl::client {

static bool clearSight(base::Ref<Field> walk, base::Ref<Bounds> box, double height);

static bool clearSight(base::Ref<Field> walk, base::Ref<Bounds> box, double height) {
  // Include the swept silhouette at the near edge and both sides of the perspective camera.
  // Half-metre sampling with a one-metre clearance also catches diagonal alleys between samples.
  for (double y = box->top - height * 1.4; y <= box->bottom + 1; y += 0.5) {
    for (double x = box->left - height * 0.65; x <= box->right + height * 0.65 + 0.5; x += 0.5) {
      if (sampleField(walk, x, y) < 1) return false;
    }
  }
  return true;
}

base::Array<base::Ref<Building>> cityPlan(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit,
                                          base::Array<base::Ref<Bounds>> streets) {
  const base::Array<base::Ref<Building>> buildings{};
  const auto rand = seededRandom(map->height * 29 + 812);
  const auto sites = occupiedSites(plan, kit).concat(streets);
  for (double z = 3; z < map->height - 2; z += 5.5) {
    for (double x = 4; x < map->width - 3; x += 7.5) {
      const double width = 3.8 + rand() * 3.2, depth = 2.8 + rand() * 2.2;
      const double height = 1.8 + rand() * 3.6;
      const double cx = x + (rand() - 0.5) * 1.2, cy = z + (rand() - 0.5) * 0.8;
      if (sampleField(plan->walk, cx, cy) < 2) continue;
      for (const auto& scale : base::Array<double>{1, 0.55}) {
        const double w = width * scale, d = depth * scale, h = height * scale * scale;
        const auto box = base::make<Bounds>({.left = cx - w / 2, .right = cx + w / 2, .top = cy - d / 2, .bottom = cy + d / 2});
        if (overlaps(box, sites) || !clearSight(plan->walk, box, ROOF_Y + h + 1)) continue;
        buildings.push(
            base::make<Building>({.x = cx, .y = cy, .bottom = ROOF_Y, .width = w, .depth = d, .height = h, .variant = base::floor(rand() * 16)}));
        sites.push(box);
        break;
      }
    }
  }
  // Towers beyond the deck rise out of a lower street. The southern blocks stay below playing level.
  for (double z = -83; z <= map->height + 74; z += 12) {
    for (double x = -89; x <= map->width + 88; x += 13) {
      const double dx = base::max(-x, x - map->width, 0), dz = base::max(-z, z - map->height, 0);
      if (base::max(dx, dz) < 8) continue;
      const double width = 5.5 + rand() * 6.8, depth = 5.5 + rand() * 5.3;
      const bool front = z > map->height || (dx > 0 && z > 0);
      const double top = front ? -3 - rand() * 12 : base::min(26, 0.6 * base::max(dx, dz)) * rand() + 2;
      buildings.push(base::make<Building>(
          {.x = x, .y = z, .bottom = -32, .width = width, .depth = depth, .height = 32 + top, .variant = base::floor(rand() * 16)}));
    }
  }
  return buildings;
}

}  // namespace cl::client
