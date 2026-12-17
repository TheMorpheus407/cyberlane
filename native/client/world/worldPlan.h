// Where every part of the world kit (art/world/kit) goes on a map. Pure: no DOM, no
// three.js, so the plan can be checked against the core's navigation grid in Node (test/worldPlan.test.ts).
//
// The map data stay the truth for movement and sight. Walls follow the zero line of the signed distance to the
// walkable shapes (the capsules and discs the core builds its grid from): the contour is traced by marching squares
// on a 0.25 m field, simplified, and every straight run gets the kit's block edge modules (`wall_2m`, `wall_4m`)
// stretched to its length, with corner posts and caps where the run turns. The maps are almost all slanted capsules
// and discs, so modules on a 2 m raster (the proof scene's way) would put walls up to a metre off the real edge.
// Floor and roof tiles lie on a 4 m grid and are clipped per pixel by the same field (and by a field per floor kind),
// so the visible edge between floor, wall and roof is the contour itself. Everything that looks solid and is not a
// wall of the map (camp tells, shop terminal, re-entry cradle, facades, signs, roof clutter) stands on blocked
// ground, outside every walkable cell; the court hardware, pads and markings are flush with the substrate.
// Planted cover follows the simulation brush grid.
#pragma once

#include "base/base.h"
#include "client/world/contours.h"
#include "client/world/fields.h"
#include "client/world/placements.h"
#include "sim/content/data.h"

namespace cl::client {

struct WorldPlan {
  base::Array<base::Ref<WorldPlacement>> placements;
  /** The contour as closed loops of x, y pairs, walkable on the right-hand side of the direction of travel. */
  base::Array<base::Array<double>> loops;
  base::Ref<Field> walk;
  /** Per floor kind: signed distance to the area where that floor shows. */
  base::Record<base::Ref<Field>, FloorKind> kinds;
};
CL_FIELDS(WorldPlan, placements, loops, walk, kinds);

struct PlanOptions {
  /** Kit sizes by part (art/world/world_table.json); parts not listed are not placed. */
  base::Record<base::Ref<KitDims>> kit;
  /** Leave out roof clutter, signs and rim facades. */
  base::Opt<bool> scenery = base::none;
  /** Body radius of the Relay and the Wrecker (balance objectives). */
  base::Opt<base::Record<double>> objectiveRadius = base::none;
};
CL_FIELDS(PlanOptions, kit, scenery, objectiveRadius);

base::Ref<WorldPlan> planWorld(base::Ref<sim::MapData> map, base::Ref<PlanOptions> opts);

}  // namespace cl::client
