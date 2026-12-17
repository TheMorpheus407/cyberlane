// One tick of the simulation. The order of the steps is part of the rules.
import type { MatchContext } from "../context.ts";
import type { World } from "../types.ts";
import { WINNER_NONE } from "../types.ts";
import { getEntity, sweepRemoved } from "../world/entity.ts";
import { rebuildSpatialIndex } from "../world/spatial.ts";
import { movePrograms } from "../programs/objects.ts";
import { updatePrograms } from "../programs/runtime.ts";
import { flushDirty } from "../programs/status.ts";
import { fireAttacks, moveProjectiles } from "./combat.ts";
import { applyCommands } from "./commands.ts";
import { applyDamageQueue } from "./damage.ts";
import { resolveDeaths } from "./death.ts";
import { spawnWaves, updateDrones } from "./drones.ts";
import { passiveIncome } from "./economy.ts";
import { clearWindowEvents } from "./events.ts";
import { updateCamps, updateNeutrals } from "./jungle.ts";
import { expireBuffs, relayIncome, updatePickups, updateRelay, updateWrecker } from "./objectives.ts";
import { moveSensors } from "../programs/blocks/obj.ts";
import { moveUnits } from "./movement.ts";
import { updateOperatives } from "./orders.ts";
import { regenerate, updateRespawns } from "./respawn.ts";
import { updateStructureState, updateStructureTargets } from "./structures.ts";
import { updateSummons } from "./summons.ts";
import { updateVision } from "./vision.ts";

/** True if the world stands exactly on a window boundary: snapshots are taken and hashes compared here. */
export function atWindowBoundary(ctx: MatchContext, world: World): boolean {
  return world.tick % ctx.windowTicks === 0;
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
export function step(ctx: MatchContext, world: World): void {
  if (world.winner !== WINNER_NONE) return;
  const rt = { ctx, world };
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

  world.tick++;
  // Record Operative position & Integrity every 0.5 s (15 ticks) for def.rewind (keep last 14 snapshots = 7 s).
  if (world.tick % 15 === 0) {
    for (let i = 0; i < world.players.length; i++) {
      const o = getEntity(world, world.players[i].entityId);
      if (!o || !o.alive) continue;
      o.history.push(world.tick, o.x, o.y, o.hp);
      if (o.history.length > 56) o.history.splice(0, o.history.length - 56);
    }
  }
  rebuildSpatialIndex(world.spatial, world.entities);
  updateVision(ctx, world);
}

// Recomputes everything derived from positions (spatial index, structure states, vision). The step does this
// itself; tools and tests call it after placing entities by hand.
export function refreshDerived(ctx: MatchContext, world: World): void {
  updateStructureState(ctx, world);
  rebuildSpatialIndex(world.spatial, world.entities);
  updateVision(ctx, world);
}
