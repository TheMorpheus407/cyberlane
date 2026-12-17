#include "client/world/lampSites.h"

#include "base/inexact.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/buildings/plots.h"
#include "client/world/edgeStock.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "client/world/solidFootprints.h"

namespace cl::client {

/** Mount on the closed bank behind the wall casting so poles never embed in barrier caps, dressing both far and near curbs. */
base::Array<base::Ref<LampSite>> lampSites(base::Ref<SceneryGrid> grid, base::Array<base::Ref<WorldPlacement>> walls,
                                           base::Array<base::Ref<StreetVolume>> buildings) {
  const auto occupied = base::create<Plots>();
  for (const auto& building : buildings) occupied->add(building);
  const base::Array<base::Ref<LampSite>> sites{};
  for (const auto& p : walls) {
    if (!isWallRun(p)) continue;
    const double seed = base::mod(base::abs(base::inexact::sin(p->x * 15.13 + p->y * 27.53) * 1397.11), 1);
    const double spacing = 7.4 + seed * 4.6;
    const double c = base::inexact::cos(p->yaw), s = base::inexact::sin(p->yaw);
    // Stand clearly behind the wall casting (~0.78 m setback) so lanterns never intersect wall caps or corner posts.
    const double x = p->x - s * 0.78 + c * 0.35 * p->sx, y = p->y - c * 0.78 - s * 0.35 * p->sx;
    if (sites.some([&](base::Ref<LampSite> l) { return base::inexact::pow(l->x - x, 2) + base::inexact::pow(l->y - y, 2) < spacing * spacing; }))
      continue;
    const auto volume = base::make<LampSite>({
        {.x = x, .y = y, .yaw = p->yaw, .width = 0.44, .depth = 0.44, .height = 1.65 + seed * 0.55},
        // On the deck behind the casting, whatever the casting's own height.
        cityLevels()->deck,
        // Prefer warm amber streetlamps (~86%) so near curbs, railings, and planters catch warm golden light.
        seed > 0.14,
    });
    if (base::truthy(occupiedCells(grid, base::make<Volume>(
                                             {.x = volume->x, .y = volume->y, .width = volume->width, .depth = volume->depth, .yaw = volume->yaw}))
                         .length()) ||
        !occupied->available(volume, bayBounds(volume)))
      continue;
    sites.push(volume);
  }
  return sites;
}

}  // namespace cl::client
