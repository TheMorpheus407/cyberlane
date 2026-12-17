// Death timers, respawn in the base, and regeneration of Integrity, Bandwidth and Energy.
import type { Rules } from "../content/rules.ts";
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { deriveStats } from "../programs/derive.ts";
import { lockProgramsByStatus } from "../programs/exec.ts";
import { ownerRespawned } from "../programs/runtime.ts";
import { applyHealCut } from "../programs/status.ts";
import { emitSeen } from "./events.ts";

/** Respawn delay in ticks for a death at `tick`: base plus a step per full minute of match time, capped. */
export function respawnDelay(rules: Rules, tick: number): number {
  const minutes = Math.floor(tick / (60 * rules.tickRate));
  return Math.min(rules.respawn.max, rules.respawn.base + rules.respawn.perMinute * minutes);
}

export function inOwnBase(ctx: MatchContext, e: Entity): boolean {
  if (e.team !== 0 && e.team !== 1) return false;
  const b = ctx.bases[e.team];
  const dx = e.x - b.x;
  const dy = e.y - b.y;
  return dx * dx + dy * dy <= b.r * b.r;
}

export function updateRespawns(ctx: MatchContext, world: World): void {
  for (const player of world.players) {
    const e = getEntity(world, player.entityId) as Entity;
    if (e.alive || e.respawnTick < 0 || world.tick < e.respawnTick) continue;
    const spawn = ctx.bases[player.team].spawns[player.slot];
    e.alive = true;
    e.hp = e.maxHp;
    // Decision: an Operative comes back with full Bandwidth and Energy, as it does with full Integrity.
    e.bw = e.bwMax;
    e.en = e.enMax;
    e.x = spawn.x;
    e.y = spawn.y;
    e.prevX = e.x;
    e.prevY = e.y;
    e.facingX = player.team === 1 ? -1 : 1;
    e.facingY = 0;
    e.history.length = 0;
    e.critAcc = 0;
    e.respawnTick = -1;
    e.killer = null;
    e.atkReadyTick = world.tick;
    emitSeen(world, "respawn", e);
    ownerRespawned({ ctx, world }, player, e);
  }
}

/**
 * The sortie: standing in the own base keeps it armed, leaving starts its clock, damage ends it. The speed is
 * derived from `sortieUntil`, so the stats are derived again whenever the state flips.
 */
function updateSortie(ctx: MatchContext, world: World, e: Entity): void {
  const sortie = ctx.rules.sortie;
  if (sortie.ticks === 0) return;
  const was = world.tick < e.sortieUntil;
  if (inOwnBase(ctx, e)) e.sortieUntil = world.tick + 1 + sortie.ticks;
  else if (was && e.hurtTick === world.tick) e.sortieUntil = 0;
  // The next step is the first that moves with the new state.
  const now = world.tick + 1 < e.sortieUntil;
  if (was !== now) deriveStats({ ctx, world }, e);
}

/** Operatives regenerate slowly everywhere and quickly inside their own base (v2 section 13: all three pools). */
export function regenerate(ctx: MatchContext, world: World): void {
  const fast = ctx.rules.baseRegenPerTick;
  for (const player of world.players) {
    const e = getEntity(world, player.entityId) as Entity;
    if (!e.alive) continue;
    const home = (e.hp < e.maxHp || e.bw < e.bwMax || e.en < e.enMax) && inOwnBase(ctx, e);
    const rt = { ctx, world };
    updateSortie(ctx, world, e);
    if (e.hp < e.maxHp) {
      if (e.regen > e.baseRegen + 1e-9) lockProgramsByStatus(rt, e, (kind, stat) => kind === "buff" && stat === "regen");
      e.hp = Math.min(e.maxHp, e.hp + applyHealCut(e, e.regen) + (home ? e.maxHp * fast : 0));
    }
    // st.boost "resourceRegen" (the OVERCLOCK buff) raises the regeneration of both runtime resources by a share.
    if (e.bw < e.bwMax || e.en < e.enMax) {
      if (e.resBoost > 1e-9) lockProgramsByStatus(rt, e, (kind, stat) => kind === "buff" && stat === "resourceRegen");
    }
    if (e.bw < e.bwMax) e.bw = Math.min(e.bwMax, e.bw + e.bwRegen * (1 + e.resBoost) + (home ? e.bwMax * fast : 0));
    if (e.en < e.enMax) e.en = Math.min(e.enMax, e.en + e.enRegen * (1 + e.resBoost) + (home ? e.enMax * fast : 0));
  }
}
