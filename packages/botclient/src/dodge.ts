// Dodging. The bot steps out of everything it can see coming and that geometry lets it leave: travelling shots,
// areas that are being wound up, telegraphed ground hits, and hostile zones. It reads only its own view: shots
// are entities with a velocity, wind-ups are part of the caster with their aim point, and what a Program does is
// in the caster's public build.
//
// This is the reference opponent of the price function: P(E) prices a delivery by the share of it that such a
// player cannot leave in time (docs/architecture.md, section 6).
import type { Command, MapData, PlayerView, ProgramDef } from "@cyberlane/sim";
import { analyse } from "./analyse.ts";
import type { Brain } from "./brain.ts";

/** Metres the bot wants between its edge and the edge of a threat. */
const MARGIN = 0.35;

interface Threat {
  /** Seconds until it lands; the most urgent one is answered. */
  eta: number;
  /** Where to go to be safe. */
  x: number;
  y: number;
}

interface Node {
  block: string;
  [key: string]: unknown;
}

function walkable(map: MapData, x: number, y: number, clearance: number): boolean {
  for (const s of map.walkable) {
    let dx: number;
    let dy: number;
    if (s.shape === "disc") {
      dx = x - s.x;
      dy = y - s.y;
    } else {
      const vx = s.bx - s.ax;
      const vy = s.by - s.ay;
      const len2 = vx * vx + vy * vy;
      let t = len2 > 0 ? ((x - s.ax) * vx + (y - s.ay) * vy) / len2 : 0;
      t = Math.max(0, Math.min(1, t));
      dx = x - (s.ax + vx * t);
      dy = y - (s.ay + vy * t);
    }
    const r = s.r - clearance;
    if (r > 0 && dx * dx + dy * dy <= r * r) return true;
  }
  return false;
}

/**
 * A corridor from (ox, oy) along the unit vector (ux, uy), `length` long and `half` wide to each side. If the
 * bot stands in it, the way out is sideways, on the side it is already on, or the other one if that is a wall.
 */
function corridor(b: Brain, view: PlayerView, ox: number, oy: number, ux: number, uy: number, length: number, half: number, eta: number): Threat | null {
  const me = view.self;
  const rx = me.x - ox;
  const ry = me.y - oy;
  const along = rx * ux + ry * uy;
  const across = rx * -uy + ry * ux;
  const reach = half + me.radius + MARGIN;
  if (along < -me.radius - MARGIN || along > length + me.radius + MARGIN || Math.abs(across) >= reach) return null;
  const side = across >= 0 ? 1 : -1;
  for (const s of [side, -side]) {
    const need = s === side ? reach - Math.abs(across) : reach + Math.abs(across);
    const x = me.x + -uy * s * (need + 0.3);
    const y = me.y + ux * s * (need + 0.3);
    if (walkable(b.init.map, x, y, me.radius)) return { eta, x, y };
  }
  return null;
}

/** A circle at (cx, cy). If the bot stands in it, the way out is straight away from the centre. */
function circle(b: Brain, view: PlayerView, cx: number, cy: number, radius: number, eta: number): Threat | null {
  const me = view.self;
  const dx = me.x - cx;
  const dy = me.y - cy;
  const d = Math.sqrt(dx * dx + dy * dy);
  const reach = radius + me.radius + MARGIN;
  if (d >= reach) return null;
  // From the exact centre every direction is as good; toward the own spawn is the safe one.
  let ux = d > 1e-6 ? dx / d : b.spawn.x - me.x;
  let uy = d > 1e-6 ? dy / d : b.spawn.y - me.y;
  const len = Math.sqrt(ux * ux + uy * uy);
  if (len < 1e-6) return null;
  ux /= len;
  uy /= len;
  const need = reach - d + 0.3;
  // Straight out, or along the best of a few directions if a wall is there.
  const tries: [number, number][] = [
    [ux, uy],
    [-uy, ux],
    [uy, -ux],
    [-ux, -uy],
  ];
  for (const [tx, ty] of tries) {
    const out = tx === ux && ty === uy ? need : reach + d + 0.3;
    const x = me.x + tx * out;
    const y = me.y + ty * out;
    if (walkable(b.init.map, x, y, me.radius)) return { eta, x, y };
  }
  return null;
}

/** Sine of an angle between 0 and 180 degrees (Bhaskara's approximation, good to 0.2 %; no engine trigonometry). */
function sine(deg: number): number {
  const p = deg * (180 - deg);
  return (4 * p) / (40500 - p);
}

function num(n: Node, key: string, fallback: number): number {
  const v = n[key];
  return typeof v === "number" ? v : fallback;
}

/** The deliveries a cast sets off at once: the children of its activation (delays one level down included). */
function castLevel(def: ProgramDef): { node: Node; delay: number }[] {
  const out: { node: Node; delay: number }[] = [];
  const root = def.root as Node;
  const visit = (list: unknown, delay: number): void => {
    if (!Array.isArray(list)) return;
    for (const raw of list as Node[]) {
      if (raw.block === "del.delay") visit(raw.then, delay + num(raw, "seconds", 0));
      else out.push({ node: raw, delay });
    }
  };
  visit(root.do, 0);
  return out;
}

function hostile(n: Node): boolean {
  return n.side !== "ally";
}

/** Share of the bot's current Integrity that a zone has to threaten before the bot gives up its place for it. */
const ZONE_WORTH = 0.1;
/** The same for a shot or a wind-up, which one step aside answers: much less is enough. */
const SHOT_WORTH = 0.03;

/**
 * Whether a zone is worth walking out of: it holds or stuns, or the damage of staying through its next pulses is
 * a tenth of what the bot has left. What the zone does is read from its owner's public build; a zone whose
 * owner is not in sight is left, because nothing is known about it.
 */
function worthLeaving(b: Brain, view: PlayerView, sourceId: number | null, program: string | null, block: string, share = ZONE_WORTH): boolean {
  if (sourceId === null || program === null) return true;
  const owner = view.entities.find((e) => e.id === sourceId);
  const info = owner ? view.players.find((p) => p.seat === owner.seat) : undefined;
  const def = info?.build.programs.find((p) => p.id === program);
  if (!info || !def) return true;
  let levels = 0;
  for (const id of Object.keys(info.build.augments)) levels += info.build.augments[id];
  const key = `${info.seat}:${program}:${levels}:${block}`;
  let known = b.zoneThreat[key];
  if (known === undefined) {
    const compiled = b.preview.validate(def).program;
    if (!compiled) return true;
    const aug = b.init.balance.augments;
    const lv = (id: string): number => (info.build.augments[id] ?? 0) * (aug[id]?.perLevel ?? 0);
    const play = analyse(compiled, { weaponPower: b.init.balance.operative.attack.damage + lv("weapon"), compute: lv("compute"), maxIntegrity: b.init.balance.operative.integrity + lv("integrity") });
    // The zone or the shot is the Program's block of that kind: what it cannot touch, it does not threaten.
    const carriers = compiled.nodes.filter((n) => n.block === block && n.p.side !== "ally");
    let operatives = carriers.length === 0 || carriers.some((n) => touchesOperatives(n.p as Node));
    if (operatives && block === "del.circle") {
      // An announced ground hit that only places a zone threatens whom the zone touches.
      const zones = compiled.nodes.filter((n) => n.block === "wld.zone" && n.p.side !== "ally");
      const direct = carriers.some((n) => touchesOperatives(n.p as Node) && (n.kids.effects ?? []).length > 0);
      if (!direct && zones.length > 0) operatives = zones.some((n) => touchesOperatives(n.p as Node));
    }
    known = { damage: play.damage, holds: play.stun > 0 || play.root > 0, operatives };
    b.zoneThreat[key] = known;
  }
  // A zone or a shot that does not touch Operatives (a wave clear, say) is no threat to this one.
  if (!known.operatives) return false;
  if (b.dodgeAll) return true;
  return known.holds || known.damage >= share * view.self.integrity;
}

/** True if a delivery's classes include Operatives (a definition from a view has its defaults filled in). */
function touchesOperatives(n: Node): boolean {
  const a = n.affects;
  return !Array.isArray(a) || (a as unknown[]).indexOf("operative") >= 0;
}

/**
 * The move that takes the bot out of the most urgent threat it stands in, or null if it stands in none (or in
 * one it cannot leave).
 */
export function dodgeCommand(b: Brain, view: PlayerView): Command | null {
  const me = view.self;
  if (!me.alive || me.disabled || me.rooted || me.casting !== null) return null;
  const hz = b.init.tickRate;
  const threats: Threat[] = [];
  const add = (t: Threat | null): void => {
    if (t) threats.push(t);
  };
  // Shots in flight.
  for (const e of view.entities) {
    if (e.kind !== "projectile" || e.subtype !== "program" || e.team === b.init.team) continue;
    if (!worthLeaving(b, view, e.sourceId, e.program, "del.line", SHOT_WORTH)) continue;
    const speed = Math.sqrt(e.vx * e.vx + e.vy * e.vy);
    if (speed < 1e-6) continue;
    const ux = e.vx / speed;
    const uy = e.vy / speed;
    const along = (me.x - e.x) * ux + (me.y - e.y) * uy;
    add(corridor(b, view, e.x, e.y, ux, uy, e.rangeLeft, e.radius, Math.max(0, along) / speed));
  }
  // Ground hits that are announced, and zones that are there.
  for (const z of view.zones) {
    if (z.team === b.init.team || z.kind === "trap") continue;
    // A zone that is already there is left only if staying costs more than leaving: a bot that walks out of
    // every weak zone can be kept from its lane for a few points of damage (the league's search found exactly
    // that). Telegraphs are single hits and cost one step, so they are always left.
    if (!worthLeaving(b, view, z.sourceId, z.program, z.kind === "telegraph" ? "del.circle" : "wld.zone")) continue;
    add(circle(b, view, z.x, z.y, z.radius, z.kind === "telegraph" ? (z.ticksLeft ?? 0) / hz : 0));
  }
  // Wind-ups of enemies in sight: what will come is in their public build.
  for (const e of view.entities) {
    if (e.kind !== "operative" || e.team === b.init.team || e.casting === null || e.casting.kind !== "windup") continue;
    const info = view.players.find((p) => p.seat === e.seat);
    const def = info?.build.programs.find((p) => p.id === e.casting?.program);
    if (def && !worthLeaving(b, view, e.id, def.id, "", SHOT_WORTH)) continue;
    if (!def) continue;
    const left = e.casting.ticksLeft / hz;
    const ax = e.casting.x;
    const ay = e.casting.y;
    for (const { node, delay } of castLevel(def)) {
      if (!hostile(node) || !touchesOperatives(node)) continue;
      const eta = left + delay;
      if (node.block === "del.nova") {
        add(circle(b, view, e.x, e.y, num(node, "radius", 0), eta));
        continue;
      }
      if (ax === null || ay === null) continue;
      const dx = ax - e.x;
      const dy = ay - e.y;
      const d = Math.sqrt(dx * dx + dy * dy);
      if (node.block === "del.circle") {
        const range = num(node, "range", 0);
        const f = d > range && d > 1e-6 ? range / d : 1;
        add(circle(b, view, e.x + dx * f, e.y + dy * f, num(node, "radius", 0), eta + num(node, "delay", 0)));
        continue;
      }
      if (d < 1e-6) continue;
      const ux = dx / d;
      const uy = dy / d;
      if (node.block === "del.line") {
        const along = (me.x - e.x) * ux + (me.y - e.y) * uy;
        add(corridor(b, view, e.x, e.y, ux, uy, num(node, "range", 0), num(node, "width", 0) / 2, eta + Math.max(0, along) / num(node, "speed", 20)));
      } else if (node.block === "del.line_area") {
        add(corridor(b, view, e.x, e.y, ux, uy, num(node, "range", 0), num(node, "width", 0) / 2, eta));
      } else if (node.block === "del.cone") {
        // Leaving a cone sideways means leaving the strip as wide as the cone is at the bot's distance.
        const range = num(node, "range", 0);
        const along = (me.x - e.x) * ux + (me.y - e.y) * uy;
        if (along > 0 && along <= range + me.radius) {
          const across = Math.abs((me.x - e.x) * -uy + (me.y - e.y) * ux);
          const half = num(node, "angle", 60) / 2;
          // Half-width of the cone at the bot's distance: along x tan(half angle).
          const tan = half >= 85 ? 12 : sine(half) / sine(90 - half);
          if (across <= along * tan + me.radius) add(corridor(b, view, e.x, e.y, ux, uy, range, along * tan, eta));
        }
      }
    }
  }
  if (threats.length === 0) return null;
  let best = threats[0];
  for (const t of threats) if (t.eta < best.eta) best = t;
  return { type: "move", x: best.x, y: best.y };
}
