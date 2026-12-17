// Which block a Program's icon stands for, and which tile and tint show it. The focus is the block that carries
// most of the Program's price: the most expensive effect or action, else its delivery, else the root. The tile
// for the focus comes from content/program-icons.json, which can pick a different tile by context (the delivery
// that carries the block, its hit rule, a parameter). Pure functions of the compiled Program and, optionally, its
// price breakdown; no DOM, so the same code runs in the browser, in tests and in tools.
import type { CNode, CompiledProgram, DamageType, ProgramPrice } from "@cyberlane/sim";
import data from "../../../../content/program-icons.json" with { type: "json" };

export type IconSet = "attack" | "control" | "utility";

type ParamValue = string | number | boolean;
/** A value, a list of allowed values, or a numeric range (both ends included). */
export type ParamTest = ParamValue | ParamValue[] | { min?: number; max?: number };

/** One context rule of the icon mapping; every condition that is given must hold. See the JSON file's comment. */
export interface IconRule {
  tile: string;
  via?: string[];
  viaParams?: Record<string, ParamTest>;
  viaAtCast?: boolean;
  hit?: string[];
  within?: string[];
  contains?: string[];
  params?: Record<string, ParamTest>;
  atCast?: boolean;
  rootParams?: Record<string, ParamTest>;
}

export interface BlockIcon {
  tile: string;
  rules?: IconRule[];
}

export interface ProgramIconData {
  sets: Record<IconSet, string[]>;
  /** Accent colour the tiles are drawn in. */
  base: string;
  tints: Partial<Record<DamageType | "neutral", string>>;
  fallback: string;
  /** Ancestors skipped when looking for the block that carries a node (timers, conditions, recast stages). */
  transparent: string[];
  overrides: IconRule[];
  blocks: Record<string, BlockIcon>;
}

export const PROGRAM_ICONS: ProgramIconData = data as unknown as ProgramIconData;
export const ICON_SETS: IconSet[] = ["attack", "control", "utility"];
/** Block categories that can be the focus of a Program; every block of these needs an entry in the mapping. */
export const FOCUS_CATEGORIES: string[] = ["effect", "action", "delivery", "root"];

export interface TileRef {
  set: IconSet;
  tile: number;
}

export interface ProgramIcon extends TileRef {
  focus: CNode;
  damageType: DamageType | null;
}

/** "attack/02" -> { set: "attack", tile: 2 }. Throws on anything that does not name one of the 48 tiles. */
export function parseTile(ref: string): TileRef {
  const m = /^(attack|control|utility)\/(\d\d)$/.exec(ref);
  const tile = m ? Number(m[2]) : 0;
  if (!m || tile < 1 || tile > 16) throw new Error(`program icons: "${ref}" is not a tile (expected attack, control or utility and 01 to 16)`);
  return { set: m[1] as IconSet, tile };
}

// ---- the tree ---------------------------------------------------------------------------------------------------

/** Ancestors of a node, nearest first, the root last. */
export function ancestorsOf(prog: CompiledProgram, n: CNode): CNode[] {
  const out: CNode[] = [];
  for (let p = n.parent; p >= 0; p = prog.nodes[p].parent) out.push(prog.nodes[p]);
  return out;
}

/** Every node below `n`, in tree order. */
export function descendantsOf(prog: CompiledProgram, n: CNode): CNode[] {
  const out: CNode[] = [];
  const visit = (k: number): void => {
    const c = prog.nodes[k];
    out.push(c);
    for (const slot of Object.keys(c.kids)) for (const g of c.kids[slot]) visit(g);
  };
  for (const slot of Object.keys(n.kids)) for (const k of n.kids[slot]) visit(k);
  return out;
}

/** The nearest ancestor that is not a timer, condition or recast stage: the delivery, trigger or root carrying `n`. */
export function carrierOf(prog: CompiledProgram, n: CNode): CNode | null {
  for (const a of ancestorsOf(prog, n)) if (PROGRAM_ICONS.transparent.indexOf(a.block) < 0) return a;
  return null;
}

/** Hit rule of a line delivery ("hit.first" when it has none), or undefined for blocks without a hit rule. */
function hitRuleOf(prog: CompiledProgram, n: CNode): string | undefined {
  if (!n.spec.slots.hit) return undefined;
  const k = n.kids.hit ?? [];
  return k.length > 0 ? prog.nodes[k[0]].block : "hit.first";
}

/** True if a damage block hurts the owner by choice (inside del.self): a drawback, not damage the Program deals. */
export function selfInflicted(prog: CompiledProgram, n: CNode): boolean {
  for (const a of ancestorsOf(prog, n)) {
    if (a.spec.category !== "delivery" || a.block === "del.delay") continue;
    return a.block === "del.self";
  }
  return false;
}

// ---- focus ------------------------------------------------------------------------------------------------------

/** Credits of a Program's breakdown summed by tree path (a block can have several lines: value, waves, synergies). */
export function creditsByPath(price?: ProgramPrice): Record<string, number> {
  const out: Record<string, number> = {};
  if (!price) return out;
  for (const l of price.lines) out[l.path] = (out[l.path] ?? 0) + l.credits;
  return out;
}

/**
 * The block a Program is about: the most expensive effect or action (credits of all breakdown lines at its path;
 * ties go to the first in tree order). Without a priced effect (no price given, or nothing above zero), the first
 * delivery in tree order, where del.self and del.delay count only if there is no other; otherwise the root.
 */
export function programFocus(prog: CompiledProgram, price?: ProgramPrice): CNode {
  const credits = creditsByPath(price);
  let best: CNode | null = null;
  let most = 0;
  for (const n of prog.nodes) {
    const cat = n.spec.category;
    if (cat !== "effect" && cat !== "action") continue;
    const c = credits[n.path] ?? 0;
    if (c > most) {
      best = n;
      most = c;
    }
  }
  if (best) return best;
  let timer: CNode | null = null;
  let self: CNode | null = null;
  for (const n of prog.nodes) {
    if (n.spec.category !== "delivery") continue;
    if (n.block === "del.self") self = self ?? n;
    else if (n.block === "del.delay") timer = timer ?? n;
    else return n;
  }
  return timer ?? self ?? prog.nodes[0];
}

function damageTypeOf(n: CNode): DamageType {
  const t = n.p.type;
  // dmg.execute has no type parameter: it is dealt as Override damage (see its block note).
  return t === "kinetic" || t === "tech" || t === "override" ? t : "override";
}

/**
 * The damage type of a Program: the type of its most expensive damage block, else of its first damage block in
 * tree order; null if it deals no damage. Damage the owner deals to itself (inside del.self) does not count.
 */
export function programDamageType(prog: CompiledProgram, price?: ProgramPrice): DamageType | null {
  const credits = creditsByPath(price);
  let first: CNode | null = null;
  let best: CNode | null = null;
  let most = 0;
  for (const n of prog.nodes) {
    if (!n.block.startsWith("dmg.") || selfInflicted(prog, n)) continue;
    first = first ?? n;
    const c = credits[n.path] ?? 0;
    if (c > most) {
      best = n;
      most = c;
    }
  }
  const pick = best ?? first;
  return pick ? damageTypeOf(pick) : null;
}

// ---- mapping ----------------------------------------------------------------------------------------------------

function testParam(v: unknown, t: ParamTest): boolean {
  if (Array.isArray(t)) return t.indexOf(v as ParamValue) >= 0;
  if (typeof t === "object" && t !== null) {
    if (typeof v !== "number") return false;
    return (t.min === undefined || v >= t.min) && (t.max === undefined || v <= t.max);
  }
  return v === t;
}

function paramsMatch(p: Record<string, unknown>, tests: Record<string, ParamTest>): boolean {
  for (const key of Object.keys(tests)) if (!testParam(p[key], tests[key])) return false;
  return true;
}

function ruleMatches(prog: CompiledProgram, n: CNode, r: IconRule): boolean {
  if (r.params && !paramsMatch(n.p, r.params)) return false;
  if (r.atCast !== undefined && n.atCast !== r.atCast) return false;
  if (r.rootParams && !paramsMatch(prog.nodes[0].p, r.rootParams)) return false;
  if (r.within) {
    const ids = r.within;
    if (!ancestorsOf(prog, n).some((a) => ids.indexOf(a.block) >= 0)) return false;
  }
  if (r.contains) {
    const ids = r.contains;
    if (!descendantsOf(prog, n).some((d) => ids.indexOf(d.block) >= 0)) return false;
  }
  const via = carrierOf(prog, n);
  if (r.via && (!via || r.via.indexOf(via.block) < 0)) return false;
  if (r.viaParams && (!via || !paramsMatch(via.p, r.viaParams))) return false;
  if (r.viaAtCast !== undefined && (!via || via.atCast !== r.viaAtCast)) return false;
  if (r.hit) {
    const h = hitRuleOf(prog, n) ?? (via ? hitRuleOf(prog, via) : undefined);
    if (h === undefined || r.hit.indexOf(h) < 0) return false;
  }
  return true;
}

/** The tile for one node of a Program: overrides, then the block's rules, then its default, then the fallback. */
export function iconTile(prog: CompiledProgram, n: CNode): TileRef {
  const entry = PROGRAM_ICONS.blocks[n.block];
  if (!entry) return parseTile(PROGRAM_ICONS.fallback);
  for (const r of PROGRAM_ICONS.overrides) if (ruleMatches(prog, n, r)) return parseTile(r.tile);
  for (const r of entry.rules ?? []) if (ruleMatches(prog, n, r)) return parseTile(r.tile);
  return parseTile(entry.tile);
}

/** Icon of a Program: the tile of its focus block and the damage type that tints it. */
export function programIcon(prog: CompiledProgram, price?: ProgramPrice): ProgramIcon {
  const focus = programFocus(prog, price);
  const t = iconTile(prog, focus);
  return { set: t.set, tile: t.tile, focus, damageType: programDamageType(prog, price) };
}

/** Tint colour for a damage type ("neutral" for Programs without damage), or null if the mapping gives none. */
export function tintColour(damageType: DamageType | null): string | null {
  return PROGRAM_ICONS.tints[damageType ?? "neutral"] ?? null;
}
