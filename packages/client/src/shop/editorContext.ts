import { type BlockSpec, type ProgramDef } from "@cyberlane/sim";
import { isNode, type Blocks, type PlainNode } from "./editorPrimitives.ts";
import { placeContext, type PlaceContext } from "./editorDefaults.ts";
import { formatPath, nodeAt, parsePath } from "./editorPaths.ts";
import { walkNodes } from "./editorEdits.ts";

/** Where a node stands: what its place gives it (as for a new block) and the block and slot it sits in. */
export function nodeContext(def: ProgramDef, path: string, blocks: Blocks): PlaceContext | null {
  const steps = parsePath(path);
  if (!steps || steps.length === 0) return null;
  const last = steps[steps.length - 1];
  return placeContext(def, formatPath(steps.slice(0, -1)), last.slot, blocks);
}

/** Durations that an always-on part ignores: what a passive or a toggle puts on directly lasts while it is on. */
const HELD_SECONDS = new Set(["st.buff", "st.debuff", "def.lifesteal", "cc.slow", "mob.haste", "stk.stack", "wld.zone"]);

function num(node: PlainNode, name: string, spec: BlockSpec | undefined): number | undefined {
  if (typeof node[name] === "number") return node[name] as number;
  const ps = spec?.params[name];
  return ps && ps.kind === "number" ? ps.def : undefined;
}

function str(node: PlainNode, name: string, spec: BlockSpec | undefined): string | undefined {
  if (typeof node[name] === "string") return node[name] as string;
  const ps = spec?.params[name];
  return ps && (ps.kind === "enum" || ps.kind === "key") ? ps.def : undefined;
}

/**
 * Parameters of the node at `path` that do nothing in the current combination, with the reason in plain words.
 * Keys are parameter names; "amount.perStack" and "amount.perMetre" name parts of a damage amount. The rules follow
 * the resolvers in packages/sim/src/programs/blocks (what they read, and when).
 */
export function inertParams(def: ProgramDef, path: string, blocks: Blocks): Map<string, string> {
  const out = new Map<string, string>();
  const node = nodeAt(def, path);
  if (!isNode(node)) return out;
  const spec = blocks[node.block];
  if (!spec) return out;
  const ctx = path === "root" ? null : nodeContext(def, path, blocks);
  const chain = ctx ? ctx.chain : [];
  // The distance a shot flew is known below a skillshot's hits and end; stacks below add, threshold or consume.
  const underShot = /\.(onHit|onEnd)\[/.test(path) && chain.indexOf("del.line") >= 0;
  const underStacks = /\.(onAdd|onThreshold|onConsume)\[/.test(path);
  switch (node.block) {
    case "dmg.direct":
    case "dmg.dot": {
      const pctOf = str(node, "pctOf", spec);
      if (pctOf === "none") {
        out.set("pct", 'Only with "Plus % of target Integrity" set.');
        out.set("pctCap", 'Only with "Plus % of target Integrity" set.');
      } else if ((num(node, "pct", spec) ?? 0) === 0) {
        out.set("pctCap", "The share is 0: there is nothing to cap.");
      }
      break;
    }
    case "cc.stun":
      if (!underShot) out.set("perMetre", "Only below a skillshot: it counts the metres the shot flew.");
      if (!underShot || (num(node, "perMetre", spec) ?? 0) === 0) out.set("maxSeconds", 'Only caps the extra time from "Extra per metre".');
      break;
    case "del.circle":
    case "wld.trap":
      if (ctx && !ctx.atCast) out.set("range", "Below another delivery it lies where that delivery hit; the range is not used.");
      break;
    case "del.delay":
      if ((num(node, "repeat", spec) ?? 1) <= 1) out.set("interval", "Only between runs; this timer runs once.");
      break;
    case "hit.pierce":
      if ((num(node, "max", spec) ?? 5) <= 1) out.set("falloff", "Only between units; with one unit the shot stops at the first.");
      break;
    case "stk.stack": {
      if (str(node, "op", spec) === "consume") {
        out.set("add", "Consuming adds no stacks.");
        out.set("seconds", "Consuming removes the stacks; nothing fades.");
        out.set("threshold", "Only for adding stacks.");
      }
      break;
    }
    case "act.channel": {
      const ticks = node.onTick;
      if (!Array.isArray(ticks) || ticks.length === 0) out.set("interval", 'Nothing runs "Every interval".');
      break;
    }
    case "st.buff":
    case "st.debuff":
      if (!underStacks) out.set("perStack", 'Only below "On each stack added", "When the threshold is reached" or "When consumed" of stacks.');
      break;
    default:
      break;
  }
  if (spec.params.amount?.kind === "amount") {
    if (!underShot) out.set("amount.perMetre", "Only below the hits of a skillshot: it counts the metres the shot flew.");
    if (!underStacks) out.set("amount.perStack", 'Only below "When the threshold is reached" or "When consumed" of stacks.');
  }
  // What an always-on part puts on directly lasts as long as the Program is on.
  if (ctx && HELD_SECONDS.has(node.block) && spec.params.seconds && ((chain[chain.length - 1] === "act.passive" && ctx.slot === "standing") || (chain[chain.length - 1] === "act.toggle" && ctx.slot === "while"))) {
    out.set("seconds", "Directly in the always-on part it lasts as long as the Program is on.");
  }
  return out;
}

/** True if the Program deals direct hits (the proc coefficient counts them); pulses of damage over time are not hits. */
export function hasDirectHits(def: ProgramDef): boolean {
  let hits = false;
  walkNodes(def, (n) => {
    if (n.block === "dmg.direct" || n.block === "dmg.execute") hits = true;
  });
  return hits;
}
