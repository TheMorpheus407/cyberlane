// Validation and compilation of Program definitions. `compileProgram` turns untrusted JSON into a compiled
// Program or a list of reasons why it cannot be executed; `checkBuild` adds the checks that need the whole build
// (unique ids, trigger cycles without a finite repetition count). Nothing is accepted that the runtime could not
// run to its end.
import type { ProgramSettings } from "../content/data.ts";
import { createHasher } from "../math/hash.ts";
import {
  AMOUNT_KEYS,
  AMOUNT_KEY_SET,
  BODY_SCALE_KEYS,
  BODY_SCALE_KEY_SET,
  MAX_BUILD_SCALE_PARTS,
  MAX_PARAM_SCALE_PARTS,
  amountPartMax,
  countProgramScaleParts,
  emptyAmount,
  isScalableNumberParam,
  scaleCoeffMax,
} from "./scaling.ts";
import type { AimKind, Amount, BlockSpec, BodyScaleKey, CNode, CastAim, Category, CompiledProgram, NodeScaleMap, ParamSpec, ProgramDef, RuntimeCost, SlotSpec } from "./types.ts";

export interface CompileResult {
  ok: boolean;
  /** Reasons for rejection, each naming the place in the tree. Empty if ok. */
  errors: string[];
  program: CompiledProgram | null;
}

const ID_PATTERN = /^[a-z0-9][a-z0-9_-]{0,31}$/;
const KEY_PATTERN = /^[a-z0-9_]{1,24}$/;
/** Maximum block-tree nesting depth (always well within protocol MAX_DEFINITION_DEPTH = 32). */
const MAX_TREE_DEPTH = 12;

interface SpecKeys {
  params: string[];
  slots: string[];
}
const specKeyCache = new WeakMap<BlockSpec, SpecKeys>();
function keysOfSpec(spec: BlockSpec): SpecKeys {
  let hit = specKeyCache.get(spec);
  if (!hit) {
    hit = { params: Object.keys(spec.params), slots: Object.keys(spec.slots) };
    specKeyCache.set(spec, hit);
  }
  return hit;
}

function deepFreeze<T>(v: T): T {
  if (typeof v === "object" && v !== null && !Object.isFrozen(v)) {
    for (const key of Object.keys(v)) deepFreeze((v as Record<string, unknown>)[key]);
    Object.freeze(v);
  }
  return v;
}

function isObject(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isFiniteNumber(v: unknown): v is number {
  return typeof v === "number" && v === v && v !== Infinity && v !== -Infinity;
}

function describeDomain(s: ParamSpec): string {
  switch (s.kind) {
    case "number":
      return `${s.integer ? "a whole number" : "a number"} between ${s.min} and ${s.max}${s.unit ? " " + s.unit : ""}`;
    case "enum":
      return `one of ${s.values.join(", ")}`;
    case "bool":
      return "true or false";
    case "key":
      return "a short name of lower-case letters, digits and underscores (at most 24)";
    case "set":
      return `a list with one or more of ${s.values.join(", ")}`;
    case "amount":
      return `a number up to ${s.max}, or an object with any of ${AMOUNT_KEYS.join(", ")}`;
  }
}

function show(v: unknown): string {
  const text = JSON.stringify(v);
  if (text === undefined) return String(v);
  return text.length > 60 ? text.slice(0, 57) + "..." : text;
}

/** Checks one parameter value against its domain. Returns the normalised value, or undefined if it is illegal. */
function readParam(s: ParamSpec, v: unknown): unknown {
  switch (s.kind) {
    case "number":
      if (!isFiniteNumber(v) || v < s.min || v > s.max) return undefined;
      if (s.integer && Math.floor(v) !== v) return undefined;
      return v;
    case "enum":
      return typeof v === "string" && s.values.indexOf(v) >= 0 ? v : undefined;
    case "bool":
      return typeof v === "boolean" ? v : undefined;
    case "key":
      return typeof v === "string" && KEY_PATTERN.test(v) ? v : undefined;
    case "set": {
      if (!Array.isArray(v) || v.length === 0) return undefined;
      const out: string[] = [];
      for (const item of v) {
        if (typeof item !== "string" || s.values.indexOf(item) < 0 || out.indexOf(item) >= 0) return undefined;
        out.push(item);
      }
      // Stored in the order of the spec, so that two spellings of the same set compile to the same Program.
      return s.values.filter((x) => out.indexOf(x) >= 0);
    }
    case "amount": {
      const a = emptyAmount();
      if (isFiniteNumber(v)) {
        if (v < 0 || v > amountPartMax("flat")) return undefined;
        a.flat = v;
        return a;
      }
      if (!isObject(v)) return undefined;
      let bodyParts = 0;
      for (const key in v) {
        if (!Object.prototype.hasOwnProperty.call(v, key)) continue;
        const x = v[key];
        if (!AMOUNT_KEY_SET.has(key) || !isFiniteNumber(x) || x < 0) return undefined;
        const cap = amountPartMax(key as keyof Amount);
        if (x > cap) return undefined;
        if (x > 0 && BODY_SCALE_KEY_SET.has(key)) bodyParts++;
        (a as unknown as Record<string, number>)[key] = x;
      }
      if (bodyParts > MAX_PARAM_SCALE_PARTS) return undefined;
      return a;
    }
  }
}

function defaultOf(s: ParamSpec): unknown {
  if (s.kind === "amount") return s.def === undefined ? undefined : readParam(s, s.def);
  if (s.kind === "set") return s.def === undefined ? undefined : s.def.slice();
  return s.def;
}

interface Walk {
  blocks: Record<string, BlockSpec>;
  nodes: CNode[];
  errors: string[];
  limit: number;
}

function walk(
  w: Walk,
  raw: unknown,
  parent: number,
  slotLabel: string,
  path: string,
  accepts: Category[],
  hasUnit: boolean,
  chain: string[],
  atCast: boolean,
): number {
  if (!isObject(raw) || typeof raw.block !== "string") {
    w.errors.push(`${path}: expected a block, that is an object with a "block" id, got ${show(raw)}`);
    return -1;
  }
  const spec = w.blocks[raw.block];
  if (!spec) {
    w.errors.push(`${path}: unknown block "${raw.block}"`);
    return -1;
  }
  const where = (): string => `${path} (${spec.id})`;
  if (accepts.indexOf(spec.category) < 0) {
    w.errors.push(`${where()}: a ${spec.category} block cannot stand here; this place takes ${accepts.join(" or ")} blocks`);
    return -1;
  }
  if (w.nodes.length >= w.limit) {
    if (w.nodes.length === w.limit) w.errors.push(`${where()}: the Program has more than ${w.limit} blocks, which is the server's limit per Program`);
    return -1;
  }
  if (chain.length >= MAX_TREE_DEPTH) {
    w.errors.push(`${where()}: nesting is deeper than ${MAX_TREE_DEPTH} blocks`);
    return -1;
  }
  const skeys = keysOfSpec(spec);
  const nextChain = chain.slice();
  nextChain.push(spec.id);
  const node: CNode = {
    idx: w.nodes.length,
    parent,
    slot: slotLabel,
    block: spec.id,
    spec,
    p: {},
    kids: {},
    chain: nextChain,
    path,
    hasUnit,
    atCast,
  };
  w.nodes.push(node);
  const errorsBefore = w.errors.length;
  for (const key in raw) {
    if (key === "block" || key === "scale") continue;
    if (spec.params[key] === undefined && spec.slots[key] === undefined && Object.prototype.hasOwnProperty.call(raw, key)) {
      const known = skeys.params.concat(skeys.slots);
      w.errors.push(`${where()}: unknown parameter "${key}" (this block has: ${known.length > 0 ? known.join(", ") : "none"})`);
    }
  }
  for (let pi = 0; pi < skeys.params.length; pi++) {
    const name = skeys.params[pi];
    const ps = spec.params[name];
    const rawVal = raw[name];
    if (rawVal !== undefined || Object.prototype.hasOwnProperty.call(raw, name)) {
      const value = readParam(ps, rawVal);
      if (value === undefined) w.errors.push(`${where()}: "${name}" must be ${describeDomain(ps)}, got ${show(rawVal)}`);
      else node.p[name] = value;
    } else {
      const def = defaultOf(ps);
      if (def !== undefined) node.p[name] = def;
      else if (!(ps.kind === "number" && ps.optional)) w.errors.push(`${where()}: parameter "${name}" is missing (${describeDomain(ps)})`);
    }
  }
  if (raw.scale !== undefined) {
    if (!isObject(raw.scale)) {
      w.errors.push(`${where()}: "scale" must be an object mapping parameter names to stat scaling maps`);
    } else {
      const inHeld = (path.startsWith("root.standing[") || path.startsWith("root.while[")) && node.chain.indexOf("wld.zone") < 0;
      const scales: NodeScaleMap = {};
      let anyScale = false;
      for (const paramName in raw.scale) {
        if (!Object.prototype.hasOwnProperty.call(raw.scale, paramName)) continue;
        const ps = spec.params[paramName];
        if (!ps || !isScalableNumberParam(spec.id, spec.category, paramName, ps, node.p, atCast, inHeld)) {
          w.errors.push(`${where()}: parameter "${paramName}" does not support stat scaling here`);
          continue;
        }
        const rawMap = raw.scale[paramName];
        if (!isObject(rawMap)) {
          w.errors.push(`${where()}: scale.${paramName} must be an object mapping body stat names to positive coefficients`);
          continue;
        }
        const entry: Partial<Record<BodyScaleKey, number>> = {};
        let entryCount = 0;
        for (const statKey in rawMap) {
          if (!Object.prototype.hasOwnProperty.call(rawMap, statKey)) continue;
          if (!BODY_SCALE_KEY_SET.has(statKey)) {
            w.errors.push(`${where()}: scale.${paramName}.${statKey}: unknown body stat "${statKey}"`);
            continue;
          }
          const sk = statKey as BodyScaleKey;
          const coeff = rawMap[statKey];
          const maxCoeff = scaleCoeffMax(spec.id, paramName, ps as Extract<ParamSpec, { kind: "number" }>, sk, node.p);
          if (!isFiniteNumber(coeff) || coeff < 0 || coeff > maxCoeff) {
            w.errors.push(`${where()}: scale.${paramName}.${statKey} must be a number between 0 and ${maxCoeff}, got ${show(coeff)}`);
            continue;
          }
          if (inHeld && ((spec.id === "st.buff" && node.p.stat === sk) || (spec.id === "frm.stance" && node.p.gainStat === sk))) {
            w.errors.push(`${where()}: standing buff cannot scale ${sk} from itself`);
            continue;
          }
          if (coeff > 0) {
            entry[sk] = coeff;
            entryCount++;
          }
        }
        if (entryCount > MAX_PARAM_SCALE_PARTS) {
          w.errors.push(`${where()}: scale.${paramName} may combine at most ${MAX_PARAM_SCALE_PARTS} body stats, got ${entryCount}`);
        } else if (entryCount > 0) {
          scales[paramName] = entry;
          anyScale = true;
        }
      }
      if (anyScale) node.scales = scales;
    }
  }
  if (spec.category === "effect" && spec.hostile && !hasUnit) {
    w.errors.push(`${where()}: this effect needs a unit to land on; put it inside a delivery (del.*) or a trigger`);
  }
  for (let si = 0; si < skeys.slots.length; si++) {
    const name = skeys.slots[si];
    const ss: SlotSpec = spec.slots[name];
    const value = raw[name];
    const kids: number[] = [];
    node.kids[name] = kids;
    const unit = ss.target === "unit" ? true : ss.target === "none" ? false : hasUnit;
    // Children keep the aim of the cast below activations, recasts, stages, conditions and delays, not below
    // anything that delivers to units or places.
    const cat = spec.category;
    const kidsAtCast = atCast && ss.target !== "unit" && (cat === "root" || cat === "recast" || cat === "stage" || cat === "condition" || spec.keepsAim === true);
    if (value === undefined) {
      if (ss.required) w.errors.push(`${where()}: "${name}" is missing (${ss.doc})`);
      continue;
    }
    if (ss.many) {
      if (!Array.isArray(value)) {
        w.errors.push(`${where()}: "${name}" must be a list of blocks`);
        continue;
      }
      if (ss.required && value.length === 0) w.errors.push(`${where()}: "${name}" must not be empty (${ss.doc})`);
      for (let i = 0; i < value.length; i++) {
        const k = walk(w, value[i], node.idx, `${name}[${i}]`, `${path}.${name}[${i}]`, ss.accepts, unit, node.chain, kidsAtCast);
        if (k >= 0) kids.push(k);
      }
    } else {
      const k = walk(w, value, node.idx, name, `${path}.${name}`, ss.accepts, unit, node.chain, kidsAtCast);
      if (k >= 0) kids.push(k);
    }
  }
  // A block's own checks read its parameters and children, so they run only if those were in order.
  if (spec.check && w.errors.length === errorsBefore) spec.check(node, w.nodes, (message) => w.errors.push(`${where()}: ${message}`));
  return node.idx;
}

/** Rebuilds the plain definition of a node with all defaults filled in, keys in a fixed order. */
function toPlain(nodes: CNode[], n: CNode): Record<string, unknown> {
  const out: Record<string, unknown> = { block: n.block };
  for (const name of Object.keys(n.spec.params).sort()) {
    const v = n.p[name];
    if (v === undefined) continue;
    if (isObject(v)) {
      // Amounts: only the parts that are not zero, in a fixed order.
      const a: Record<string, number> = {};
      for (const key of AMOUNT_KEYS) if ((v as Record<string, number>)[key] !== 0) a[key] = (v as Record<string, number>)[key];
      out[name] = a;
    } else {
      out[name] = Array.isArray(v) ? v.slice() : v;
    }
  }
  if (n.scales) {
    const scOut: Record<string, Record<string, number>> = {};
    for (const pName of Object.keys(n.scales).sort()) {
      const entry = n.scales[pName];
      if (!entry) continue;
      const eOut: Record<string, number> = {};
      for (const sk of BODY_SCALE_KEYS) {
        const v = entry[sk];
        if (v !== undefined && v > 0) eOut[sk] = v;
      }
      if (Object.keys(eOut).length > 0) scOut[pName] = eOut;
    }
    if (Object.keys(scOut).length > 0) out.scale = scOut;
  }
  for (const name of Object.keys(n.spec.slots).sort()) {
    const kids = n.kids[name];
    if (!kids || kids.length === 0) continue;
    if (n.spec.slots[name].many) out[name] = kids.map((k) => toPlain(nodes, nodes[k]));
    else out[name] = toPlain(nodes, nodes[kids[0]]);
  }
  return out;
}

/** Structural skeleton of a Program tree: block ids, slots, and non-numeric structural parameters (for charge transfer). */
function toSkeleton(nodes: CNode[], n: CNode): Record<string, unknown> {
  const out: Record<string, unknown> = { block: n.block };
  for (const name of Object.keys(n.spec.params).sort()) {
    const ps = n.spec.params[name];
    if (ps.kind === "number" || ps.kind === "amount") continue;
    const v = n.p[name];
    if (v !== undefined) out[name] = Array.isArray(v) ? v.slice() : v;
  }
  for (const name of Object.keys(n.spec.slots).sort()) {
    const kids = n.kids[name];
    if (!kids || kids.length === 0) continue;
    if (n.spec.slots[name].many) out[name] = kids.map((k) => toSkeleton(nodes, nodes[k]));
    else out[name] = toSkeleton(nodes, nodes[kids[0]]);
  }
  return out;
}

/** Compiles and validates a leaf block's parameter map (no slots, no scales). Returns null on error. */
export function compileLeafParams(raw: Record<string, unknown>, spec: BlockSpec): Record<string, unknown> | null {
  const skeys = keysOfSpec(spec);
  if (skeys.slots.length > 0 || raw.scale !== undefined) return null;
  for (const key in raw) {
    if (key === "block") continue;
    if (spec.params[key] === undefined && Object.prototype.hasOwnProperty.call(raw, key)) return null;
  }
  const p: Record<string, unknown> = {};
  for (let pi = 0; pi < skeys.params.length; pi++) {
    const name = skeys.params[pi];
    const ps = spec.params[name];
    const rawVal = raw[name];
    if (rawVal !== undefined || Object.prototype.hasOwnProperty.call(raw, name)) {
      const value = readParam(ps, rawVal);
      if (value === undefined) return null;
      p[name] = value;
    } else {
      const def = defaultOf(ps);
      if (def !== undefined) p[name] = def;
      else if (!(ps.kind === "number" && ps.optional)) return null;
    }
  }
  return p;
}

/** Upper bound of effect resolutions that one run of the node sets off, itself included. */
export function expansion(nodes: CNode[], n: CNode): number {
  let total = 1;
  for (const name of Object.keys(n.kids)) {
    let sum = 0;
    for (const k of n.kids[name]) sum += expansion(nodes, nodes[k]);
    if (sum === 0) continue;
    total += sum * (n.spec.multiplicity ? n.spec.multiplicity(n, name, nodes) : 1);
  }
  return total;
}

const AIM_RANK: Record<AimKind, number> = { none: 0, point: 1, ally: 2, enemy: 3 };

/** Nodes that run with the aim of a cast: everything below `start` that is marked as being at cast level. */
function castLevel(nodes: CNode[], start: CNode, slots: string[]): CNode[] {
  const out: CNode[] = [];
  const visit = (n: CNode): void => {
    if (!n.atCast) return;
    out.push(n);
    for (const name of Object.keys(n.kids)) for (const k of n.kids[name]) visit(nodes[k]);
  };
  for (const slot of slots) for (const k of start.kids[slot] ?? []) visit(nodes[k]);
  return out;
}

const HOSTILE_ACTION_BLOCKS = new Set([
  "cc.time_stop",
  "wld.trap",
  "wld.turret",
  "wld.pet",
  "wld.clone",
  "wld.decoy",
  "wld.wall",
  "wld.enclosure",
  "mob.grapple",
  "mob.swap",
]);

/** True only when the cast unconditionally cleanses the caster right away and contains no hostile effects or deliveries. */
function isPureCleanseProgram(nodes: CNode[], root: CNode, kind: string, aims: CastAim[]): boolean {
  if (kind !== "active") return false;
  if (aims[0].kind !== "none" && !(aims[0].kind === "ally" && aims[0].includeSelf)) return false;
  const hasDirectCleanse = (root.kids.do ?? []).some((idx) => {
    const n = nodes[idx];
    if (n.block === "def.cleanse") return true;
    if (n.block === "del.self" || (n.block === "del.target_ally" && n.p.includeSelf === true)) {
      return (n.kids.effects ?? []).some((k) => nodes[k].block === "def.cleanse");
    }
    return false;
  });
  if (!hasDirectCleanse) return false;
  for (const n of nodes) {
    if (n.spec.hostile) return false;
    if (HOSTILE_ACTION_BLOCKS.has(n.block)) return false;
    if ((n.spec.category === "delivery" || n.block === "wld.zone") && n.p.side !== undefined && n.p.side !== "ally") return false;
  }
  return true;
}

/** What one cast has to name: the strongest need among the blocks that run at cast time. */
function aimFor(level: CNode[], label: string, which: string, errors: string[]): CastAim {
  const aim: CastAim = { kind: "none", range: 0, classes: [], includeSelf: false, groundMobility: false, anyMobility: false };
  let wantsEnemy = false;
  let wantsAlly = false;
  for (const n of level) {
    const a = n.spec.aim ?? "none";
    if (a === "enemy") wantsEnemy = true;
    if (a === "ally") wantsAlly = true;
    if (n.spec.groundMobility) aim.groundMobility = true;
    if (n.spec.axis === "mob" && n.block !== "mob.haste") aim.anyMobility = true;
    const targeted = a === "enemy" || a === "ally";
    if (AIM_RANK[a] > AIM_RANK[aim.kind]) {
      aim.kind = a;
      if (targeted) {
        aim.range = n.p.range as number;
        aim.rangeNodes = n.scales?.range ? [n.idx] : undefined;
        aim.classes = ((n.p.affects as string[]) ?? []).slice();
        aim.includeSelf = n.p.includeSelf === true;
      }
    } else if (a === aim.kind && targeted) {
      // Several targeted deliveries in one cast: the cast is legal where all of them reach.
      aim.range = Math.min(aim.range, n.p.range as number);
      if (n.scales?.range) {
        aim.rangeNodes = aim.rangeNodes ? aim.rangeNodes.concat(n.idx) : [n.idx];
      }
      aim.classes = aim.classes.filter((c) => ((n.p.affects as string[]) ?? []).indexOf(c) >= 0);
      aim.includeSelf = aim.includeSelf && n.p.includeSelf === true;
    }
  }
  if (wantsEnemy && wantsAlly) errors.push(`${label}: ${which} names one unit, but it asks for an enemy (del.target_enemy) and for an ally (del.target_ally) at once`);
  if ((aim.kind === "enemy" || aim.kind === "ally") && aim.classes.length === 0) errors.push(`${label}: the targeted deliveries of ${which} have no unit class in common, so no cast could ever be legal`);
  return aim;
}

/**
 * Checks a definition and compiles it. `blocks` is the vocabulary (the registry), `settings` the engineering
 * limits. The result either carries a compiled Program or the reasons for the rejection.
 */
export function compileProgram(
  raw: unknown,
  blocks: Record<string, BlockSpec>,
  settings: ProgramSettings,
  forPricing = false,
): CompileResult {
  const errors: string[] = [];
  const fail = (): CompileResult => ({ ok: false, errors, program: null });
  if (!isObject(raw)) {
    errors.push("a Program must be an object with an id and a root block");
    return fail();
  }
  const id = raw.id;
  if (typeof id !== "string" || !ID_PATTERN.test(id)) {
    errors.push(`id must be 1 to 32 lower-case letters, digits, "-" or "_", starting with a letter or digit; got ${show(id)}`);
    return fail();
  }
  const label = `Program "${id}"`;
  let name = id;
  if (raw.name !== undefined) {
    if (typeof raw.name !== "string" || raw.name.length === 0 || raw.name.length > 48 || /[\u0000-\u001f]/.test(raw.name)) {
      errors.push(`${label}: name must be a text of 1 to 48 characters`);
    } else {
      name = raw.name;
    }
  }
  let proc = 0;
  if (raw.proc !== undefined) {
    if (!isFiniteNumber(raw.proc) || raw.proc < 0 || raw.proc > 1) errors.push(`${label}: proc must be a number between 0 and 1, got ${show(raw.proc)}`);
    else proc = raw.proc;
  }
  for (const key of Object.keys(raw)) {
    if (key !== "id" && key !== "name" && key !== "proc" && key !== "root") errors.push(`${label}: unknown field "${key}" (a Program has id, name, proc and root)`);
  }
  const w: Walk = { blocks, nodes: [], errors: [], limit: settings.maxNodesPerProgram };
  const rootIdx = walk(w, raw.root, -1, "root", "root", ["root"], false, [], true);
  for (const e of w.errors) errors.push(`${label}: ${e}`);
  if (rootIdx < 0 || errors.length > 0) return fail();
  const nodes = w.nodes;
  const root = nodes[0];

  const kind = root.spec.rootKind ?? "active";
  const chargesNode = root.kids.charges && root.kids.charges.length > 0 ? nodes[root.kids.charges[0]] : null;
  const sources = chargesNode ? (chargesNode.kids.sources ?? []).map((k) => nodes[k]) : [];
  const costOf = (slot: string): RuntimeCost => {
    const k = root.kids[slot];
    if (!k || k.length === 0) return { integrity: 0, bandwidth: 0, energy: 0, credits: 0 };
    const p = nodes[k[0]].p;
    return { integrity: p.integrity as number, bandwidth: p.bandwidth as number, energy: p.energy as number, credits: p.credits as number };
  };

  // One aim per cast: the first cast, then each recast stage.
  const aims: CastAim[] = [aimFor(castLevel(nodes, root, ["do", "onStart", "onTick", "onComplete", "while"]), label, "the cast", errors)];
  for (const r of root.kids.recast ?? []) {
    const stages = nodes[r].kids.stages ?? [];
    for (let i = 0; i < stages.length; i++) aims.push(aimFor(castLevel(nodes, nodes[stages[i]], ["do"]), label, `recast ${i + 1}`, errors));
  }
  // Checks that need the finished tree.
  for (const n of nodes) {
    if (n.spec.checkProgram) n.spec.checkProgram(n, nodes, (message) => errors.push(`${label}: ${n.path} (${n.block}): ${message}`));
  }

  const exp = expansion(nodes, root);
  if (exp > settings.expansionLimit) {
    errors.push(`${label}: one activation can set off up to ${exp} effect resolutions; the server's limit is ${settings.expansionLimit}. Lower a repeat count, a duration or a pierce count`);
  }
  if (errors.length > 0) return fail();

  const def: ProgramDef = forPricing
    ? { id, name, proc, root: raw.root as Record<string, unknown> }
    : deepFreeze({ id, name, proc, root: toPlain(nodes, root) });
  let key = "";
  let keyHash = 0;
  let chargeKey = "";
  let skeletonKey = "";
  if (!forPricing) {
    key = JSON.stringify({ proc, root: def.root });
    const hasher = createHasher();
    hasher.str(key);
    const digest = hasher.digest();
    for (let i = 0; i < 8; i++) keyHash = (keyHash * 16 + "0123456789abcdef".indexOf(digest.charAt(i))) | 0;
    chargeKey = chargesNode ? JSON.stringify(toPlain(nodes, chargesNode)) : "";
    skeletonKey = JSON.stringify(toSkeleton(nodes, root));
  }
  const recastNode = root.kids.recast && root.kids.recast.length > 0 ? nodes[root.kids.recast[0]] : null;
  const triggerNode = root.kids.trigger && root.kids.trigger.length > 0 ? nodes[root.kids.trigger[0]] : null;
  const usableWhileDisabled = forPricing ? false : isPureCleanseProgram(nodes, root, kind, aims);
  let hasScales = false;
  let hasPass1Stats = false;
  for (let i = 0; i < nodes.length; i++) {
    const nd = nodes[i];
    if (nd.scales !== undefined) hasScales = true;
    const b = nd.block;
    if (b === "st.buff" || b === "mob.haste" || b === "frm.stance" || b === "st.steal") hasPass1Stats = true;
  }
  const scaleParts = countProgramScaleParts(nodes);
  const program: CompiledProgram = {
    id,
    name,
    proc,
    def,
    key,
    keyHash,
    nodes,
    kind,
    maxCharges: chargesNode ? (chargesNode.p.max as number) : 0,
    sources,
    chargeKey,
    skeletonKey,
    cost: costOf("cost"),
    upkeep: costOf("upkeep"),
    castSeconds: (root.p.castTime as number) ?? 0,
    aims,
    group: (root.p.group as string) ?? "none",
    recast: recastNode,
    trigger: triggerNode,
    expansion: exp,
    usableWhileDisabled,
    hasScales,
    scaleParts,
    hasPass1Stats,
  };
  return { ok: true, errors: [], program };
}

/**
 * Checks that need the whole build: unique ids, the number of Programs, and trigger cycles. A Program whose
 * hits trigger on-hit Daemons (proc above 0) and that is an on-hit Daemon itself can trigger itself, directly
 * or through other Daemons. That is legal only with a finite re-entry count (`chain`) on its trigger
 * (v2 section 32); without one the build is rejected.
 */
export function checkBuild(programs: CompiledProgram[], settings: ProgramSettings): string[] {
  const errors: string[] = [];
  if (programs.length > settings.maxProgramsPerBuild) {
    errors.push(`a build may hold at most ${settings.maxProgramsPerBuild} Programs on this server; this one has ${programs.length}`);
  }
  const seen: Record<string, boolean> = {};
  let totalScaleParts = 0;
  for (const p of programs) {
    if (seen[p.id]) errors.push(`two Programs share the id "${p.id}"; ids must be unique within a build`);
    seen[p.id] = true;
    totalScaleParts += p.scaleParts ?? countProgramScaleParts(p.nodes);
  }
  if (totalScaleParts > MAX_BUILD_SCALE_PARTS) {
    errors.push(`a build may carry at most ${MAX_BUILD_SCALE_PARTS} stat-scaling parts across all Programs; this build has ${totalScaleParts}`);
  }
  // Edge a -> b: a's hits can fire b's trigger.
  const n = programs.length;
  const edge = (a: CompiledProgram, b: CompiledProgram): boolean => a.proc > 0 && b.trigger !== null && b.trigger.spec.listens === "hit";
  for (let s = 0; s < n; s++) {
    const start = programs[s];
    if (start.trigger === null || start.trigger.spec.listens !== "hit" || start.proc <= 0) continue;
    // Can `start` reach itself?
    const visited: boolean[] = new Array<boolean>(n).fill(false);
    const stack: number[] = [s];
    let cyclic = false;
    const via: string[] = [];
    while (stack.length > 0 && !cyclic) {
      const i = stack.pop() as number;
      for (let j = 0; j < n; j++) {
        if (!edge(programs[i], programs[j])) continue;
        if (j === s) {
          cyclic = true;
          if (i !== s) via.push(programs[i].id);
          break;
        }
        if (!visited[j]) {
          visited[j] = true;
          stack.push(j);
        }
      }
    }
    if (cyclic && start.trigger.p.chain === undefined) {
      const how = via.length > 0 ? ` through "${via[0]}"` : "";
      errors.push(
        `Program "${start.id}": its hits trigger on-hit Daemons (proc ${start.proc}) and it is an on-hit Daemon itself, so it can trigger itself${how} without end. ` +
          `Give its trigger a finite "chain" count (0 = never re-enter within one causal chain) or set proc to 0`,
      );
    }
  }
  return errors;
}
