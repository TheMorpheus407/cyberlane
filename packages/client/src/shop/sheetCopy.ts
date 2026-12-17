// Generic labels, player-facing families (matching docs/rules/buyable.md), one-sentence descriptions,
// and counterplay lines derived directly from @cyberlane/sim BLOCKS and DEFAULT_CATALOGUE.
import { BLOCKS, DEFAULT_CATALOGUE, type CatalogueFamily, type CompiledProgram } from "@cyberlane/sim";
import { programFocus } from "../programs/focus.ts";
import { plainText, type Blocks } from "./editorModel.ts";

export type ShopFamily = CatalogueFamily | "other";

export interface FamilyMeta {
  id: ShopFamily;
  label: string;
  shortLabel: string;
}

export const FAMILY_ORDER: readonly FamilyMeta[] = [
  { id: "damage", label: "Damage", shortLabel: "Damage" },
  { id: "control", label: "Control", shortLabel: "Control" },
  { id: "protection", label: "Protection", shortLabel: "Protect" },
  { id: "mobility", label: "Mobility", shortLabel: "Mobility" },
  { id: "vision", label: "Vision & stealth", shortLabel: "Vision" },
  { id: "summons", label: "Summons & terrain", shortLabel: "Summons" },
  { id: "signature", label: "Signature", shortLabel: "Signature" },
  { id: "conditions", label: "Triggers & timing", shortLabel: "Timing" },
  { id: "other", label: "Other", shortLabel: "Other" },
];

export interface CopyInfo {
  summary: string;
  counterplay: string;
}

const SIGNATURE_BLOCKS = new Set([
  "def.revive",
  "def.rewind",
  "cc.time_stop",
  "cc.banish",
  "frm.stance",
  "st.steal",
  "cd.reset",
]);

const DISTINCTIVE_DELIVERY_BLOCKS = new Set([
  "del.split",
  "del.chain",
  "del.attack",
  "hit.bounce",
  "hit.stick",
  "hit.return",
]);

/** Picks the defining mechanic block of a compiled Program (signature > action > non-generic effect > distinctive delivery > damage). */
export function primaryProgramBlock(compiled: CompiledProgram | null): string | null {
  if (!compiled) return null;
  for (const n of compiled.nodes) {
    if (SIGNATURE_BLOCKS.has(n.block)) return n.block;
  }
  for (const n of compiled.nodes) {
    if (n.spec.category === "action") return n.block;
  }
  for (const n of compiled.nodes) {
    if (n.spec.category === "effect" && n.block !== "dmg.direct") return n.block;
  }
  for (const n of compiled.nodes) {
    if (DISTINCTIVE_DELIVERY_BLOCKS.has(n.block) || n.spec.axis === "wld" || n.spec.axis === "ter") return n.block;
  }
  for (const n of compiled.nodes) {
    if (n.spec.category === "effect") return n.block;
  }
  return programFocus(compiled).block;
}

export function familyMeta(id: ShopFamily): FamilyMeta {
  return FAMILY_ORDER.find(f => f.id === id) ?? FAMILY_ORDER[FAMILY_ORDER.length - 1];
}

const additions = new Map(DEFAULT_CATALOGUE.additions.map(rule => [rule.id, rule]));

export function describeBlock(block: string, blocks: Blocks = BLOCKS): CopyInfo {
  const spec = blocks[block];
  return { summary: plainText(spec?.summary ?? "", block, blocks), counterplay: spec?.counterplay ?? "" };
}

export function additionInfo(step: { id: string; block: string }): { family: ShopFamily; copy: CopyInfo } {
  const rule = additions.get(step.id.split(":add:").at(-1) ?? "");
  if (rule) return {
    family: rule.family ?? "other", copy: { summary: rule.description ?? "", counterplay: rule.counterplay ?? "" },
  };
  return { family: "conditions", copy: describeBlock(step.block) };
}

export function describeStep(
  step: { block: string; field: string },
): CopyInfo {
  const copy = describeBlock(step.block);
  const doc = BLOCKS[step.block]?.params[step.field.split(".")[0]]?.doc;
  if (doc) copy.summary = plainText(doc, step.block, BLOCKS);
  return copy;
}
