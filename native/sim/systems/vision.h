// Vision per team. Sources are a team's living Operatives, Drones and structures. A team sees an entity if one
// of its sources has it within vision range and in line of sight on the grid. A unit standing in a cover patch
// is seen only by sources standing in the same patch. Projectiles, pickups and zones are never hidden by cover.
//
// Programs add two things on top (M3): a unit under a reveal status is seen by the revealing team whatever fog
// and cover say, and a hidden trap is seen by the other team only from within its reveal range.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/world/grid.h"

#include <string>

namespace cl::sim {

/** True while an Operative's attack or cast keeps cover from hiding it (spec v3 section 7, concealment). */
bool exposedByAct(base::Ref<World> world, base::Ref<Entity> e);

/**
 * True when an Operative is concealed from the other team right now: no source of the other team sees it, and it
 * is stealthed or camouflaged, or it stands in cover or smoke and did not just attack or cast. Its own team is told
 * this (the "hidden" display); that tells them that some enemy sees the Operative, never which source or where
 * (spec v3 section 7, concealment).
 */
bool hiddenFromEnemies(base::Ref<World> world, base::Ref<Entity> e);

/**
 * The one rule by which a vision source sees a point: within its radius, the point not in a cover patch other than
 * the source's own, and line of sight over the wall grid. `targetCover` is the cover patch of what stands at the
 * point (-1 for none or for things cover does not hide). Pure, so that a client draws its fog by the same rule.
 */
bool sourceSees(base::Ref<Grid> grid, double sx, double sy, double radius, double sourceCover, double x, double y, double targetCover);

/** Cover patch an entity counts as standing in for vision: living units and remote eyes (`sensor`) read cover. */
double visionCover(base::Ref<Grid> grid, std::string kind, bool alive, double x, double y);

/**
 * True if any vision source of `team` sees the point occupied by `e`. Uses the spatial index of bodies.
 * With `within` above 0 the source must also stand that close (hidden traps).
 */
bool teamSees(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> e, double reach, double within = 0,
              base::Array<base::Ref<Entity>> smokes = base::Array<base::Ref<Entity>>{});

/**
 * Recomputes `coverId` and `seenBy` for a single relocated entity immediately so same-tick events (`emitHeal`,
 * automatic targeting, attached zones) reflect post-relocation visibility rather than stale pre-teleport bits.
 */
void refreshEntityVision(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e);

/**
 * Recomputes `seenBy` for every entity from the positions at the end of the tick, and hands out a team's handle
 * for an entity the first time that team sees it. Expects the spatial index to be current.
 */
void updateVision(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
