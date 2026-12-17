import { type ProgramDef } from "@cyberlane/sim";
import { isNode, isObject, own, type Blocks, type PlainNode } from "./editorPrimitives.ts";
import { childPath, formatPath, nodeAt, parentOf, parsePath, type PathStep } from "./editorPaths.ts";
import { changeType, type TypeChange } from "./editorNodes.ts";

/** Adds a node to a slot of the node at `parentPath` (appended to lists). Returns the new node's path, or null. */
export function addChild(def: ProgramDef, parentPath: string, slot: string, node: PlainNode, blocks: Blocks, index?: number): string | null {
  const parent = nodeAt(def, parentPath);
  if (!isNode(parent)) return null;
  const ss = blocks[parent.block]?.slots[slot];
  if (!ss) return null;
  if (!ss.many) {
    parent[slot] = node;
    return childPath(parentPath, slot, null);
  }
  let list = parent[slot];
  if (!Array.isArray(list)) {
    list = [];
    parent[slot] = list;
  }
  const arr = list as unknown[];
  const i = index === undefined ? arr.length : Math.max(0, Math.min(arr.length, index));
  arr.splice(i, 0, node);
  return childPath(parentPath, slot, i);
}

/** Removes the node at a path (never the root). An emptied list is removed as well. */
export function removeAt(def: ProgramDef, path: string): boolean {
  const p = parentOf(def, path);
  if (!p || !own(p.node, p.step.slot)) return false;
  if (p.step.index === null) {
    delete p.node[p.step.slot];
    return true;
  }
  const list = p.node[p.step.slot];
  if (!Array.isArray(list) || p.step.index >= list.length) return false;
  list.splice(p.step.index, 1);
  if (list.length === 0) delete p.node[p.step.slot];
  return true;
}

/** Moves a node inside its list by `delta` places. Returns its new path, or null if it cannot move. */
export function moveAt(def: ProgramDef, path: string, delta: number): string | null {
  const p = parentOf(def, path);
  if (!p || p.step.index === null) return null;
  const list = p.node[p.step.slot];
  const i = p.step.index;
  const j = i + delta;
  if (!Array.isArray(list) || i >= list.length || j < 0 || j >= list.length) return null;
  const [item] = list.splice(i, 1);
  list.splice(j, 0, item);
  const steps = parsePath(path) as PathStep[];
  steps[steps.length - 1] = { slot: p.step.slot, index: j };
  return formatPath(steps);
}

/** Puts `node` at a path, replacing what is there (the root included). */
export function replaceAt(def: ProgramDef, path: string, node: unknown): boolean {
  if (path === "root") {
    def.root = node;
    return true;
  }
  const p = parentOf(def, path);
  if (!p) return false;
  if (p.step.index === null) {
    p.node[p.step.slot] = node;
    return true;
  }
  const list = p.node[p.step.slot];
  if (!Array.isArray(list) || p.step.index >= list.length) return false;
  list[p.step.index] = node;
  return true;
}

/** changeType on the node at a path, written back in place. */
export function changeTypeAt(def: ProgramDef, path: string, newId: string, blocks: Blocks): TypeChange | null {
  const old = nodeAt(def, path);
  if (old === undefined) return null;
  const r = changeType(old, newId, blocks);
  return replaceAt(def, path, r.node) ? r : null;
}

/** Calls `fn` for every block node of the tree, depth first, in the order of the definition. */
export function walkNodes(def: ProgramDef, fn: (node: PlainNode, path: string) => void): void {
  const visit = (v: unknown, path: string): void => {
    if (!isNode(v)) return;
    fn(v, path);
    for (const key of Object.keys(v)) {
      if (key === "block") continue;
      const x = v[key];
      if (Array.isArray(x)) x.forEach((k, i) => visit(k, childPath(path, key, i)));
      else if (isNode(x)) visit(x, childPath(path, key, null));
    }
  };
  if (isObject(def)) visit(def.root, "root");
}
