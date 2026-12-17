import { type ProgramDef } from "@cyberlane/sim";
import { isNode, isObject, own, type PlainNode } from "./editorPrimitives.ts";

export interface PathStep {
  slot: string;
  /** Position in a list slot, or null for a single slot. */
  index: number | null;
}

const STEP_PATTERN = /^([A-Za-z_][A-Za-z0-9_]*)(?:\[(\d+)\])?$/;

/** "root.do[0].onHit[1]" -> [{ do, 0 }, { onHit, 1 }]; null if it is not a path. */
export function parsePath(path: string): PathStep[] | null {
  const parts = path.split(".");
  if (parts[0] !== "root") return null;
  const out: PathStep[] = [];
  for (let i = 1; i < parts.length; i++) {
    const m = STEP_PATTERN.exec(parts[i]);
    if (!m) return null;
    out.push({ slot: m[1], index: m[2] === undefined ? null : Number(m[2]) });
  }
  return out;
}

export function formatPath(steps: PathStep[]): string {
  return ["root", ...steps.map((s) => (s.index === null ? s.slot : `${s.slot}[${s.index}]`))].join(".");
}

export function childPath(parent: string, slot: string, index: number | null): string {
  return index === null ? `${parent}.${slot}` : `${parent}.${slot}[${index}]`;
}

/** The value at a path, or undefined if there is nothing there. */
export function nodeAt(def: ProgramDef, path: string): unknown {
  const steps = parsePath(path);
  if (!steps || !isObject(def)) return undefined;
  let cur: unknown = def.root;
  for (const s of steps) {
    if (!isObject(cur) || !own(cur, s.slot)) return undefined;
    const v = cur[s.slot];
    if (s.index === null) {
      if (Array.isArray(v)) return undefined;
      cur = v;
    } else {
      if (!Array.isArray(v) || s.index >= v.length) return undefined;
      cur = v[s.index];
    }
  }
  return cur;
}

interface Parent {
  node: PlainNode;
  step: PathStep;
}

export function parentOf(def: ProgramDef, path: string): Parent | null {
  const steps = parsePath(path);
  if (!steps || steps.length === 0) return null;
  const step = steps[steps.length - 1];
  const node = nodeAt(def, formatPath(steps.slice(0, -1)));
  return isNode(node) ? { node, step } : null;
}
