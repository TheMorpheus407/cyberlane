import { BODY_SCALE_STATS, amountPartCap } from "@cyberlane/sim";
import type { Amount } from "@cyberlane/sim";
import { isFiniteNumber, isObject } from "./editorPrimitives.ts";
import { tidy } from "./editorNumbers.ts";

export interface AmountPart {
  key: string;
  label: string;
  /** Ratio of one of the owner's stats (shown as a percentage). */
  ratio: boolean;
}

export const AMOUNT_PARTS: AmountPart[] = [
  { key: "flat", label: "Flat", ratio: false },
  ...BODY_SCALE_STATS.map(({ key, label }) => ({ key, label, ratio: true })),
  { key: "perStack", label: "Per stack", ratio: false },
  { key: "perMetre", label: "Per metre travelled", ratio: false },
];

/** Largest value the compiler takes for one part of an amount: an engineering limit, amounts have no rule cap. */
export function amountCap(key: string): number {
  return amountPartCap(key as keyof Amount);
}

/** The parts of an amount as numbers (missing and illegal parts are 0). */
export function amountParts(v: unknown): Record<string, number> {
  const out: Record<string, number> = {};
  for (const p of AMOUNT_PARTS) out[p.key] = 0;
  if (isFiniteNumber(v)) out.flat = Math.max(0, v);
  else if (isObject(v)) for (const p of AMOUNT_PARTS) if (isFiniteNumber(v[p.key])) out[p.key] = Math.max(0, v[p.key] as number);
  return out;
}

/** The shortest plain form of an amount: a number if only the flat part is set, else the parts that are not 0. */
export function amountValue(parts: Record<string, number>): number | Record<string, number> {
  let scaled = false;
  for (const p of AMOUNT_PARTS) if (p.key !== "flat" && (parts[p.key] ?? 0) !== 0) scaled = true;
  if (!scaled) return parts.flat ?? 0;
  const out: Record<string, number> = {};
  for (const p of AMOUNT_PARTS) if ((parts[p.key] ?? 0) !== 0) out[p.key] = parts[p.key];
  return out;
}

/** "70 + 60% Compute" */
export function amountSummary(parts: Record<string, number>): string {
  const bits: string[] = [];
  for (const p of AMOUNT_PARTS) {
    const v = parts[p.key] ?? 0;
    if (p.key === "flat" || v === 0) continue;
    bits.push(p.ratio ? `${tidy(v * 100)}% ${p.label}` : `${tidy(v)} ${p.label.toLowerCase()}`);
  }
  return bits.length === 0 ? "" : `${tidy(parts.flat ?? 0)} + ${bits.join(" + ")}`;
}
