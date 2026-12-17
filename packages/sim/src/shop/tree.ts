// Pure JSON tree helpers for inspecting and editing Program definitions in the catalogue.
// Operates strictly on plain cloned data; every edited tree is later checked by `normaliseBuild`.
import type { BlockSpec, ProgramDef } from "../programs/types.ts";
import type { PlainNode } from "./types.ts";

export function isPlainObject(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

export function isPlainNode(v: unknown): v is PlainNode {
  return isPlainObject(v) && typeof v.block === "string";
}

export function cloneJson<T>(v: T): T {
  if (v === null || typeof v !== "object") return v;
  if (Array.isArray(v)) {
    const out = new Array<unknown>(v.length);
    for (let i = 0; i < v.length; i++) out[i] = cloneJson(v[i]);
    return out as unknown as T;
  }
  const src = v as Record<string, unknown>;
  const out: Record<string, unknown> = {};
  for (const k of Object.keys(src)) out[k] = cloneJson(src[k]);
  return out as T;
}

export interface PathPart {
  slot: string;
  index: number | null;
}

const PATH_STEP = /^([A-Za-z_][A-Za-z0-9_]*)(?:\[(\d+)\])?$/;
const PATH_CACHE = new Map<string, PathPart[] | null>();

export function parseTreePath(path: string): PathPart[] | null {
  const hit = PATH_CACHE.get(path);
  if (hit !== undefined) return hit;
  const segs = path.split(".");
  if (segs[0] !== "root") {
    PATH_CACHE.set(path, null);
    return null;
  }
  const out: PathPart[] = [];
  for (let i = 1; i < segs.length; i++) {
    const m = PATH_STEP.exec(segs[i]);
    if (!m) {
      PATH_CACHE.set(path, null);
      return null;
    }
    out.push({ slot: m[1], index: m[2] === undefined ? null : Number(m[2]) });
  }
  if (PATH_CACHE.size < 4096) PATH_CACHE.set(path, out);
  return out;
}

export function nodeAtPath(def: ProgramDef, path: string): PlainNode | null {
  const parts = parseTreePath(path);
  if (!parts) return null;
  let cur: unknown = def.root;
  for (const p of parts) {
    if (!isPlainNode(cur)) return null;
    const child = cur[p.slot];
    cur = p.index === null ? child : Array.isArray(child) ? child[p.index] : undefined;
  }
  return isPlainNode(cur) ? cur : null;
}

/**
 * Returns a new `ProgramDef` with only the ancestor chain along `path` shallow-copied and the target node
 * transformed by `patch` (structural sharing for high-frequency scalar catalogue edits on frozen `def`s).
 */
export function patchDefAtPath(def: ProgramDef, path: string, patch: (node: PlainNode) => PlainNode): ProgramDef | null {
  const parts = parseTreePath(path);
  if (!parts) return null;
  const apply = (cur: unknown, depth: number): PlainNode | null => {
    if (!isPlainNode(cur)) return null;
    if (depth === parts.length) return patch({ ...cur });
    const p = parts[depth];
    if (p.index === null) {
      const nextChild = apply(cur[p.slot], depth + 1);
      if (!nextChild) return null;
      return { ...cur, [p.slot]: nextChild };
    }
    const list = cur[p.slot];
    if (!Array.isArray(list) || p.index < 0 || p.index >= list.length) return null;
    const nextChild = apply(list[p.index], depth + 1);
    if (!nextChild) return null;
    const nextList = list.slice();
    nextList[p.index] = nextChild;
    return { ...cur, [p.slot]: nextList };
  };
  const nextRoot = apply(def.root, 0);
  if (!nextRoot) return null;
  return { ...def, root: nextRoot };
}

export interface VisitedNode {
  node: PlainNode;
  path: string;
  parentPath: string;
  parentBlock: string;
  slot: string;
  index: number | null;
  chain: string[];
  atCast: boolean;
  hasUnit: boolean;
}

/** Walks every node of a plain Program definition in deterministic pre-order, tracking tree context. */
export function walkTree(def: ProgramDef, blocks: Record<string, BlockSpec>): VisitedNode[] {
  const out: VisitedNode[] = [];
  const visit = (
    raw: unknown,
    path: string,
    parentPath: string,
    parentBlock: string,
    slot: string,
    index: number | null,
    chain: string[],
    atCast: boolean,
    hasUnit: boolean,
  ): void => {
    if (!isPlainNode(raw)) return;
    const spec = blocks[raw.block];
    if (!spec) return;
    out.push({ node: raw, path, parentPath, parentBlock, slot, index, chain, atCast, hasUnit });
    const nextChain = chain.concat(raw.block);
    const cat = spec.category;
    for (const slotName of Object.keys(spec.slots)) {
      const ss = spec.slots[slotName];
      const val = raw[slotName];
      if (val === undefined) continue;
      const childHasUnit = ss.target === "unit" ? true : ss.target === "none" ? false : hasUnit;
      const childAtCast =
        atCast && ss.target !== "unit" && (cat === "root" || cat === "recast" || cat === "stage" || cat === "condition" || spec.keepsAim === true);
      if (ss.many && Array.isArray(val)) {
        for (let i = 0; i < val.length; i++) {
          visit(val[i], `${path}.${slotName}[${i}]`, path, raw.block, slotName, i, nextChain, childAtCast, childHasUnit);
        }
      } else if (!ss.many) {
        visit(val, `${path}.${slotName}`, path, raw.block, slotName, null, nextChain, childAtCast, childHasUnit);
      }
    }
  };
  visit(def.root, "root", "", "", "root", null, [], true, false);
  return out;
}

/** Adds `child` to `slot` of the node at `parentPath`, mutating the cloned `def`. */
export function addChildNode(def: ProgramDef, parentPath: string, slot: string, child: PlainNode, blocks: Record<string, BlockSpec>): boolean {
  const parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  const spec = blocks[parent.block];
  const ss = spec?.slots[slot];
  if (!ss) return false;
  if (ss.many) {
    if (!Array.isArray(parent[slot])) parent[slot] = [];
    (parent[slot] as unknown[]).push(child);
  } else {
    parent[slot] = child;
  }
  return true;
}

/** Removes the node at `path` from its parent slot, mutating the cloned `def`. */
export function removeNodeAt(def: ProgramDef, path: string): boolean {
  const parts = parseTreePath(path);
  if (!parts || parts.length === 0) return false;
  const last = parts[parts.length - 1];
  const parentPath = parts.length === 1 ? "root" : `root.${parts.slice(0, -1).map((p) => (p.index === null ? p.slot : `${p.slot}[${p.index}]`)).join(".")}`;
  const parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  if (last.index === null) {
    if (parent[last.slot] === undefined) return false;
    delete parent[last.slot];
    return true;
  }
  const list = parent[last.slot];
  if (!Array.isArray(list) || last.index < 0 || last.index >= list.length) return false;
  list.splice(last.index, 1);
  if (list.length === 0) delete parent[last.slot];
  return true;
}

/** Replaces the node at `path` with `replacement` in its parent slot, mutating the cloned `def`. */
export function replaceNodeAt(def: ProgramDef, path: string, replacement: PlainNode): boolean {
  if (path === "root") {
    def.root = replacement;
    return true;
  }
  const parts = parseTreePath(path);
  if (!parts || parts.length === 0) return false;
  const last = parts[parts.length - 1];
  const parentPath = parts.length === 1 ? "root" : `root.${parts.slice(0, -1).map((p) => (p.index === null ? p.slot : `${p.slot}[${p.index}]`)).join(".")}`;
  const parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  if (last.index === null) {
    parent[last.slot] = replacement;
    return true;
  }
  const list = parent[last.slot];
  if (!Array.isArray(list) || last.index < 0 || last.index >= list.length) return false;
  list[last.index] = replacement;
  return true;
}

/** Unwraps a wrapper node (condition or del.delay) at `path`, splicing its `innerSlot` children into its parent list. */
export function unwrapNodeAt(def: ProgramDef, path: string, innerSlot: string): boolean {
  const parts = parseTreePath(path);
  if (!parts || parts.length === 0) return false;
  const target = nodeAtPath(def, path);
  if (!target) return false;
  const inner = target[innerSlot];
  if (!Array.isArray(inner) || inner.length === 0) return false;
  const last = parts[parts.length - 1];
  if (last.index === null) return false;
  const parentPath = parts.length === 1 ? "root" : `root.${parts.slice(0, -1).map((p) => (p.index === null ? p.slot : `${p.slot}[${p.index}]`)).join(".")}`;
  const parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  const list = parent[last.slot];
  if (!Array.isArray(list) || last.index < 0 || last.index >= list.length) return false;
  list.splice(last.index, 1, ...inner);
  return true;
}

const HELD_SECONDS_BLOCKS = new Set([
  "st.buff",
  "st.debuff",
  "st.boost",
  "st.heal_reduction",
  "vis.camouflage",
  "def.lifesteal",
  "def.spell_shield",
  "def.damage_reduction",
  "def.evasion",
  "cc.slow",
  "cc.ground",
  "mob.haste",
  "mob.terrain_pass",
  "frm.stance",
  "stk.stack",
  "wld.zone",
]);

function numVal(node: PlainNode, key: string, spec: BlockSpec): number | undefined {
  if (typeof node[key] === "number") return node[key] as number;
  const p = spec.params[key];
  return p && p.kind === "number" ? p.def : undefined;
}

function strVal(node: PlainNode, key: string, spec: BlockSpec): string | undefined {
  if (typeof node[key] === "string") return node[key] as string;
  const p = spec.params[key];
  return p && (p.kind === "enum" || p.kind === "key") ? p.def : undefined;
}

/**
 * Parameter keys (and amount-part keys such as "amount.perStack") that have no runtime effect at this node's
 * location in the tree, mirroring the resolvers in packages/sim/src/programs/blocks/.
 */
export function inertParamKeys(def: ProgramDef, v: VisitedNode, blocks: Record<string, BlockSpec>): Set<string> {
  const out = new Set<string>();
  const { node, path, chain, atCast } = v;
  const spec = blocks[node.block];
  if (!spec) return out;
  const underShot = /\.(onHit|onEnd)\[/.test(path) && chain.indexOf("del.line") >= 0;
  const underStacks = /\.(onAdd|onThreshold|onConsume)\[/.test(path);
  switch (node.block) {
    case "dmg.direct":
    case "dmg.dot": {
      const pctOf = strVal(node, "pctOf", spec);
      if (pctOf === "none") {
        out.add("pct");
        out.add("pctCap");
      } else if ((numVal(node, "pct", spec) ?? 0) === 0) {
        out.add("pctCap");
      }
      break;
    }
    case "cc.stun":
      if (!underShot) out.add("perMetre");
      if (!underShot || (numVal(node, "perMetre", spec) ?? 0) === 0) out.add("maxSeconds");
      break;
    case "del.circle":
    case "wld.trap":
      if (!atCast) out.add("range");
      break;
    case "def.projectile_block":
      if (!atCast || node.follow === true) out.add("range");
      break;
    case "vis.remote_view":
    case "wld.turret":
    case "wld.wall":
    case "wld.enclosure":
    case "wld.pickup":
    case "wld.smoke":
    case "ter.brush":
    case "cc.time_stop":
      if (!atCast) out.add("range");
      break;
    case "del.delay":
      if ((numVal(node, "repeat", spec) ?? 1) <= 1) out.add("interval");
      break;
    case "hit.pierce":
      if ((numVal(node, "max", spec) ?? 5) <= 1) out.add("falloff");
      break;
    case "stk.stack":
      if (strVal(node, "op", spec) === "consume") {
        out.add("add");
        out.add("seconds");
        out.add("threshold");
      } else {
        if (node.threshold === undefined && (!Array.isArray(node.onThreshold) || node.onThreshold.length === 0)) {
          out.add("threshold");
        }
        if (node.threshold !== undefined && (!Array.isArray(node.onAdd) || node.onAdd.length === 0)) {
          out.add("max");
        }
      }
      break;
    case "act.channel": {
      const ticks = node.onTick;
      if (!Array.isArray(ticks) || ticks.length === 0) out.add("interval");
      break;
    }
    case "st.buff":
    case "st.debuff":
      if (!underStacks) out.add("perStack");
      break;
    case "trg.on_attack_hit":
      if ((def.proc ?? 0) <= 0) out.add("chain");
      break;
    case "cnd.hp":
    case "cnd.distance":
      if (node.below === undefined) out.add("below");
      if (node.above === undefined) out.add("above");
      break;
    case "cnd.terrain":
      if (strVal(node, "near", spec) === "cover") out.add("radius");
      break;
    default:
      break;
  }
  if (spec.params.amount?.kind === "amount") {
    if (!underShot) out.add("amount.perMetre");
    if (!underStacks) out.add("amount.perStack");
  }
  const inHeld = (path.startsWith("root.standing[") || path.startsWith("root.while[")) && chain.indexOf("wld.zone") < 0;
  if (HELD_SECONDS_BLOCKS.has(node.block) && spec.params.seconds && inHeld) {
    out.add("seconds");
  }
  return out;
}

/** Picks a unique valid Program id derived from `base` that collides with neither `existing` nor `reserved`. */
export function freeProgramId(base: string, existing: readonly string[], reserved: readonly string[]): string {
  const taken = new Set<string>();
  for (const id of existing) taken.add(id);
  for (const id of reserved) taken.add(id);
  if (!taken.has(base)) return base;
  for (let i = 2; i < 100; i++) {
    const cand = `${base}-${i}`;
    if (!taken.has(cand)) return cand;
  }
  return `${base}-99`;
}
