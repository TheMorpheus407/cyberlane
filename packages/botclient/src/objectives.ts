// Neutral objectives for the default bots: buff pickups, the Relay, the Wrecker and its mech (M5). The same
// rules as the script packages use (content/scripts/common/objectives.lua).
//
// A team of bots does not talk, but every member reads the same team view. Each question is answered from what
// the whole team sees (positions and Integrity of allies, the public state of the objectives, the kill feed),
// so every member reaches the same answer about who goes:
//
//   pickups  the ally nearest to a pickup takes it, if it is close enough for its role and the place is safe;
//   Relay    the nearest fit ally captures it when it is free or the enemy's and not locked; while the team
//            holds it and the mast shows an enemy capture, as many allies as there are enemies go to defend;
//   Wrecker  up to three fit allies near enough go when the team outnumbers the enemy by two (after a won
//            fight) and can afford its fire, or when the enemy has it low; they gather outside its leash,
//            start together, and leave when they are outnumbered at the pit or too hurt;
//   mech     when a Wrecker is taken (the lane is announced) the jungler plays that lane for a while.
import type { Command, EntityView, ObjectiveView, PlayerView } from "@cyberlane/sim";
import type { Brain } from "./brain.ts";
import { attack, enemiesAlive, moveTo } from "./brain.ts";
import { dist } from "./geometry.ts";

export type Role = "lane" | "jungle";


const PICKUP_REACH: Record<Role, number> = { lane: 14, jungle: 34 };
const RELAY_REACH: Record<Role, number> = { lane: 40, jungle: 90 };
const RETRY_SECONDS = 20;
const WRECKER_PARTY = 3;
const WRECKER_REACH = 75;
const FIT_SHARE = 0.6;
const COMMIT_SECONDS = 40;
const GATHER_SECONDS = 14;
const MECH_SECONDS = 70;

interface Mate {
  x: number;
  y: number;
  integrity: number;
  maxIntegrity: number;
  seat: number;
}

interface Scene {
  team: Mate[];
  allyOps: EntityView[];
  enemyOps: EntityView[];
  enemyDrones: EntityView[];
  pickups: EntityView[];
  sensors: EntityView[];
  wrecker: EntityView | null;
}

function read(view: PlayerView): Scene {
  const me = view.self;
  const s: Scene = { team: [{ x: me.x, y: me.y, integrity: me.integrity, maxIntegrity: me.maxIntegrity, seat: me.seat }], allyOps: [], enemyOps: [], enemyDrones: [], pickups: [], sensors: [], wrecker: null };
  for (const e of view.entities) {
    if (e.kind === "operative" && e.id !== me.id) {
      if (e.team === view.team) {
        s.allyOps.push(e);
        s.team.push(e);
      } else {
        s.enemyOps.push(e);
      }
    } else if (e.kind === "drone" && e.team !== view.team) s.enemyDrones.push(e);
    else if (e.kind === "pickup") s.pickups.push(e);
    else if (e.kind === "sensor" && e.team !== view.team) s.sensors.push(e);
    else if (e.kind === "neutral" && e.subtype === "wrecker") s.wrecker = e;
  }
  return s;
}

function countNear(list: { x: number; y: number }[], x: number, y: number, range: number): number {
  let n = 0;
  for (const e of list) if (dist(e.x, e.y, x, y) <= range) n++;
  return n;
}

/** My place among the living allies by distance to a point (1 = nearest); `fit` leaves out allies below that share. */
function rank(s: Scene, x: number, y: number, fit = 0): number {
  const me = s.team[0];
  const mine = dist(me.x, me.y, x, y);
  let place = 1;
  for (let i = 1; i < s.team.length; i++) {
    const a = s.team[i];
    if (a.integrity < a.maxIntegrity * fit) continue;
    const d = dist(a.x, a.y, x, y);
    if (d < mine || (d === mine && a.seat < me.seat)) place++;
  }
  return place;
}

function hasCharges(view: PlayerView, seat: number): boolean {
  const info = view.players[seat];
  return info !== undefined && info.programs !== null && info.programs.some((p) => p.maxCharges > 0);
}

function wanted(view: PlayerView, s: Scene, p: EntityView): boolean {
  const buff = p.buffs[0];
  if (!buff) return false;
  const enemyNear = countNear(s.enemyOps, p.x, p.y, 15) > 0;
  const held = view.self.buffs.find((b) => b.name === buff.name);
  if (held && held.ticksLeft >= buff.ticksLeft && !enemyNear) return false;
  if (buff.name === "OVERCLOCK" && !hasCharges(view, view.self.seat) && !enemyNear) {
    for (const a of s.allyOps) if (hasCharges(view, a.seat) && dist(a.x, a.y, p.x, p.y) <= 20) return false;
  }
  return true;
}

function grab(b: Brain, view: PlayerView, s: Scene, role: Role): Command[] | null {
  const me = view.self;
  let best: EntityView | null = null;
  let bestD = Infinity;
  for (const p of s.pickups) {
    const d = dist(me.x, me.y, p.x, p.y);
    const inTime = (d / Math.max(1, me.moveSpeed)) * b.init.tickRate + 15 < p.expiresIn;
    if (d > PICKUP_REACH[role] || !inTime || d >= bestD || rank(s, p.x, p.y) !== 1 || !wanted(view, s, p)) continue;
    if (countNear(s.enemyOps, p.x, p.y, 9) > 1 + countNear(s.allyOps, p.x, p.y, 9)) continue;
    if (underEnemyTower(view, p.x, p.y)) continue;
    best = p;
    bestD = d;
  }
  return best ? moveTo(b, view, best.x, best.y) : null;
}

function underEnemyTower(view: PlayerView, x: number, y: number): boolean {
  for (const t of view.structures) {
    if (t.team !== view.team && t.status === "up" && dist(t.x, t.y, x, y) <= t.attackRange + 1.5) return true;
  }
  return false;
}

/** A point at an objective on the side of the own base. */
function sidePoint(b: Brain, o: { x: number; y: number }, metres: number): { x: number; y: number } {
  return { x: o.x + (b.init.team === "A" ? -metres : metres), y: o.y };
}

function nearestInReach(view: PlayerView, list: EntityView[], extra: number): EntityView | null {
  const me = view.self;
  let best: EntityView | null = null;
  for (const e of list) {
    if (dist(e.x, e.y, me.x, me.y) > me.attackRange + e.radius + extra) continue;
    if (!best || e.integrity < best.integrity || (e.integrity === best.integrity && e.id < best.id)) best = e;
  }
  return best;
}

function relay(b: Brain, view: PlayerView, s: Scene, role: Role, r: ObjectiveView): Command[] | null {
  const me = view.self;
  const mem = b.objectives;
  const hz = b.init.tickRate;
  if (!r.up) return null;
  const d = dist(me.x, me.y, r.x, r.y);
  if (d > RELAY_REACH[role] || me.integrity < me.maxIntegrity * (b.persona.retreatAt + 0.15)) return null;
  const enemies = countNear(s.enemyOps, r.x, r.y, r.captureRadius + 6);
  if (r.owner === view.team) {
    if (r.capturingTeam === null || r.capturingTeam === view.team) return null;
    if (rank(s, r.x, r.y, 0.4) > Math.min(3, Math.max(1, enemies))) return null;
  } else {
    const walkTicks = (d / Math.max(1, me.moveSpeed)) * hz;
    if (r.lockedUntilTick !== null && r.lockedUntilTick - view.tick > walkTicks) return null;
    if (view.tick < mem.retry || rank(s, r.x, r.y, 0.5) > 1) return null;
  }
  if (enemies > 1 + countNear(s.allyOps, r.x, r.y, 12)) {
    mem.retry = view.tick + RETRY_SECONDS * hz;
    return null;
  }
  const foe = enemies > 0 ? nearestInReach(view, s.enemyOps, 3) : null;
  if (foe) return attack(b, view, foe);
  const p = sidePoint(b, r, 3);
  return moveTo(b, view, p.x, p.y);
}

/** Damage per second of a player's basic attacks, from its public build. */
function attackRate(b: Brain, view: PlayerView, seat: number): number {
  const bal = b.init.balance;
  const info = view.players[seat];
  const lv = (id: string): number => info?.build.augments[id] ?? 0;
  const per = (id: string): number => bal.augments[id]?.perLevel ?? 0;
  return (bal.operative.attack.damage + lv("weapon") * per("weapon")) * (bal.operative.attack.attacksPerSecond + lv("fireRate") * per("fireRate"));
}

function wrecker(b: Brain, view: PlayerView, s: Scene, w: ObjectiveView): Command[] | null {
  const me = view.self;
  const mem = b.objectives;
  const hz = b.init.tickRate;
  if (!w.up) {
    mem.commit = 0;
    return null;
  }
  if (view.tick < mem.block) return null;
  const data = b.init.balance.objectives.wrecker;
  const group = s.team
    .map((a) => ({ a, d: dist(a.x, a.y, w.x, w.y) }))
    .filter((g) => g.a.integrity >= g.a.maxIntegrity * FIT_SHARE && g.d <= WRECKER_REACH)
    .sort((p, q) => (p.d !== q.d ? p.d - q.d : p.a.seat - q.a.seat))
    .slice(0, WRECKER_PARTY);
  const size = group.length;
  const member = group.some((g) => g.a.seat === me.seat);
  let rate = 0;
  let weakest = Infinity;
  for (const g of group) {
    rate += attackRate(b, view, g.a.seat);
    weakest = Math.min(weakest, g.a.integrity);
  }
  const atPit = countNear(s.team, w.x, w.y, 16);
  const enemiesAtPit = countNear(s.enemyOps, w.x, w.y, 16);
  const unit = s.wrecker;
  const left = unit ? unit.integrity : data.neutral.integrity;
  const low = unit !== null && unit.integrity < unit.maxIntegrity * 0.3;
  if (mem.commit > view.tick) {
    if ((enemiesAtPit > atPit && !low) || me.integrity < me.maxIntegrity * (b.persona.retreatAt + 0.1)) {
      mem.commit = 0;
      mem.block = view.tick + RETRY_SECONDS * hz;
      return null;
    }
  } else {
    mem.commit = 0;
    if (!member || size < 2 || rate <= 0) return null;
    const base = b.init.balance.mitigation.base;
    const seconds = left / rate;
    const fire = (data.neutral.attack.damage * data.neutral.attack.attacksPerSecond * base) / (base + me.plating);
    const affordable = (seconds * fire) / size <= weakest * 0.5;
    let alliesAlive = 0;
    for (const p of view.players) if (p.team === view.team && p.alive === true) alliesAlive++;
    const outnumber = enemiesAlive(b, view) <= alliesAlive - 2;
    const contested = unit !== null && unit.integrity < unit.maxIntegrity * 0.45 && enemiesAtPit <= size;
    // Measured in league play: going for it at even numbers, just because the group is quick
    // enough, cost a team more farm than the mech returned. So: after a won fight, or to take it from the enemy.
    if (!(affordable && seconds <= 40 && outnumber) && !contested) return null;
    mem.commit = view.tick + COMMIT_SECONDS * hz;
    mem.gather = view.tick + GATHER_SECONDS * hz;
  }
  const started = unit !== null && unit.integrity < unit.maxIntegrity;
  if (!started && atPit < size && view.tick < mem.gather) {
    const p = sidePoint(b, w, data.leashRange + 2.5);
    return moveTo(b, view, p.x, p.y);
  }
  if (unit) return attack(b, view, unit);
  const p = sidePoint(b, w, me.attackRange);
  return moveTo(b, view, p.x, p.y);
}

/**
 * One window of objective play, or null if the window belongs to the role. Called after the walk home was
 * decided and before the lane or the jungle.
 */
export function objectiveField(b: Brain, view: PlayerView, role: Role): Command[] | null {
  const mem = b.objectives;
  for (const ev of view.events) {
    if (ev.type === "objective" && ev.objective === "wrecker" && ev.change === "taken" && ev.lane !== null) {
      mem.mech = { lane: ev.lane, until: view.tick + MECH_SECONDS * b.init.tickRate };
      mem.commit = 0;
    }
  }
  if (!view.self.alive) return null;
  const s = read(view);
  if (view.objectives.length === 0 && s.pickups.length === 0 && s.sensors.length === 0) return null;
  const picked = grab(b, view, s, role);
  if (picked) return picked;
  for (const o of view.objectives) {
    if (o.type !== "wrecker") continue;
    const cmd = wrecker(b, view, s, o);
    if (cmd) return cmd;
  }
  for (const o of view.objectives) {
    if (o.type !== "relay") continue;
    const cmd = relay(b, view, s, role, o);
    if (cmd) return cmd;
  }
  // An enemy Sensor whose holder is out of sight keeps watching: shoot it down when nothing else is going on.
  if (s.enemyOps.length === 0 && (role === "jungle" || s.enemyDrones.length === 0)) {
    for (const e of s.sensors) {
      if (e.sourceId === null && dist(e.x, e.y, view.self.x, view.self.y) <= view.self.attackRange + e.radius) return attack(b, view, e);
    }
  }
  return null;
}

/** The lane the jungler should play right now because a Wrecker's mech walks it, or null. */
export function mechLane(b: Brain, view: PlayerView): string | null {
  const m = b.objectives.mech;
  return b.jungle && m !== null && view.tick < m.until && b.lines[m.lane] !== undefined ? m.lane : null;
}
