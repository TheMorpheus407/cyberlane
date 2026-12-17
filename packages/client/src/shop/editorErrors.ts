import { type BlockSpec, type ProgramDef } from "@cyberlane/sim";
import { isNode, type Blocks } from "./editorPrimitives.ts";
import { blockName, capitalize, lowerFirst, paramLabel, slotDoc, slotTitle, valueLabel } from "./editorLabels.ts";
import { nodeAt } from "./editorPaths.ts";

export interface ParsedError {
  /** Node path the message names, or null. */
  path: string | null;
  /** Block id the message names next to the path. */
  block: string | null;
  /** Program-level fields of the header. */
  field: "name" | "proc" | null;
  /** The message without the "Program "x": path (block): " prefix. */
  text: string;
}

const PREFIX = /^Program "[^"]*": /;
const AT = /^(root(?:\.[A-Za-z_][A-Za-z0-9_]*(?:\[\d+\])?)*)(?: \(([^()\s]+)\))?: ([\s\S]+)$/;

export function parseError(message: string): ParsedError {
  const text = String(message).replace(PREFIX, "");
  const m = AT.exec(text);
  if (m) return { path: m[1], block: m[2] ?? null, field: null, text: m[3] };
  const field = /^name must\b/.test(text) ? "name" : /^proc must\b/.test(text) ? "proc" : null;
  return { path: null, block: null, field, text };
}

/** Parameter or slot that a message (without its prefix) is about, if it names one of the block's. */
export function errorField(text: string, spec: BlockSpec | undefined): string | null {
  if (!spec) return null;
  const m = /^(?:parameter )?"([A-Za-z_][A-Za-z0-9_]*)"/.exec(text);
  if (!m) return null;
  return spec.params[m[1]] || spec.slots[m[1]] ? m[1] : null;
}

/** Rewords one compiler message (prefix already removed) in the editor's words. */
export function humanizeError(text: string, blockId: string | null, blocks: Blocks): string {
  const spec = blockId ? blocks[blockId] : undefined;
  const label = (name: string): string | null => {
    if (!spec) return null;
    if (spec.slots[name]) return slotTitle(spec.id, name);
    if (spec.params[name]) return paramLabel(spec.id, name);
    return null;
  };
  let t = text;
  // Slot messages in plain words.
  t = t.replace(/^"(\w+)" is missing \(([\s\S]*)\)$/, (all, name: string, doc: string) =>
    spec && spec.slots[name] ? `"${slotTitle(spec.id, name)}" is missing: ${lowerFirst(slotDoc(doc, blocks))}` : all,
  );
  t = t.replace(/^"(\w+)" must not be empty \(([\s\S]*)\)$/, (all, name: string, doc: string) =>
    spec && spec.slots[name] ? `"${slotTitle(spec.id, name)}" needs at least one entry: ${lowerFirst(slotDoc(doc, blocks))}` : all,
  );
  t = t.replace(/^parameter "(\w+)" is missing/, (all, name: string) => {
    const l = label(name);
    return l ? `"${l}" is missing` : all;
  });
  // "name" and "name: value" in quotes.
  t = t.replace(/"(\w+)(?:: (\w+))?"/g, (all, name: string, value: string | undefined) => {
    const l = label(name);
    if (!l) return all;
    return value === undefined ? `"${l}"` : `"${l}: ${valueLabel(value, name)}"`;
  });
  // Bare slot names in "something in then or else".
  t = t.replace(/\b(in|or) ([a-z]+)\b/g, (all, word: string, name: string) =>
    spec && spec.slots[name] ? `${word} "${slotTitle(spec.id, name)}"` : all,
  );
  // Bare camelCase names of slots, parameters and enum values: "onHit", "weaponPower".
  t = t.replace(/\b([a-z]+[A-Z][A-Za-z0-9]*)\b/g, (all, name: string) => {
    const l = label(name);
    if (l) return `"${l}"`;
    if (spec) for (const ps of Object.values(spec.params)) if (ps.kind === "enum" && ps.values.indexOf(name) >= 0) return valueLabel(name);
    return all;
  });
  // Block ids by their names.
  t = t.replace(/\b([a-z]{2,4}\.[a-z_]+)\b/g, (all, id: string) => (blocks[id] ? `"${blockName(id, blocks)}"` : all));
  return capitalize(t);
}

export interface PlacedError {
  path: string;
  /** Parameter or slot of the node the message is about. */
  field: string | null;
  text: string;
}

export interface Placement {
  nodes: PlacedError[];
  header: { field: "name" | "proc"; text: string }[];
  /** Messages without a node of the current tree: shown at the top. */
  top: string[];
}

/**
 * Sorts messages of compileProgram or checkBuild to the nodes they name. A path that no longer exists in `def` (or
 * names another block now) goes to the top, with the block's name in front.
 */
export function placeErrors(def: ProgramDef, errors: string[], blocks: Blocks): Placement {
  const out: Placement = { nodes: [], header: [], top: [] };
  for (const message of errors) {
    const p = parseError(message);
    if (p.field) {
      out.header.push({ field: p.field, text: humanizeError(p.text, null, blocks) });
      continue;
    }
    if (p.path) {
      const node = nodeAt(def, p.path);
      if (isNode(node) && (p.block === null || node.block === p.block)) {
        out.nodes.push({ path: p.path, field: errorField(p.text, blocks[node.block]), text: humanizeError(p.text, node.block, blocks) });
        continue;
      }
      const text = humanizeError(p.text, p.block, blocks);
      out.top.push(p.block ? `${blockName(p.block, blocks)}: ${text}` : text);
      continue;
    }
    out.top.push(humanizeError(p.text, null, blocks));
  }
  return out;
}
