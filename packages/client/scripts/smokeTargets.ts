// Staged situations for the Programs checks of the main smoke run (smoke.ts), through the server's test hook at a
// window boundary (Stage, as in the objectives phase). The checks themselves stay what they were: real keys and
// clicks, the client's own aiming, queue, bar and drawing, the server's rules. Staged is only what used to be luck:
// that an enemy Drone stands on screen at the right distance when a charge is ready, and that the own Operative lives
// through the checks. Before, two of three runs failed on a loaded machine because the wave had moved on, the
// Operative had gone offline or the target walked out of range while the run was busy taking a still.
import type { DamageInstance, Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, createDrone, coverAt, getEntity, isNav, lineClear, ORDER_NONE } from "@cyberlane/sim";
import type { Stage } from "./smokeObjectives.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

/** A staged training target, in world coordinates, as the server placed it. */
export interface Target {
  id: number;
  x: number;
  y: number;
  /** Metres from the own Operative when it was placed. */
  distance: number;
}

function self(m: StageMatch, seat: number): Entity | null {
  const e = getEntity(m.world, m.world.players[seat].entityId);
  return e && e.alive && !e.removed ? e : null;
}

/**
 * An enemy Drone `dx`, `dy` metres from the own Operative: rooted (speed 0), it does not attack, it has the integrity
 * to take minutes of hits from the own wave and towers, and it pays nothing. Null if the Operative is offline.
 */
export function stageTarget(stage: Stage, seat: number, dx: number, dy: number, what: string): Promise<Target | null> {
  return stage.run(`training target ${what}: an enemy Drone ${dx.toFixed(1)}, ${dy.toFixed(1)} m from the own Operative`, (m) => {
    const me = self(m, seat);
    if (!me) return null;
    return trainingDrone(m, me, dx, dy);
  });
}

function trainingDrone(m: StageMatch, me: Entity, dx: number, dy: number): Target {
  const d = createDrone(m.ctx, m.world, me.team === 0 ? 1 : 0, 0, "melee", me.x + dx, me.y + dy);
  d.baseSpeed = 0;
  d.speed = 0;
  d.atkReadyTick = m.world.tick + 3600 * m.ctx.rules.tickRate;
  d.maxHp = 100000;
  d.hp = d.maxHp;
  d.reward = 0;
  return { id: d.id, x: d.x, y: d.y, distance: Math.hypot(d.x - me.x, d.y - me.y) };
}

// The lane fight can put a fixed offset in cover or behind a wall, outside team vision.
export function stageQueueTarget(stage: Stage, seat: number): Promise<Target | null> {
  return stage.run("clear approach for the queued cast", m => {
    const me = self(m, seat);
    if (!me) return null;
    const grid = m.ctx.grid;
    const dx = me.team === 0 ? 10 : -10;
    const occupied = [...m.world.entities, ...m.world.structures].filter(e => e !== me && e.alive && !e.removed);
    let best: { x: number; y: number; distance: number } | null = null;
    for (let y = 4; y < m.ctx.map.height - 4; y += 2) {
      for (let x = 12; x < m.ctx.map.width - 12; x += 2) {
        const distance = Math.hypot(x - me.x, y - me.y);
        if (best && distance >= best.distance) continue;
        if (!lineClear(grid, grid.nav, x, y, x + dx, y) || !isNav(grid, x, y) || !isNav(grid, x + dx, y)) continue;
        if (coverAt(grid, x, y) >= 0 || coverAt(grid, x + dx, y) >= 0) continue;
        if (occupied.some(e => Math.hypot(e.x - (x + dx / 2), e.y - y) < 14 + e.radius)) continue;
        best = { x, y, distance };
      }
    }
    if (!best) throw new Error("No clear queued-cast corridor");
    me.x = me.prevX = me.goalX = best.x;
    me.y = me.prevY = me.goalY = best.y;
    me.path = [];
    me.pathIdx = 0;
    me.amActive = false;
    me.order = ORDER_NONE;
    return trainingDrone(m, me, dx, 0);
  });
}

/** Takes a training target away: it dies by the core's own damage, from nobody (no Credits, no last hit). */
export function removeTarget(stage: Stage, target: Target | null): Promise<void> {
  if (!target) return Promise.resolve();
  return stage.run(`training target ${target.id} taken away`, (m) => {
    const d = getEntity(m.world, target.id);
    if (!d || !d.alive || d.removed) return;
    const blow: DamageInstance = { targetId: d.id, amount: d.hp * 100 + 1e6, type: "kinetic", sourceKind: "drone", attackerId: d.id, attackerTeam: d.team, attackerSeat: -1, programId: null, tick: m.world.tick };
    applyDamage(m.ctx, m.world, d, blow);
  });
}

/**
 * Two figures of both teams near each other: an Operative of the own team (the own one if it is online, else the
 * first online team mate) is set down 3 m from the nearest online enemy Operative, on walkable ground. Returns what
 * was done, or null if no pair was online.
 */
export function stageMeeting(stage: Stage, seat: number): Promise<string | null> {
  return stage.run("a meeting: an Operative of the own team set down 3 m from the nearest enemy Operative", (m) => {
    const ops = m.world.players.map((p) => getEntity(m.world, p.entityId)).filter((e): e is Entity => !!e && e.alive && !e.removed);
    const own = m.world.players[seat].team;
    const mover = ops.find((e) => e.seat === seat) ?? ops.find((e) => e.team === own);
    if (!mover) return null;
    const enemies = ops.filter((e) => e.team !== own).sort((a, b) => Math.hypot(a.x - mover.x, a.y - mover.y) - Math.hypot(b.x - mover.x, b.y - mover.y));
    const foe = enemies[0];
    if (!foe) return null;
    for (const [dx, dy] of [[-3, 0], [3, 0], [0, 3], [0, -3], [-2, 2], [2, -2], [-2, -2], [2, 2]]) {
      const x = foe.x + (own === 0 ? dx : -dx);
      const y = foe.y + dy;
      if (!isNav(m.ctx.grid, x, y)) continue;
      mover.x = mover.prevX = mover.goalX = x;
      mover.y = mover.prevY = mover.goalY = y;
      mover.path = [];
      mover.pathIdx = 0;
      mover.amActive = false;
      mover.order = ORDER_NONE;
      return `seat ${mover.seat} set down at ${x.toFixed(1)}, ${y.toFixed(1)}, 3 m from seat ${foe.seat}`;
    }
    return null;
  });
}

/** Where the Uplink check stands: the own Operative's place after the set-down and its distance from its base. */
export interface UplinkSpot {
  x: number;
  y: number;
  fromBase: number;
  /** True if the charge was staged (the Uplink had none yet). */
  charged: boolean;
}

/**
 * The Uplink check (B in the real match, smoke.ts): the own Uplink `programId` gets its charge if it has none, and
 * the own Operative is set down where its channel of five seconds is not broken by luck: on walkable ground at
 * least 30 m from its base, no enemy Operative or Drone within 16 m, no neutral within 10 m, no enemy structure
 * within its attack range plus 6 m, the place nearest to where it stands. The key, the cast, the channel and the
 * teleport stay the client's and the core's. Null if the Operative is offline or there is no such place.
 */
export function stageUplink(stage: Stage, seat: number, programId: string): Promise<UplinkSpot | null> {
  return stage.run(`the Uplink check: ${programId} charged, the own Operative set down 30 m or more from its base with no enemy near`, (m) => {
    const me = self(m, seat);
    if (!me) return null;
    const ps = m.world.players[seat].programs.find((p) => p.prog.id === programId);
    if (!ps || (me.team !== 0 && me.team !== 1)) return null;
    const base = m.ctx.bases[me.team];
    const others = [...m.world.entities, ...m.world.structures].filter((e) => e.alive && !e.removed && e.id !== me.id);
    const safe = (x: number, y: number): boolean => {
      for (const e of others) {
        const d = Math.hypot(e.x - x, e.y - y);
        if (e.kind === "neutral" && d < 10) return false;
        if (e.team === me.team || e.team === 2) continue;
        if ((e.kind === "operative" || e.kind === "drone") && d < 16) return false;
        if (e.kind === "structure" && d < e.atkRange + e.radius + 6) return false;
      }
      return true;
    };
    let best: { x: number; y: number; d: number } | null = null;
    for (let x = 2; x < m.ctx.map.width; x += 2) {
      for (let y = 2; y < m.ctx.map.height; y += 2) {
        if (Math.hypot(x - base.x, y - base.y) < Math.max(30, base.r + 8) || !isNav(m.ctx.grid, x, y) || !safe(x, y)) continue;
        const d = Math.hypot(x - me.x, y - me.y);
        if (!best || d < best.d) best = { x, y, d };
      }
    }
    if (!best) return null;
    me.x = me.prevX = me.goalX = best.x;
    me.y = me.prevY = me.goalY = best.y;
    me.path = [];
    me.pathIdx = 0;
    me.amActive = false;
    me.order = ORDER_NONE;
    // The charge the recharge would have brought (the core's own bookkeeping: a full Program has no fill).
    const charged = ps.charges < 1;
    if (charged) {
      ps.charges = Math.min(ps.prog.maxCharges, ps.charges + 1);
      if (ps.charges >= ps.prog.maxCharges) ps.fill = 0;
    }
    return { x: best.x, y: best.y, fromBase: Math.hypot(best.x - base.x, best.y - base.y), charged };
  });
}

/** From now on the own Operative is healed to full at every window boundary (while it is online); call the result to stop. */
export function keepAlive(stage: Stage, seat: number): () => void {
  return stage.every("the own Operative healed to full at every window boundary", (m) => {
    const me = self(m, seat);
    if (me) me.hp = me.maxHp;
  });
}
