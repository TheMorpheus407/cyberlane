// One tick of the simulation. The order of the steps is part of the rules.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/** True if the world stands exactly on a window boundary: snapshots are taken and hashes compared here. */
bool atWindowBoundary(base::Ref<MatchContext> ctx, base::Ref<World> world);

/**
 * Advances the world by one tick (1/30 s). Does nothing once the match has ended.
 *
 *  1. On a window boundary: start a new event window and apply the buffered commands (casts start here).
 *  2. Timers: respawns, camp respawns, Drone waves, Gate recharge; structure vulnerability.
 *  3. Decisions: Operative orders, Drone and tower targets, neutrals. All read the vision of the previous tick.
 *  4. Movement, displacement, separation, wall collision.
 *  5. Projectiles and Program shots fly, then new attacks are launched.
 *  6. Programs: wind-ups, channels, recharge, statuses, zones, delayed effects; the effect queue is resolved in
 *     order (programs/runtime.ts). Damage that effects deal is queued like all other damage.
 *  7. All damage of the tick is applied, then all deaths are resolved (rewards, structures, end of match).
 *  8. Regeneration, passive income and the Relay's income, buffs that end, pickups, the Relay's capture; removed
 *     entities are dropped. (Step 2 also runs the Wrecker's timers; Sensors fly right after movement.)
 *  9. The tick counter advances and vision is recomputed from the final positions.
 */
void step(base::Ref<MatchContext> ctx, base::Ref<World> world);

// Recomputes everything derived from positions (spatial index, structure states, vision). The step does this
// itself; tools and tests call it after placing entities by hand.
void refreshDerived(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
