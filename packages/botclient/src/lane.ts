// Lane play: last hits, denies, fights, sieges, pushing, and holding a position behind the own Drones.
import type { Command, EntityView, PlayerView, Point, StructureView } from "@cyberlane/sim";
import type { Brain } from "./brain.ts";
import { attack, enemiesAlive, moveTo } from "./brain.ts";
import { dist, pointAt, progressOf } from "./geometry.ts";
import { mechLane } from "./objectives.ts";

interface Scene {
  me: PlayerView["self"];
  // Enemy Operatives alive according to the kill feed.
  enemiesAlive: number;
  allyDrones: EntityView[];
  enemyDrones: EntityView[];
  allyOps: EntityView[];
  enemyOps: EntityView[];
  enemyTowers: StructureView[];
  ownTowers: StructureView[];
}

function readScene(b: Brain, view: PlayerView): Scene {
  const team = b.init.team;
  const s: Scene = {
    me: view.self,
    enemiesAlive: enemiesAlive(b, view),
    allyDrones: [],
    enemyDrones: [],
    allyOps: [],
    enemyOps: [],
    enemyTowers: [],
    ownTowers: [],
  };
  for (const e of view.entities) {
    if (e.kind === "drone") (e.team === team ? s.allyDrones : s.enemyDrones).push(e);
    else if (e.kind === "operative" && e.id !== view.self.id) (e.team === team ? s.allyOps : s.enemyOps).push(e);
  }
  for (const t of view.structures) {
    if (t.status !== "up") continue;
    (t.team === team ? s.ownTowers : s.enemyTowers).push(t);
  }
  return s;
}

/** Tower fire, in seconds, that a bot must be able to afford before it steps into a tower's range uncovered. */
const TANK_ENTER = 8;
// With no enemy Operative in sight near the tower, less is enough.
const TANK_ENTER_UNDEFENDED = 5;
// With every enemy Operative dead, the tower is the only thing shooting.
const TANK_ENTER_FREE = 2.5;
// Distance within which a bot prefers an attackable objective to pushing Drones.
const OBJECTIVE_PULL = 18;
// Once a siege is under way the bot stays until this little is left.
const TANK_STAY = 1.5;

/** Seconds of a tower's fire the bot can take before it would reach its retreat threshold. */
function tankSeconds(b: Brain, s: Scene, t: StructureView): number {
  const bal = b.init.balance;
  const data = bal.structures[t.kind as "outer" | "middle" | "gate" | "core"];
  const base = bal.mitigation.base;
  const dps = (data.attack.damage * data.attack.attacksPerSecond * base) / (base + s.me.plating);
  return (s.me.integrity - s.me.maxIntegrity * b.persona.retreatAt) / dps;
}

/**
 * A point is dangerous if an enemy tower covers it, unless at least two allied Drones keep the tower busy or the
 * bot is sturdy enough to take its fire for a while.
 */
function dangerous(b: Brain, s: Scene, x: number, y: number): boolean {
  for (const t of s.enemyTowers) {
    if (dist(x, y, t.x, t.y) > t.attackRange + s.me.radius + 1) continue;
    const defended = countNear(s.enemyOps, t.x, t.y, t.attackRange + 6) > 0;
    // A group brings the tower down sooner and shares its fire, so each member needs less.
    const group = 1 + countNear(s.allyOps, s.me.x, s.me.y, 10);
    const need = s.enemiesAlive === 0 ? TANK_ENTER_FREE : (defended ? TANK_ENTER : TANK_ENTER_UNDEFENDED) / group;
    if (tankSeconds(b, s, t) >= (b.sieging ? TANK_STAY : need)) continue;
    if (t.targetId === s.me.id) return true;
    let cover = 0;
    for (const d of s.allyDrones) {
      if (dist(d.x, d.y, t.x, t.y) <= t.attackRange + d.radius) cover++;
    }
    if (cover < 2) return true;
  }
  return false;
}

function inEnemyTowerRange(s: Scene, x: number, y: number): boolean {
  for (const t of s.enemyTowers) {
    if (dist(x, y, t.x, t.y) <= t.attackRange + s.me.radius + 0.5) return true;
  }
  return false;
}

/** Where the bot would stand to attack the target: its own position if in range, else the nearest point in range. */
function standPoint(s: Scene, t: { x: number; y: number; radius: number }): Point {
  const reach = s.me.attackRange + t.radius - 0.3;
  const d = dist(s.me.x, s.me.y, t.x, t.y);
  if (d <= reach) return { x: s.me.x, y: s.me.y };
  return { x: t.x + ((s.me.x - t.x) * reach) / d, y: t.y + ((s.me.y - t.y) * reach) / d };
}

function engageable(b: Brain, s: Scene, t: { x: number; y: number; radius: number }): boolean {
  const p = standPoint(s, t);
  return !dangerous(b, s, p.x, p.y);
}

function lowest(list: EntityView[]): EntityView | null {
  let best: EntityView | null = null;
  for (const e of list) {
    if (!best || e.integrity < best.integrity || (e.integrity === best.integrity && e.id < best.id)) best = e;
  }
  return best;
}

function countNear(list: EntityView[], x: number, y: number, range: number): number {
  let n = 0;
  for (const e of list) if (dist(e.x, e.y, x, y) <= range) n++;
  return n;
}

/** Rough duel estimate from what is public: the enemy's visible Integrity and its purchased Augments. */
function favourableFight(b: Brain, view: PlayerView, s: Scene, enemy: EntityView, boost: number): boolean {
  const bal = b.init.balance;
  const info = view.players.find((p) => p.seat === enemy.seat);
  const lv = (id: string): number => info?.build.augments[id] ?? 0;
  const aug = (id: string): number => bal.augments[id]?.perLevel ?? 0;
  const theirDamage = bal.operative.attack.damage + lv("weapon") * aug("weapon");
  const theirRate = bal.operative.attack.attacksPerSecond + lv("fireRate") * aug("fireRate");
  const theirPlating = bal.operative.plating + lv("plating") * aug("plating");
  const base = bal.mitigation.base;
  const myDps = (s.me.attackDamage * b.init.tickRate) / s.me.attackCooldown;
  const allies = 1 + countNear(s.allyOps, enemy.x, enemy.y, 10);
  const enemies = countNear(s.enemyOps, s.me.x, s.me.y, 10);
  const killTime = enemy.integrity / ((myDps * allies * base) / (base + theirPlating));
  const dieTime = s.me.integrity / ((theirDamage * theirRate * Math.max(1, enemies) * base) / (base + s.me.plating));
  return killTime <= dieTime * b.persona.aggression * boost;
}

function fallBack(b: Brain, view: PlayerView, metres: number): Command[] {
  const s = progressOf(b.line, view.self.x, view.self.y);
  const p = formationPoint(b, Math.max(4, s - metres));
  return moveTo(b, view, p.x, p.y);
}

/**
 * The enemy structure this lane is working on: the one structure of the lane that can be damaged right now, or
 * the Core once the lane's Gate is down.
 */
function laneObjective(b: Brain, view: PlayerView): StructureView | null {
  let gateDown = false;
  let core: StructureView | null = null;
  for (const t of view.structures) {
    if (t.team === b.init.team) continue;
    if (t.kind === "core") core = t;
    if (t.lane !== b.line.id) continue;
    if (t.status === "up" && t.vulnerable) return t;
    if (t.kind === "gate" && t.status !== "up") gateDown = true;
  }
  return gateDown && core && core.status === "up" && core.vulnerable ? core : null;
}

/** Lane play: last hits, denies, fights, structures, pushing, and otherwise a place behind the own Drones. */
export function laneField(b: Brain, view: PlayerView): Command[] {
  chooseLane(b, view);
  const s = readScene(b, view);
  const me = s.me;
  const reach = me.attackRange;
  const wasSieging = b.sieging;
  b.sieging = false;

  // A tower is shooting at me and I cannot afford it: leave its range.
  for (const t of s.enemyTowers) {
    if (t.targetId === me.id && tankSeconds(b, s, t) < (wasSieging ? TANK_STAY : TANK_ENTER)) return fallBack(b, view, 10);
  }
  // From here on the danger test may use the lower threshold if a siege is under way.
  b.sieging = wasSieging;

  // An enemy wave with nothing between it and me: back to the own tower.
  const alliesClose = countNear(s.allyDrones, me.x, me.y, 10);
  const threats = countNear(s.enemyDrones, me.x, me.y, 8);
  let ownTowerClose = false;
  for (const t of s.ownTowers) if (dist(t.x, t.y, me.x, me.y) <= 8) ownTowerClose = true;
  const sturdy = me.integrity > threats * 60 + me.maxIntegrity * b.persona.retreatAt;
  if (threats >= 3 && alliesClose === 0 && !ownTowerClose && !sturdy) return leave(b, view, 8);

  const inReach = (e: EntityView, extra: number): boolean => dist(e.x, e.y, me.x, me.y) <= reach + e.radius + extra;

  const lastHit = lowest(s.enemyDrones.filter((e) => e.integrity <= me.attackDamage && inReach(e, 4) && engageable(b, s, e)));
  if (lastHit) return keep(b, wasSieging, attack(b, view, lastHit));

  if (b.persona.deny) {
    const deny = lowest(
      s.allyDrones.filter((e) => e.integrity <= me.attackDamage && e.integrity < e.maxIntegrity * 0.5 && inReach(e, 2)),
    );
    if (deny) return keep(b, wasSieging, attack(b, view, deny, true));
  }

  // The objective comes before fights and before the wave when it is close or when nobody is alive to defend it:
  // damage to a structure is permanent, and a defender standing in its base heals faster than it can be hurt.
  const objective = laneObjective(b, view);
  if (objective && engageable(b, s, objective)) {
    const d = dist(objective.x, objective.y, me.x, me.y);
    if (s.enemiesAlive === 0 || d <= reach + objective.radius + OBJECTIVE_PULL) {
      b.sieging = true;
      if (objective.visible) return attack(b, view, objective);
      const p = standPoint(s, objective);
      return moveTo(b, view, p.x, p.y);
    }
  }

  const enemiesNear = countNear(s.enemyOps, me.x, me.y, 10);
  const alliesNear = 1 + countNear(s.allyOps, me.x, me.y, 10);
  const provoked = view.tick - b.attackedTick <= 2 * b.init.tickRate;
  let foe = lowest(s.enemyOps.filter((e) => inReach(e, 4)));
  if (provoked) foe = s.enemyOps.find((e) => e.id === b.attackerId && inReach(e, 4)) ?? foe;
  if (foe) {
    const p = standPoint(s, foe);
    const towerOk = !inEnemyTowerRange(s, p.x, p.y) || !dangerous(b, s, p.x, p.y);
    // Someone who is being shot at fights back unless the duel is clearly lost.
    const odds = favourableFight(b, view, s, foe, provoked ? 1.3 : 1);
    if (towerOk && enemiesNear <= alliesNear && odds) return keep(b, wasSieging, attack(b, view, foe));
    if (provoked && !odds) return leave(b, view, 8);
  }
  if (enemiesNear > alliesNear) return leave(b, view, 8);

  let structure: StructureView | null = null;
  let structureD = Infinity;
  for (const t of s.enemyTowers) {
    if (!t.visible || !t.vulnerable) continue;
    const d = dist(t.x, t.y, me.x, me.y);
    if (d <= reach + t.radius + 8 && d < structureD && engageable(b, s, t)) {
      structure = t;
      structureD = d;
    }
  }
  if (structure) {
    b.sieging = true;
    return attack(b, view, structure);
  }

  const push = lowest(s.enemyDrones.filter((e) => inReach(e, 5) && engageable(b, s, e)));
  if (push) return keep(b, wasSieging, attack(b, view, push));

  if (me.inBase && b.init.map.lanes.length > 1) {
    // Take the lane exit before setting a long route. Bots crossing behind the Core can push each other against
    // its collision footprint, where the move order stays active even though they cannot advance.
    const base = b.init.map.bases.find((p) => p.team === b.init.team);
    const exit = base && b.line.pts.find((p) => dist(base.x, base.y, p.x, p.y) > base.r + 1);
    if (exit) {
      const p = formationPoint(b, progressOf(b.line, exit.x, exit.y));
      return moveTo(b, view, p.x, p.y);
    }
  }
  // Nothing to shoot at: walk to the lane's objective if it can be attacked, with Drone cover or by taking its fire.
  if (objective && engageable(b, s, objective)) {
    b.sieging = true;
    if (objective.visible) return attack(b, view, objective);
    const p = standPoint(s, objective);
    return moveTo(b, view, p.x, p.y);
  }
  b.sieging = false;
  return holdLane(b, view, s);
}

// The whole team converges on a lane whose enemy Gate is down: that is the way to the Core while it is open.
// Structure states are public, so every bot of a team reaches the same decision without talking.
function chooseLane(b: Brain, view: PlayerView): void {
  let focus: string | null = null;
  for (const t of view.structures) {
    if (t.team === b.init.team || t.kind !== "gate" || t.status === "up" || t.lane === null) continue;
    if (t.lane === b.homeLane) {
      focus = t.lane;
      break;
    }
    if (focus === null) focus = t.lane;
  }
  // The jungler joins the lane of a Wrecker's mech for a while (objectives.ts), unless a Gate is down.
  b.line = b.lines[focus ?? mechLane(b, view) ?? b.homeLane] ?? b.line;
}

/** Keeps the siege flag while the bot shoots at something else for a moment. */
function keep(b: Brain, wasSieging: boolean, commands: Command[]): Command[] {
  b.sieging = wasSieging;
  return commands;
}

function leave(b: Brain, view: PlayerView, metres: number): Command[] {
  b.sieging = false;
  return fallBack(b, view, metres);
}

/** Stand a little behind the frontmost allied Drone of the lane; without Drones, at the own foremost tower. */
function holdLane(b: Brain, view: PlayerView, s: Scene): Command[] {
  let front = -1;
  for (const d of s.allyDrones) {
    if (d.lane !== b.line.id) continue;
    const p = progressOf(b.line, d.x, d.y);
    if (p > front) front = p;
  }
  let anchor = 8;
  for (const t of s.ownTowers) {
    if (t.lane !== b.line.id) continue;
    const p = progressOf(b.line, t.x, t.y);
    if (p > anchor) anchor = p;
  }
  // Never walk back just because the own Drones ahead have died: hold the ground reached, short of enemy towers.
  const here = progressOf(b.line, s.me.x, s.me.y);
  let want = front < 0 ? Math.max(anchor - 2, here) : Math.max(front - b.persona.standoff, here, 6);
  let p = pointAt(b.line, want);
  for (let i = 0; i < 10 && dangerous(b, s, p.x, p.y); i++) {
    want -= 3;
    p = pointAt(b.line, want);
  }
  p = formationPoint(b, want);
  return moveTo(b, view, p.x, p.y);
}

function formationPoint(b: Brain, at: number): Point {
  const p = pointAt(b.line, at);
  const ahead = pointAt(b.line, at + 1);
  const dx = ahead.x - p.x;
  const dy = ahead.y - p.y;
  const len = Math.sqrt(dx * dx + dy * dy);
  return len > 0.01 ? { x: p.x - (dy / len) * b.lateral, y: p.y + (dx / len) * b.lateral } : p;
}
