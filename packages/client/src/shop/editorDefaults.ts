import { type ParamSpec, type ProgramDef } from "@cyberlane/sim";
import { clone, isFiniteNumber, isNode, isObject, type Blocks, type PlainNode } from "./editorPrimitives.ts";
import { AMOUNT_PARTS, amountCap, amountParts, amountValue } from "./editorAmounts.ts";
import { clampNumber, sensibleNumber } from "./editorNumbers.ts";
import { parsePath } from "./editorPaths.ts";

const KEY_PATTERN = /^[a-z0-9_]{1,24}$/;

/** Mirrors the compiler's domain check (validate.ts, readParam). */
export function validParam(ps: ParamSpec, v: unknown): boolean {
  switch (ps.kind) {
    case "number":
      return isFiniteNumber(v) && v >= ps.min && v <= ps.max && (!ps.integer || Math.floor(v) === v);
    case "enum":
      return typeof v === "string" && ps.values.indexOf(v) >= 0;
    case "bool":
      return typeof v === "boolean";
    case "key":
      return typeof v === "string" && KEY_PATTERN.test(v);
    case "set": {
      if (!Array.isArray(v) || v.length === 0) return false;
      const seen: string[] = [];
      for (const x of v) {
        if (typeof x !== "string" || ps.values.indexOf(x) < 0 || seen.indexOf(x) >= 0) return false;
        seen.push(x);
      }
      return true;
    }
    case "amount": {
      if (isFiniteNumber(v)) return v >= 0 && v <= ps.max;
      if (!isObject(v)) return false;
      for (const key of Object.keys(v)) {
        const x = v[key];
        const part = AMOUNT_PARTS.find((p) => p.key === key);
        if (!part || !isFiniteNumber(x) || x < 0 || x > amountCap(key)) return false;
      }
      return true;
    }
  }
}

/** A legal value for `ps` made from `v`: `v` itself if it is legal, a repaired copy (clamped, filtered), or undefined. */
export function fitParam(ps: ParamSpec, v: unknown): unknown {
  if (validParam(ps, v)) return clone(v);
  switch (ps.kind) {
    case "number":
      return isFiniteNumber(v) ? clampNumber(ps, v) : undefined;
    case "set": {
      if (!Array.isArray(v)) return undefined;
      const out = ps.values.filter((x) => v.indexOf(x) >= 0);
      return out.length > 0 ? out : undefined;
    }
    case "amount": {
      if (!isFiniteNumber(v) && !isObject(v)) return undefined;
      const parts = amountParts(v);
      for (const p of AMOUNT_PARTS) parts[p.key] = Math.min(parts[p.key], amountCap(p.key));
      return amountValue(parts);
    }
    default:
      return undefined;
  }
}

/** True if the compiler fills the parameter in when it is left out. */
export function hasDefault(ps: ParamSpec): boolean {
  if (ps.kind === "bool") return true;
  if (ps.kind === "number") return ps.def !== undefined || ps.optional === true;
  return ps.def !== undefined;
}

/**
 * Starting values of new blocks where the spec has no default or where the default alone would do nothing
 * (a damage block with 0 damage). Everything else starts at the spec's default or at sensibleNumber.
 */
const START: Record<string, unknown> = {
  "rch.time.seconds": 8,
  "act.channel.seconds": 2,
  "act.recast.window": 3,
  "del.line.range": 12,
  "del.line.width": 1.2,
  "del.line.speed": 25,
  "del.target_enemy.range": 8,
  "del.target_ally.range": 8,
  "del.line_area.range": 8,
  "del.line_area.width": 2,
  "del.cone.range": 6,
  "del.cone.angle": 60,
  "del.circle.range": 10,
  "del.circle.radius": 2.5,
  "del.nova.radius": 4,
  "del.delay.seconds": 1,
  "dmg.direct.amount": 60,
  "dmg.dot.amount": 20,
  "dmg.dot.seconds": 3,
  "dmg.execute.threshold": 0.1,
  "def.heal.amount": 80,
  "def.shield.amount": 80,
  "def.shield.seconds": 3,
  "cc.slow.pct": 0.3,
  "cc.slow.seconds": 1.5,
  "cc.stun.seconds": 1,
  "cc.root.seconds": 1,
  "cc.silence.seconds": 1.5,
  "cc.airborne.seconds": 0.75,
  "cc.knockback.distance": 3,
  "cc.pull.distance": 5,
  "st.buff.amount": 20,
  "st.debuff.amount": 20,
  "st.vulnerable.pct": 0.2,
  "st.vulnerable.seconds": 4,
  "vis.reveal.seconds": 3,
  "mob.dash.distance": 6,
  "mob.blink.distance": 5,
  "mob.leap.distance": 6,
  "mob.haste.pct": 0.3,
  "trg.periodic.seconds": 5,
  "stk.stack.key": "mark",
  "cd.reduce.fill": 0.25,
  "cnd.hp.below": 0.3,
  "cnd.time_in_state.seconds": 3,
  "wld.zone.radius": 3,
  "wld.trap.radius": 1.5,
  "rch.damage_taken.amount": 300,
  "rch.distance.metres": 100,
  "rch.still.seconds": 3,
  "rch.cover.seconds": 3,
};

/** Where a new block is put: what the place gives it (a unit or none), and how often it runs per cast. */
export interface PlaceContext {
  /** The children run with a unit as target (inside a delivery or a trigger). */
  hasUnit: boolean;
  /** The children run at the moment of the cast, with its aim (not below a delivery). */
  atCast: boolean;
  /** Times the place runs per cast: the pulses of a zone or a channel, the runs of a timer (1 otherwise). */
  runs: number;
  /** The place reaches several units at once (an area, a zone, a global delivery). */
  area: boolean;
  /** Block ids from the root down to the parent, and the slot the new block goes into. */
  chain: string[];
  slot: string;
}

/** Damage of one hit on one target that a new damage block starts with. */
const SINGLE_HIT_DAMAGE = 60;
const AREA_BLOCKS = new Set(["del.nova", "del.cone", "del.circle", "del.line_area", "del.global", "wld.zone"]);

/**
 * The value a new block starts with where the place matters: damage below a zone, a channel's ticks or a repeating
 * timer is split over the runs (60 per cast in all), so that a zone does not deal sixty on every pulse; an area
 * starts a little lower than a single target; conditions and stacks look at "the unit hit" only where there is
 * one, else at the owner; a slow below a zone lasts a little longer than one pulse.
 */
function placedStart(blockId: string, name: string, ctx: PlaceContext): unknown {
  const key = `${blockId}.${name}`;
  if (key === "dmg.direct.amount") {
    const base = ctx.area ? 45 : SINGLE_HIT_DAMAGE;
    return Math.max(5, Math.round(base / Math.max(1, ctx.runs)));
  }
  if (key === "cnd.hp.who" || key === "stk.stack.on") return ctx.hasUnit ? "target" : "self";
  return undefined;
}

/**
 * What the place at `parentPath`, slot `slot`, gives a new block (mirrors the compiler's walk, validate.ts): a unit,
 * the aim of the cast, and how often it runs per cast.
 */
export function placeContext(def: ProgramDef, parentPath: string, slot: string, blocks: Blocks): PlaceContext {
  const steps = parsePath(parentPath) ?? [];
  let node: unknown = isObject(def) ? def.root : undefined;
  let hasUnit = false;
  let atCast = true;
  let runs = 1;
  let area = false;
  const chain: string[] = [];
  const enter = (n: PlainNode, s: string): void => {
    const spec = blocks[n.block];
    chain.push(n.block);
    if (!spec || !spec.slots[s]) return;
    const ss = spec.slots[s];
    hasUnit = ss.target === "unit" ? true : ss.target === "none" ? false : hasUnit;
    const cat = spec.category;
    atCast = atCast && ss.target !== "unit" && (cat === "root" || cat === "recast" || cat === "stage" || cat === "condition" || spec.keepsAim === true);
    if (AREA_BLOCKS.has(n.block)) area = true;
    const num = (k: string, d: number): number => (typeof n[k] === "number" ? (n[k] as number) : ((spec.params[k] as { def?: number } | undefined)?.def ?? d));
    if (n.block === "wld.zone" && s === "effects") runs *= Math.max(1, Math.ceil(num("seconds", 3) / num("interval", 0.5)));
    if (n.block === "act.channel" && s === "onTick") runs *= Math.max(1, Math.floor(num("seconds", 2) / num("interval", 1)));
    if (n.block === "del.delay" && s === "then") runs *= Math.max(1, num("repeat", 1));
  };
  for (const st of steps) {
    if (!isNode(node)) break;
    enter(node, st.slot);
    const v = node[st.slot];
    node = st.index === null ? v : Array.isArray(v) ? v[st.index] : undefined;
  }
  if (isNode(node)) enter(node, slot);
  return { hasUnit, atCast, runs, area, chain, slot };
}

/** Value a new block starts with for one parameter, or undefined to leave it out (an optional number). */
export function startValue(blockId: string, name: string, ps: ParamSpec, ctx?: PlaceContext): unknown {
  if (ctx) {
    const placed = placedStart(blockId, name, ctx);
    if (placed !== undefined) {
      const v = fitParam(ps, placed);
      if (v !== undefined) return v;
    }
  }
  const start = START[`${blockId}.${name}`];
  if (start !== undefined) {
    const v = fitParam(ps, start);
    if (v !== undefined) return v;
  }
  switch (ps.kind) {
    case "number":
      if (ps.def !== undefined) return ps.def;
      return ps.optional ? undefined : sensibleNumber(ps);
    case "enum":
      return ps.def ?? ps.values[0];
    case "bool":
      return ps.def;
    case "key":
      return ps.def ?? "mark";
    case "set":
      return ps.def ? ps.def.slice() : [ps.values[0]];
    case "amount":
      return ps.def ?? sensibleNumber({ min: 0, max: ps.max });
  }
}

/** Value the editor shows for a parameter that is not in the definition (what the compiler would use). */
export function shownDefault(blockId: string, name: string, ps: ParamSpec): unknown {
  switch (ps.kind) {
    case "number":
      return ps.def !== undefined ? ps.def : startValue(blockId, name, { ...ps, optional: false });
    case "amount":
      return ps.def ?? 0;
    case "bool":
      return ps.def;
    default:
      return ps.def !== undefined ? clone(ps.def) : undefined;
  }
}
