// One tick of the simulation. The order of the steps is part of the rules.
#include "sim/systems/step.h"
#include "sim/context.h"
#include "sim/programs/blocks/obj.h"
#include "sim/programs/derive.h"
#include "sim/programs/projectiles.h"
#include "sim/programs/runtime.h"
#include "sim/programs/types.h"
#include "sim/systems/combat.h"
#include "sim/systems/commands.h"
#include "sim/systems/damage.h"
#include "sim/systems/death.h"
#include "sim/systems/drones.h"
#include "sim/systems/economy.h"
#include "sim/systems/events.h"
#include "sim/systems/jungle.h"
#include "sim/systems/movement.h"
#include "sim/systems/objectives.h"
#include "sim/systems/orders.h"
#include "sim/systems/respawn.h"
#include "sim/systems/structures.h"
#include "sim/systems/summons.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

/** True if the world stands exactly on a window boundary: snapshots are taken and hashes compared here. */
bool atWindowBoundary(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  return base::mod(world->tick, ctx->windowTicks) == 0;
}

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
void step(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  if (world->winner != WINNER_NONE) return;
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  if (atWindowBoundary(ctx, world)) {
    clearWindowEvents(world);
    applyCommands(ctx, world);
  }
  updateRespawns(ctx, world);
  updateCamps(ctx, world);
  updateWrecker(ctx, world);
  spawnWaves(ctx, world);
  updateStructureState(ctx, world);

  updateOperatives(ctx, world);
  updateDrones(ctx, world);
  updateSummons(ctx, world);
  updateStructureTargets(ctx, world);
  updateNeutrals(ctx, world);

  moveUnits(ctx, world);
  moveSensors(rt);

  moveProjectiles(ctx, world);
  movePrograms(rt);
  fireAttacks(ctx, world);

  updatePrograms(rt);

  applyDamageQueue(ctx, world);
  resolveDeaths(ctx, world);
  flushDirty(rt);

  regenerate(ctx, world);
  passiveIncome(ctx, world);
  relayIncome(ctx, world);
  expireBuffs(rt);
  updatePickups(rt);
  updateRelay(ctx, world);
  flushDirty(rt);
  sweepRemoved(world);

  world->tick++;
  // Record Operative position & Integrity every 0.5 s (15 ticks) for def.rewind (keep last 14 snapshots = 7 s).
  if (base::mod(world->tick, 15) == 0) {
    for (double i = 0; i < world->players.length(); i++) {
      const auto o = getEntity(world, world->players[i]->entityId);
      if (!o || !o->alive) continue;
      o->history.push(world->tick, o->x, o->y, o->hp);
      if (o->history.length() > 56) o->history.splice(0, o->history.length() - 56);
    }
  }
  rebuildSpatialIndex(world->spatial, world->entities);
  updateVision(ctx, world);
}

// Recomputes everything derived from positions (spatial index, structure states, vision). The step does this
// itself; tools and tests call it after placing entities by hand.
void refreshDerived(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  updateStructureState(ctx, world);
  rebuildSpatialIndex(world->spatial, world->entities);
  updateVision(ctx, world);
}

}  // namespace cl::sim
