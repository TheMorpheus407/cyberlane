import { type BlockSpec, type SlotSpec } from "@cyberlane/sim";
import { clone, isNode, isObject, own, type Blocks, type Category, type PlainNode, type SlotTarget } from "./editorPrimitives.ts";
import { fitParam, hasDefault, startValue, type PlaceContext } from "./editorDefaults.ts";

/** Blocks a slot takes, grouped by category in the order the slot lists them, registry order inside a group. */
export function acceptedBlocks(ss: SlotSpec, blocks: Blocks): BlockSpec[] {
  const out: BlockSpec[] = [];
  for (const c of ss.accepts) for (const id of Object.keys(blocks)) if (blocks[id].category === c) out.push(blocks[id]);
  return out;
}

export function blocksOfCategory(c: Category, blocks: Blocks): BlockSpec[] {
  return Object.keys(blocks)
    .filter((id) => blocks[id].category === c)
    .map((id) => blocks[id]);
}

/** Categories that are parts of an activation; a required list of these is filled with one entry on creation. */
const PART_CATEGORIES: Category[] = ["charges", "source", "cost", "recast", "stage", "hit", "trigger"];

/** The block a new node puts into a required slot by itself, or null. */
function autoFill(ss: SlotSpec, blocks: Blocks): string | null {
  if (!ss.required) return null;
  const options = acceptedBlocks(ss, blocks);
  if (options.length === 0) return null;
  if (!ss.many) return options.length === 1 ? options[0].id : null;
  return ss.accepts.length === 1 && PART_CATEGORIES.indexOf(ss.accepts[0]) >= 0 ? options[0].id : null;
}

/**
 * A new node of a block: every parameter at its starting value, and the required parts filled in where there is
 * only one sensible choice (charges -> act.charges with one rch.time source).
 */
export function createNode(blockId: string, blocks: Blocks, depth = 0, ctx?: PlaceContext): PlainNode {
  const node: PlainNode = { block: blockId };
  const spec = blocks[blockId];
  if (!spec) return node;
  for (const name of Object.keys(spec.params)) {
    const v = startValue(blockId, name, spec.params[name], depth === 0 ? ctx : undefined);
    if (v !== undefined) node[name] = v;
  }
  if (depth < 4) {
    for (const name of Object.keys(spec.slots)) {
      const ss = spec.slots[name];
      const fill = autoFill(ss, blocks);
      if (fill === null) continue;
      const kid = createNode(fill, blocks, depth + 1);
      node[name] = ss.many ? [kid] : kid;
    }
  }
  return node;
}

/** Number of blocks in a subtree (for "3 blocks were removed"). */
export function countNodes(v: unknown): number {
  if (Array.isArray(v)) return v.reduce((s: number, x) => s + countNodes(x), 0);
  if (!isObject(v)) return 0;
  let n = isNode(v) ? 1 : 0;
  for (const key of Object.keys(v)) if (key !== "block" && (isObject(v[key]) || Array.isArray(v[key]))) n += countNodes(v[key]);
  return n;
}


/** Where children of a slot that the new block lacks go first: the main effect lists. */
const MAIN_SLOTS = [
  "do",
  "effects",
  "onHit",
  "then",
  "while",
  "standing",
  "onComplete",
  "onTrigger",
  "onTick",
  "onStart",
  "onThreshold",
  "onConsume",
  "atPoint",
  "onEnd",
  "else",
];

export interface TypeChange {
  node: PlainNode;
  /** Blocks (counted with their children) the new type has no place for. */
  dropped: number;
  /** Children that went to a slot of another name: "do" -> "standing". */
  moved: { from: string; to: string; count: number }[];
}

function accepts(ss: SlotSpec, kid: unknown, blocks: Blocks): boolean {
  if (!isNode(kid)) return false;
  const spec = blocks[kid.block];
  return spec !== undefined && ss.accepts.indexOf(spec.category) >= 0;
}

function targetsFit(a: SlotTarget | null, b: SlotTarget): boolean {
  return a === null || a === b || a === "inherit" || b === "inherit";
}

/**
 * Rebuilds a node as another block of the same category: parameters with the same name are kept (repaired into the
 * new domain if needed), children stay in slots with the same name, children of slots the new block lacks move to
 * the best slot that takes them (the effect list moves between do, standing, while and onComplete), and the rest
 * is dropped. Required parts the new block needs are filled in like for a new block.
 */
export function changeType(old: unknown, newId: string, blocks: Blocks): TypeChange {
  const fresh = createNode(newId, blocks);
  const spec = blocks[newId];
  if (!spec || !isNode(old)) return { node: fresh, dropped: isNode(old) ? countNodes(old) - 1 : 0, moved: [] };
  const oldSpec = blocks[old.block];
  const node: PlainNode = { block: newId };

  for (const name of Object.keys(spec.params)) {
    const ps = spec.params[name];
    if (own(old, name)) {
      const v = fitParam(ps, old[name]);
      if (v !== undefined) {
        node[name] = v;
        continue;
      }
    } else if (oldSpec && oldSpec.params[name] && hasDefault(ps)) {
      // Left out before, left out now: the compiler fills it in as it did.
      continue;
    }
    if (fresh[name] !== undefined) node[name] = clone(fresh[name]);
  }

  const leftovers: { kid: unknown; from: string; target: SlotTarget | null }[] = [];
  const slotNames = oldSpec ? Object.keys(oldSpec.slots) : Object.keys(old).filter((k) => k !== "block" && !spec.params[k]);
  for (const name of slotNames) {
    if (!own(old, name)) continue;
    const value = old[name];
    const kids = Array.isArray(value) ? value : [value];
    const target = oldSpec ? oldSpec.slots[name].target : null;
    const ss = spec.slots[name];
    if (!ss) {
      for (const kid of kids) leftovers.push({ kid, from: name, target });
      continue;
    }
    if (ss.many) {
      const list: unknown[] = [];
      for (const kid of kids) {
        // Unknown blocks stay where they were: the compiler names them, the player decides.
        if (accepts(ss, kid, blocks) || (isNode(kid) && !blocks[kid.block])) list.push(clone(kid));
        else leftovers.push({ kid, from: name, target });
      }
      node[name] = list;
    } else {
      for (const kid of kids) {
        if (node[name] === undefined && accepts(ss, kid, blocks)) node[name] = clone(kid);
        else leftovers.push({ kid, from: name, target });
      }
    }
  }

  let dropped = 0;
  const moved = new Map<string, { from: string; to: string; count: number }>();
  for (const { kid, from, target } of leftovers) {
    let best: string | null = null;
    let bestRank = Infinity;
    const names = Object.keys(spec.slots);
    for (let i = 0; i < names.length; i++) {
      const name = names[i];
      const ss = spec.slots[name];
      if (!accepts(ss, kid, blocks) || !targetsFit(target, ss.target)) continue;
      if (!ss.many && node[name] !== undefined) continue;
      const main = MAIN_SLOTS.indexOf(name);
      const rank = (main >= 0 ? main : MAIN_SLOTS.length) * 100 + i;
      if (rank < bestRank) {
        bestRank = rank;
        best = name;
      }
    }
    if (best === null) {
      dropped += countNodes(kid);
      continue;
    }
    if (spec.slots[best].many) {
      if (!Array.isArray(node[best])) node[best] = [];
      (node[best] as unknown[]).push(clone(kid));
    } else {
      node[best] = clone(kid);
    }
    const key = `${from}>${best}`;
    const m = moved.get(key);
    if (m) m.count++;
    else moved.set(key, { from, to: best, count: 1 });
  }

  for (const name of Object.keys(spec.slots)) {
    if (node[name] === undefined && fresh[name] !== undefined) node[name] = clone(fresh[name]);
  }
  return { node, dropped, moved: [...moved.values()] };
}
