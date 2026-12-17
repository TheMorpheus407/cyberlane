// Neutral objectives (M5): the buffs of camps, the Relay and the Wrecker. The numbers are in content/balance.json
// under `buffs` and `objectives`; the rule decisions are listed in the README of this package ("M5").
//
// Buffs    A buff is a set of granted Programs with an end tick (programs/runtime.ts, grantPrograms). It is
//          collected from a pickup, ends on its tick, and drops as a pickup again when its holder dies.
// Relay    Held by standing at it. The holder's team sees the trench and earns Credits.
// Wrecker  A neutral machine in its pit. The team of the killing blow gets a mech that joins a lane as a Drone.
import type { WalkShape } from "../content/data.ts";
import type { MatchContext } from "../context.ts";
import { teamName } from "../context.ts";
import { grantPrograms, revokePrograms } from "../programs/runtime.ts";
import type { Rt } from "../programs/types.ts";
import type { DamageInstance, Entity, HeldBuff, Player, World } from "../types.ts";
import { TEAM_NEUTRAL } from "../types.ts";
import { addEntity, applyUnitRules, getEntity } from "../world/entity.ts";
import { grantCredits, passiveCreditsAt } from "./economy.ts";
import { emitPublic } from "./events.ts";
import { resolveWalls, stopMoving } from "./movement.ts";

const PICKUP_RADIUS = 0.6;
/** Metres between the pickups of one Operative that died with several buffs. */
const DROP_SPACING = 0.9;

// ---- buffs ------------------------------------------------------------------------------------------------------

function heldBuff(player: Player, name: string): HeldBuff | undefined {
  for (const b of player.buffs) if (b.name === name) return b;
  return undefined;
}

/**
 * Gives a player a buff until `until`. Decision: an Operative holds any number of different buffs; the same
 * buff again does not stack, the later end counts.
 */
export function grantBuff(rt: Rt, player: Player, name: string, until: number): void {
  const have = heldBuff(player, name);
  if (have) {
    if (until > have.until) have.until = until;
    return;
  }
  const programs = rt.ctx.buffPrograms[name] ?? [];
  player.buffs.push({ name, until, states: grantPrograms(rt, player, programs) });
}

function removeBuff(rt: Rt, player: Player, b: HeldBuff): void {
  revokePrograms(rt, player, b.states);
  const i = player.buffs.indexOf(b);
  if (i >= 0) player.buffs.splice(i, 1);
}

/** Buffs end on their tick, wherever their holder is. */
export function expireBuffs(rt: Rt): void {
  const world = rt.world;
  for (const player of world.players) {
    if (player.buffs.length === 0) continue;
    for (let i = player.buffs.length - 1; i >= 0; i--) {
      const b = player.buffs[i];
      if (world.tick < b.until) continue;
      removeBuff(rt, player, b);
      world.events.push({ type: "buff", tick: world.tick, seat: player.seat, buff: b.name, change: "expired" });
    }
  }
}

/** Creates a pickup. `buffUntil` 0: a fresh drop of a camp that grants the full duration when it is collected. */
export function dropPickup(ctx: MatchContext, world: World, buff: string, x: number, y: number, buffUntil: number, originTeam: number): Entity {
  const p = addEntity(world, "pickup", buff, TEAM_NEUTRAL, x, y);
  p.radius = PICKUP_RADIUS;
  p.buffUntil = buffUntil;
  p.originTeam = originTeam;
  const lies = world.tick + ctx.rules.camps.pickupTicks;
  // Decision: the clock of a dropped buff keeps running on the ground; the pickup is gone when the buff would be.
  p.expireTick = buffUntil > 0 ? Math.min(lies, buffUntil) : lies;
  return p;
}

/**
 * An Operative died: every buff it held falls where it died, as a pickup that carries the buff's end tick.
 * Anybody may collect it: the killer's team steals it, the holder's team saves it.
 */
export function dropBuffs(rt: Rt, player: Player, e: Entity): void {
  const n = player.buffs.length;
  if (n === 0) return;
  const world = rt.world;
  const held = player.buffs.slice();
  for (let i = 0; i < n; i++) {
    const b = held[i];
    removeBuff(rt, player, b);
    world.events.push({ type: "buff", tick: world.tick, seat: player.seat, buff: b.name, change: "dropped" });
    if (b.until <= world.tick + 1) continue;
    const x = Math.max(0, Math.min(rt.ctx.grid.width, e.x + (i - (n - 1) / 2) * DROP_SPACING));
    dropPickup(rt.ctx, world, b.name, x, e.y, b.until, player.team);
  }
}

/**
 * Pickups disappear when their time is up, and are collected by a living Operative that touches them. If several
 * touch one in the same tick the nearest gets it; at the same distance the lower seat on even ticks and the
 * higher seat on odd ticks, so that neither team keeps that edge.
 */
export function updatePickups(rt: Rt): void {
  const { ctx, world } = rt;
  const list = world.entities;
  const odd = world.tick % 2 === 1;
  for (let i = 0; i < list.length; i++) {
    const p = list[i];
    if (p.kind !== "pickup" || p.removed) continue;
    if (world.tick >= p.expireTick) {
      p.removed = true;
      continue;
    }
    let taker: Player | undefined;
    let takerEntity: Entity | undefined;
    let best = 0;
    for (const player of world.players) {
      const o = getEntity(world, player.entityId) as Entity;
      if (!o.alive) continue;
      const dx = o.x - p.x;
      const dy = o.y - p.y;
      const reach = o.radius + p.radius;
      const d2 = dx * dx + dy * dy;
      if (d2 > reach * reach) continue;
      if (!taker || d2 < best || (d2 === best && odd)) {
        taker = player;
        takerEntity = o;
        best = d2;
      }
    }
    if (!taker || !takerEntity) continue;
    p.removed = true;
    const length = ctx.rules.buffTicks[p.subtype];
    const implemented = length !== undefined;
    const until = p.buffUntil > 0 ? p.buffUntil : world.tick + (length ?? 0);
    if (implemented) grantBuff(rt, taker, p.subtype, until);
    world.events.push({ type: "pickup", tick: world.tick, seat: taker.seat, buff: p.subtype, originTeam: p.originTeam, fresh: p.buffUntil === 0 });
    for (const team of [0, 1] as const) {
      if ((takerEntity.seenBy & (1 << team)) !== 0) {
        world.teamEvents[team].push({
          type: "pickup",
          tick: world.tick,
          entity: takerEntity.alias[team],
          buff: p.subtype,
          implemented,
          ticks: implemented ? until - world.tick : 0,
        });
      }
    }
  }
}

// ---- Relay ------------------------------------------------------------------------------------------------------

function inShape(s: WalkShape, x: number, y: number): boolean {
  if (s.shape === "disc") {
    const dx = x - s.x;
    const dy = y - s.y;
    return dx * dx + dy * dy <= s.r * s.r;
  }
  const abx = s.bx - s.ax;
  const aby = s.by - s.ay;
  const len2 = abx * abx + aby * aby;
  let t = len2 > 0 ? ((x - s.ax) * abx + (y - s.ay) * aby) / len2 : 0;
  t = Math.max(0, Math.min(1, t));
  const dx = x - (s.ax + abx * t);
  const dy = y - (s.ay + aby * t);
  return dx * dx + dy * dy <= s.r * s.r;
}

/** True if the point lies in the area the Relay shows to its holder: the map's shapes with the Relay's tags. */
export function inRelaySight(ctx: MatchContext, x: number, y: number): boolean {
  const shapes = ctx.relayArea;
  for (let i = 0; i < shapes.length; i++) if (inShape(shapes[i], x, y)) return true;
  return false;
}

/**
 * The Relay is taken by standing at it. A team makes progress in a tick in which at least one of its living
 * Operatives stands within the capture radius and no enemy Operative does. With both teams there nothing moves;
 * with nobody there (or only the holder) the progress runs back at the same speed. At full progress the team
 * holds the Relay, and for the lock time nobody can make progress. Taking it from the other team is the same
 * capture: there is no neutral step in between.
 */
export function updateRelay(ctx: MatchContext, world: World): void {
  const rules = ctx.rules.relay;
  const state = world.relay;
  if (!rules.on || state.entityId === 0 || world.tick < rules.first) return;
  const mast = getEntity(world, state.entityId) as Entity;
  const r2 = rules.captureRadius * rules.captureRadius;
  const present = [0, 0];
  for (const p of world.players) {
    const o = getEntity(world, p.entityId) as Entity;
    if (!o.alive) continue;
    const dx = o.x - mast.x;
    const dy = o.y - mast.y;
    if (dx * dx + dy * dy <= r2) present[p.team]++;
  }
  const locked = world.tick < state.lockedUntil;
  let contender = -1;
  if (!locked) {
    if (present[0] > 0 && present[1] === 0) contender = 0;
    else if (present[1] > 0 && present[0] === 0) contender = 1;
  }
  if (contender === state.owner) contender = -1;
  if (contender >= 0) {
    if (state.capTeam !== contender) {
      state.capTeam = contender;
      state.capTicks = 0;
    }
    state.capTicks++;
    if (state.capTicks >= rules.captureTicks) {
      const from = state.owner;
      state.owner = contender;
      state.lockedUntil = world.tick + rules.lockTicks;
      state.capTeam = -1;
      state.capTicks = 0;
      mast.team = contender as 0 | 1;
      world.events.push({ type: "objective", tick: world.tick, objective: "relay", change: "captured", team: contender, from, lane: -1 });
      // Decision: public. The mast shows its holder's colour and both teams' income changes with it.
      emitPublic(world, { type: "objective", tick: world.tick, objective: "relay", change: "captured", team: teamName(contender), lane: null });
    }
    return;
  }
  const contested = present[0] > 0 && present[1] > 0;
  if (state.capTeam >= 0 && !contested) {
    state.capTicks--;
    if (state.capTicks <= 0 || locked) {
      state.capTeam = -1;
      state.capTicks = 0;
    }
  }
}

/** While a team holds the Relay every one of its players earns the Relay's income, alive or dead, like passive income. */
export function relayIncome(ctx: MatchContext, world: World): void {
  const owner = world.relay.owner;
  if (owner < 0) return;
  const amount = passiveCreditsAt(world.tick, ctx.rules.relay.incomePerSecond, ctx.rules.tickRate);
  if (amount <= 0) return;
  for (const p of world.players) {
    if (p.team !== owner) continue;
    p.credits += amount;
    p.earned += amount;
    p.relayCredits += amount;
  }
}

// ---- Wrecker ----------------------------------------------------------------------------------------------------

/**
 * The lane the mech joins. Decision: the lane on which the taking team is furthest ahead, counted as the enemy
 * structures of the lane that do not stand (destroyed Nodes, Gates that are down); if the lanes are level, the
 * lane whose route passes nearest to the Wrecker's pit; then the first lane of the map. All of it is public.
 */
export function wreckerLane(ctx: MatchContext, world: World, team: number, x: number, y: number): number {
  let best = 0;
  let bestDown = -1;
  let bestD = 0;
  for (let lane = 0; lane < ctx.laneIds.length; lane++) {
    let down = 0;
    for (const s of world.structures) {
      if (s.team !== team && s.lane === lane && !s.alive) down++;
    }
    const route = ctx.routes[team === 0 ? 0 : 1][lane];
    let d = -1;
    for (let i = 0; i < route.length; i += 2) {
      const dx = route[i] - x;
      const dy = route[i + 1] - y;
      const d2 = dx * dx + dy * dy;
      if (d < 0 || d2 < d) d = d2;
    }
    if (down > bestDown || (down === bestDown && d < bestD)) {
      best = lane;
      bestDown = down;
      bestD = d;
    }
  }
  return best;
}

/** Index of the route point nearest to a position. */
function nearestRoutePoint(route: number[], x: number, y: number): number {
  let best = 0;
  let bestD = -1;
  for (let i = 0; i < route.length; i += 2) {
    const dx = route[i] - x;
    const dy = route[i + 1] - y;
    const d2 = dx * dx + dy * dy;
    if (bestD < 0 || d2 < bestD) {
      bestD = d2;
      best = i / 2;
    }
  }
  return best;
}

/** The mech: a Drone of the taking team that walks from the pit to its lane and then down the lane's route. */
export function spawnMech(ctx: MatchContext, world: World, team: 0 | 1, lane: number, x: number, y: number): Entity {
  const rules = ctx.rules.wrecker;
  const d = addEntity(world, "drone", "wrecker", team, x, y);
  applyUnitRules(d, rules.mech);
  d.lane = lane;
  // It joins the route where the route is nearest to the pit and walks on from there.
  d.routeIdx = nearestRoutePoint(ctx.routes[team][lane], x, y);
  d.prefersStructures = true;
  d.reward = rules.mechReward;
  d.thinkTick = world.tick;
  resolveWalls(ctx.grid, d);
  d.prevX = d.x;
  d.prevY = d.y;
  return d;
}

/** Timers of the Wrecker: the neutral machine returns to its pit, and a taken one sets off as a mech. */
export function updateWrecker(ctx: MatchContext, world: World): void {
  const rules = ctx.rules.wrecker;
  const state = world.wrecker;
  if (!rules.on || state.entityId === 0) return;
  const e = getEntity(world, state.entityId) as Entity;
  if (state.joinTick >= 0 && world.tick >= state.joinTick) {
    state.joinTick = -1;
    const mech = spawnMech(ctx, world, state.takenBy as 0 | 1, state.lane, e.homeX, e.homeY);
    world.events.push({ type: "objective", tick: world.tick, objective: "wrecker", change: "joined", team: state.takenBy, from: -1, lane: state.lane, entityId: mech.id });
  }
  if (state.respawnTick >= 0 && world.tick >= state.respawnTick) {
    state.respawnTick = -1;
    e.alive = true;
    e.hp = e.maxHp;
    e.x = e.homeX;
    e.y = e.homeY;
    e.prevX = e.x;
    e.prevY = e.y;
    e.targetId = 0;
    e.killer = null;
    stopMoving(e);
    for (let s = 0; s < state.hitAt.length; s++) state.hitAt[s] = -1;
    world.events.push({ type: "objective", tick: world.tick, objective: "wrecker", change: "spawned", team: -1, from: -1, lane: -1 });
    // Public: the time follows from the published numbers and the last take, which was public too.
    emitPublic(world, { type: "objective", tick: world.tick, objective: "wrecker", change: "spawned", team: null, lane: null });
  }
}

/** Damage to the neutral Wrecker is remembered per seat: it chooses its targets among those who fight it. */
export function noteWreckerHit(world: World, victim: Entity, attacker: Entity): void {
  if (victim.id !== world.wrecker.entityId || attacker.seat < 0) return;
  world.wrecker.hitAt[attacker.seat] = world.tick;
  if (victim.targetId === 0) victim.targetId = attacker.id;
}

/**
 * Target rule of the neutral Wrecker. Decision: every few seconds, and whenever it has no target, it turns on
 * the attacker with the most Integrity among the Operatives that damaged it within the last two such periods
 * and stand within its leash. A team therefore shares its fire, and one Operative alone takes all of it.
 * Ties: lower seat on even ticks, higher seat on odd ticks. Returns the target or undefined.
 */
export function wreckerTarget(ctx: MatchContext, world: World, e: Entity, current: Entity | undefined): Entity | undefined {
  const rules = ctx.rules.wrecker;
  const state = world.wrecker;
  if (current && world.tick < state.retargetTick) return current;
  const leash2 = rules.leash * rules.leash;
  const odd = world.tick % 2 === 1;
  let best: Entity | undefined;
  for (const p of world.players) {
    const at = state.hitAt[p.seat];
    if (at < 0 || world.tick - at > 2 * rules.retarget) continue;
    const o = getEntity(world, p.entityId) as Entity;
    if (!o.alive) continue;
    const dx = o.x - e.homeX;
    const dy = o.y - e.homeY;
    if (dx * dx + dy * dy > leash2) continue;
    if (!best || o.hp > best.hp || (o.hp === best.hp && odd)) best = o;
  }
  if (best) state.retargetTick = world.tick + rules.retarget;
  else for (let s = 0; s < state.hitAt.length; s++) state.hitAt[s] = -1;
  return best;
}

/**
 * The neutral Wrecker was destroyed. The team of the killing blow takes it: every member is paid, the lane is
 * chosen, and after a short delay the mech sets off from the pit. The pit is empty until the respawn time.
 */
export function wreckerTaken(ctx: MatchContext, world: World, e: Entity, killer: DamageInstance): void {
  const rules = ctx.rules.wrecker;
  const state = world.wrecker;
  state.respawnTick = world.tick + rules.respawn;
  for (let s = 0; s < state.hitAt.length; s++) state.hitAt[s] = -1;
  const team = killer.attackerTeam;
  if (team !== 0 && team !== 1) return;
  state.takenBy = team;
  state.lane = wreckerLane(ctx, world, team, e.homeX, e.homeY);
  state.joinTick = world.tick + rules.joinDelay;
  for (const p of world.players) {
    if (p.team === team) grantCredits(world, p.seat, rules.teamCredits, "wrecker");
  }
  world.events.push({ type: "objective", tick: world.tick, objective: "wrecker", change: "taken", team, from: -1, lane: state.lane, seat: killer.attackerSeat });
  // Decision: public, with the lane. A machine of that size setting off for a lane is not a secret.
  emitPublic(world, { type: "objective", tick: world.tick, objective: "wrecker", change: "taken", team: teamName(team), lane: ctx.laneIds[state.lane] });
}
