// Casting: when a bot uses which of its Programs. A build lists its Programs with a tactic each; once per window
// the first tactic that applies becomes a cast command. Everything is decided from the filtered view.
import type { Command, EntityView, PlayerView } from "@cyberlane/sim";
import type { Brain } from "./brain.ts";
import { dist } from "./geometry.ts";

/**
 * How a Program is used:
 * - shot: a line skillshot, aimed at where an enemy Operative will be; with `farm` also at Drone waves.
 * - target: cast on an enemy Operative in range (optionally only below a share of its Integrity).
 * - circle: a ground area, aimed like a shot; with `farm` also at Drone waves.
 * - nova: an area around the bot, used when an enemy Operative stands inside.
 * - shield: used when hurt and under fire. heal: used when hurt.
 * - buff: used while attacking an Operative or a structure.
 * - gapclose: a targeted dash onto an enemy the bot wants to fight.
 * - escape: a dash toward the own base while retreating with an enemy near.
 */
export type Tactic = "shot" | "target" | "circle" | "nova" | "shield" | "heal" | "buff" | "gapclose" | "escape";

export interface KitEntry {
  id: string;
  use: Tactic;
  /** Distance to the enemy within which the Program is used (cast range, or radius for a nova). */
  range: number;
  /** Shots: metres per second, for leading. Circles: seconds until the hit. */
  speed?: number;
  delay?: number;
  /** Wind-up of the cast in seconds. */
  windup?: number;
  /** Runtime cost, so that the bot does not send casts it cannot pay. */
  bandwidth?: number;
  energy?: number;
  /** shield, heal: own Integrity share below which it is used. target: the enemy's share. */
  below?: number;
  /** Also used on Drone waves while Bandwidth is above 60 %. */
  farm?: boolean;
}

/** Remembers where enemy Operatives were, to estimate their velocity. Call once per window. */
export function track(b: Brain, view: PlayerView): void {
  for (const e of view.entities) {
    if (e.kind !== "operative" || e.team === b.init.team) continue;
    const last = b.seen[e.id];
    if (last && view.tick > last.tick && view.tick - last.tick <= 6) {
      const dt = (view.tick - last.tick) / b.init.tickRate;
      last.vx = (e.x - last.x) / dt;
      last.vy = (e.y - last.y) / dt;
    } else if (!last || view.tick - last.tick > 6) {
      b.seen[e.id] = { x: e.x, y: e.y, tick: view.tick, vx: 0, vy: 0 };
      continue;
    }
    last.x = e.x;
    last.y = e.y;
    last.tick = view.tick;
  }
}

function ready(view: PlayerView, k: KitEntry): boolean {
  const me = view.self;
  if ((k.bandwidth ?? 0) > me.bandwidth || (k.energy ?? 0) > me.energy) return false;
  for (const p of me.programs) if (p.id === k.id) return p.charges >= 1;
  return false;
}

/** Where a unit will be after `seconds`, if it keeps walking as it did during the last window. */
function lead(b: Brain, e: EntityView, seconds: number): { x: number; y: number } {
  const s = b.seen[e.id];
  // A stunned or rooted target stays where it is.
  if (!s || e.disabled || e.rooted) return { x: e.x, y: e.y };
  return { x: e.x + s.vx * seconds, y: e.y + s.vy * seconds };
}

function nearestEnemy(b: Brain, view: PlayerView, range: number): EntityView | null {
  let best: EntityView | null = null;
  let bestD = Infinity;
  for (const e of view.entities) {
    if (e.kind !== "operative" || e.team === b.init.team) continue;
    const d = dist(e.x, e.y, view.self.x, view.self.y) - e.radius;
    if (d <= range && (d < bestD || (d === bestD && best !== null && e.id < best.id))) {
      best = e;
      bestD = d;
    }
  }
  return best;
}

/** The Drone of an enemy wave around which most others stand, if there are at least three in range. */
function waveCentre(b: Brain, view: PlayerView, range: number): EntityView | null {
  const drones = view.entities.filter((e) => e.kind === "drone" && e.team !== b.init.team && dist(e.x, e.y, view.self.x, view.self.y) <= range);
  if (drones.length < 3) return null;
  let best: EntityView | null = null;
  let bestN = 0;
  for (const d of drones) {
    let n = 0;
    for (const o of drones) if (dist(d.x, d.y, o.x, o.y) <= 3) n++;
    if (n > bestN || (n === bestN && best !== null && d.id < best.id)) {
      best = d;
      bestN = n;
    }
  }
  return best;
}

function underFire(b: Brain, view: PlayerView): boolean {
  return view.tick - b.attackedTick <= b.init.tickRate || nearestEnemy(b, view, 8) !== null;
}

/**
 * The cast the bot wants to make in this window, or null. At most one: a cast shares the action of the window
 * with an attack command.
 */
export function castCommand(b: Brain, view: PlayerView, kit: KitEntry[]): Command | null {
  const me = view.self;
  if (!me.alive || me.disabled || me.casting !== null) return null;
  // One decision per command window: the answer to the last cast is not in this view yet.
  if (view.tick - b.castTick < 2 * b.init.windowTicks) return null;
  const share = me.integrity / me.maxIntegrity;
  for (const k of kit) {
    if (!ready(view, k)) continue;
    let cmd: Command | null = null;
    if (k.use === "shot" || k.use === "circle") {
      const foe = nearestEnemy(b, view, k.range * 0.92);
      if (foe) {
        const d = dist(foe.x, foe.y, me.x, me.y);
        const t = (k.windup ?? 0) + (k.use === "shot" ? d / (k.speed ?? 20) : (k.delay ?? 0)) + 0.1;
        const p = lead(b, foe, t);
        cmd = { type: "cast", program: k.id, x: p.x, y: p.y };
      } else if (k.farm && me.bandwidth > me.maxBandwidth * 0.6) {
        const wave = waveCentre(b, view, k.range * 0.9);
        if (wave) cmd = { type: "cast", program: k.id, x: wave.x, y: wave.y };
      }
    } else if (k.use === "target" || k.use === "gapclose") {
      const foe = nearestEnemy(b, view, k.range - 0.2);
      if (foe && (k.below === undefined || foe.integrity <= k.below * foe.maxIntegrity)) {
        // A gap closer commits the bot to the fight: only onto a target that is weaker, and not from a retreat.
        const wants = k.use === "target" || (b.mode === "field" && foe.integrity / foe.maxIntegrity <= share + 0.15 && share > b.persona.retreatAt + 0.15);
        if (wants) cmd = { type: "cast", program: k.id, target: foe.id };
      }
    } else if (k.use === "nova") {
      if (nearestEnemy(b, view, k.range * 0.85)) cmd = { type: "cast", program: k.id };
    } else if (k.use === "shield") {
      if (share < (k.below ?? 0.8) && underFire(b, view)) cmd = { type: "cast", program: k.id };
    } else if (k.use === "heal") {
      if (share < (k.below ?? 0.6)) cmd = { type: "cast", program: k.id };
    } else if (k.use === "buff") {
      if (me.order === "attack" && me.targetId !== null && me.attackReadyIn <= 6) {
        const t = view.entities.find((e) => e.id === me.targetId) ?? view.structures.find((s) => s.id === me.targetId);
        // Worth it against Operatives, structures and camps, not against a Drone.
        if (t !== undefined && t.kind !== "drone" && dist(t.x, t.y, me.x, me.y) <= me.attackRange + t.radius + 0.5) cmd = { type: "cast", program: k.id };
      }
    } else if (k.use === "escape") {
      if (b.mode === "home" && !me.inBase && !me.rooted && nearestEnemy(b, view, 8)) cmd = { type: "cast", program: k.id, x: b.spawn.x, y: b.spawn.y };
    }
    if (cmd) {
      b.castTick = view.tick;
      return cmd;
    }
  }
  return null;
}

/** Puts a cast into the commands of a window: it takes the place of an attack command, which shares its slot. */
export function withCast(commands: Command[], cast: Command | null): Command[] {
  if (cast === null) return commands;
  const out: Command[] = [];
  for (const c of commands) if (c.type !== "attack" && c.type !== "cast" && c.type !== "cancel") out.push(c);
  out.push(cast);
  return out;
}
