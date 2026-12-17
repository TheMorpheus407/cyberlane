// Pure scaling utilities: normalising Amount parts, universal parameter scaling steps, evaluating against
// standing stats, and formatting readable breakdowns such as "20 + 50% Weapon power = 45" or
// "3 s + 0.1 s per m Attack range = 3.6 s" for shops, tooltips, and Lua scripts.
import type { BodyScaleStatSpec } from "../programs/scaling.ts";
import {
  AMOUNT_KEYS,
  BODY_SCALE_MAP,
  BODY_SCALE_STATS,
  amountPartMax,
  capAmountScaled,
  emptyAmount,
  isScalableNumberParam,
  readStandingStat,
  scaleCoeffMax,
  scaledParamCap,
} from "../programs/scaling.ts";
import type { Amount, BodyScaleKey, CNode, CompiledProgram, NodeScaleMap, ParamSpec, Standing } from "../programs/types.ts";
import type {
  AmountBreakdown,
  AmountScaleKey,
  AmountTermView,
  CatalogueData,
  ProgramAmountView,
  ProgramValueView,
  ValueBreakdown,
  ValueTermView,
} from "./types.ts";

export interface AmountPartSpec {
  key: keyof Amount;
  label: string;
  /** True for same-dimension points ratios displayed as percentages (Weapon power, Compute, Max integrity, etc.). */
  ratio: boolean;
  /** True for any of the 23 body stats (contributes directly to the standing-stat total). */
  bodyStat: boolean;
  /** Unit of the scaled body stat when `ratio` is false (e.g. "/s", "m", "m/s", "%"). */
  unit: string;
}

export const AMOUNT_PART_SPECS: readonly AmountPartSpec[] = AMOUNT_KEYS.map((key): AmountPartSpec => {
  if (key === "flat") return { key, label: "Flat", ratio: false, bodyStat: false, unit: "" };
  if (key === "perStack") return { key, label: "Per stack", ratio: false, bodyStat: false, unit: "" };
  if (key === "perMetre") return { key, label: "Per metre", ratio: false, bodyStat: false, unit: "" };
  const s = BODY_SCALE_MAP[key];
  return { key, label: s.label, ratio: s.dim === "points", bodyStat: true, unit: s.unit };
});

const NICE_STEPS = [
  0.00001, 0.00002, 0.00005,
  0.0001, 0.0002, 0.0005,
  0.001, 0.002, 0.005,
  0.01, 0.02, 0.05,
  0.1, 0.2, 0.5,
  1, 2, 5,
  10, 20, 50,
  100, 200, 500,
  1000, 2000, 5000,
];

/** Removes binary floating-point noise deterministically without forbidden Math methods. */
export function tidyNumber(v: number): number {
  const r = Math.round(v * 1000000) / 1000000;
  return r === 0 ? 0 : r;
}

/** Formats a number to at most two decimal places with trailing zeros trimmed. */
export function fmtNum(v: number): string {
  const r = Math.round(v * 100) / 100;
  return r === 0 ? "0" : String(r);
}

/** Formats a number to at most four decimal places with trailing zeros trimmed (for small scaling coefficients). */
export function fmtTrim(v: number): string {
  const r = Math.round(v * 10000) / 10000;
  return r === 0 ? "0" : String(r);
}

/** Formats a ratio as a percentage ("50%", "2.5%"). */
export function fmtPct(v: number): string {
  return `${fmtNum(v * 100)}%`;
}

function fmtPctTrim(v: number): string {
  return `${fmtTrim(v * 100)}%`;
}

function fmtParamVal(v: number, unit: string, precise = false): string {
  const f = precise ? fmtTrim : fmtNum;
  if (unit.startsWith("share")) return `${f(v * 100)}%${unit.slice(5)}`;
  if (unit === "degrees") return `${f(v)}°`;
  return unit ? `${f(v)} ${unit}` : f(v);
}

/** Compiler upper bound for a single part of an Amount parameter. */
export function amountPartCap(key: keyof Amount): number {
  return amountPartMax(key);
}

/** Normalises a raw number or object into a complete Amount record. */
export function amountPartsOf(raw: unknown): Amount {
  const out = emptyAmount();
  if (typeof raw === "number" && raw === raw && raw !== Infinity && raw !== -Infinity) {
    out.flat = Math.max(0, raw);
    return out;
  }
  if (typeof raw === "object" && raw !== null && !Array.isArray(raw)) {
    const src = raw as Record<string, unknown>;
    for (const key of AMOUNT_KEYS) {
      const x = src[key];
      if (typeof x === "number" && x === x && x !== Infinity && x !== -Infinity) out[key] = Math.max(0, x);
    }
  }
  return out;
}

/** Shortest valid JSON representation of an Amount (plain number if unscaled, object of non-zero parts otherwise). */
export function compactAmount(parts: Amount): number | Record<string, number> {
  let hasExtra = false;
  for (const key of AMOUNT_KEYS) {
    if (key !== "flat" && parts[key] !== 0) hasExtra = true;
  }
  if (!hasExtra) return tidyNumber(parts.flat);
  const out: Record<string, number> = {};
  for (const key of AMOUNT_KEYS) {
    const v = tidyNumber(parts[key]);
    if (v !== 0) out[key] = v;
  }
  return out;
}

/** Formats one Amount scaling term cleanly ("30% Weapon power", "2 per /s Fire rate", "5 per stack"). */
export function formatAmountPartShort(spec: AmountPartSpec, coeff: number): string {
  if (spec.ratio) return fmtPct(coeff);
  if (coeff === 0) return "0";
  if (spec.bodyStat && spec.unit) return `${fmtTrim(coeff)} per ${spec.unit}`;
  return fmtNum(coeff);
}

function formatAmountTerm(spec: AmountPartSpec, coeff: number): string {
  if (spec.ratio) return `${fmtPct(coeff)} ${spec.label}`;
  if (spec.bodyStat && spec.unit) return `${fmtTrim(coeff)} per ${spec.unit} ${spec.label}`;
  return `${fmtNum(coeff)} ${spec.label.toLowerCase()}`;
}

/** True when a numeric parameter and a body stat share the same physical dimension (shown as a percentage ratio). */
export function isSameDimScale(paramUnit: string, statSpec: BodyScaleStatSpec): boolean {
  if ((paramUnit === "points" || paramUnit === "Integrity" || paramUnit === "damage") && statSpec.dim === "points") return true;
  if (paramUnit === "m" && statSpec.dim === "length") return true;
  if (paramUnit === "m/s" && statSpec.dim === "speed") return true;
  if (paramUnit === "/s" && statSpec.dim === "rate") return true;
  return false;
}

/** Short coefficient label for a numeric-parameter scaling step's `before`/`after` fields ("0%", "10%", "0.1 s per m"). */
export function formatScaleShort(coeff: number, paramUnit: string, statSpec: BodyScaleStatSpec): string {
  if (isSameDimScale(paramUnit, statSpec)) return coeff === 0 ? "0%" : fmtPctTrim(coeff);
  if (coeff === 0) return "0";
  if (statSpec.dim === "points") return `${fmtParamVal(coeff * 100, paramUnit, true)} per 100`;
  return `${fmtParamVal(coeff, paramUnit, true)} per ${statSpec.unit}`;
}

/** Full scaling term for a numeric-parameter breakdown ("10% Attack range", "0.1 s per m Attack range", "5% per 100 Compute"). */
export function formatScaleTerm(coeff: number, paramUnit: string, statSpec: BodyScaleStatSpec): string {
  if (isSameDimScale(paramUnit, statSpec)) return `${fmtPctTrim(coeff)} ${statSpec.label}`;
  if (statSpec.dim === "points") return `${fmtParamVal(coeff * 100, paramUnit, true)} per 100 ${statSpec.label}`;
  return `${fmtParamVal(coeff, paramUnit, true)} per ${statSpec.unit} ${statSpec.label}`;
}

/** Picks a clean, dimensionally sensible catalogue step size for scaling `blockId.key` from `statKey`. */
export function paramScaleStep(
  blockId: string,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  p: Record<string, unknown>,
  statKey: BodyScaleKey,
  paramStep?: number,
): number {
  const cap = scaledParamCap(blockId, key, ps, p);
  const span = Math.max(1e-6, cap - ps.min);
  const ref = BODY_SCALE_MAP[statKey].ref;
  const maxCoeff = scaleCoeffMax(blockId, key, ps, statKey, p);
  const targetAtRef = Math.max(span * 0.03, (paramStep ?? span * 0.05) * 0.4);
  const raw = targetAtRef / Math.max(0.1, ref);
  let chosen = NICE_STEPS[NICE_STEPS.length - 1];
  for (let i = 0; i < NICE_STEPS.length; i++) {
    if (NICE_STEPS[i] >= raw) {
      chosen = NICE_STEPS[i];
      break;
    }
  }
  return Math.min(maxCoeff, chosen);
}

/**
 * Evaluates an Amount against standing stats and formats it for display:
 * e.g. `{ flat: 20, weaponPower: 0.5 }` at 50 Weapon power -> `"20 + 50% Weapon power = 45"`,
 * or `{ flat: 12, fireRate: 2, attackRange: 0.5 }` -> `"12 + 2 per /s Fire rate + 0.5 per m Attack range = 17"`.
 */
export function describeAmount(raw: unknown, standing: Standing, max = 5000): AmountBreakdown {
  const a = amountPartsOf(raw);
  const terms: AmountTermView[] = [];
  let scaledRaw = 0;
  let hasStatScaling = false;
  for (const part of AMOUNT_PART_SPECS) {
    if (part.key === "flat") continue;
    const coeff = a[part.key];
    if (coeff === 0) continue;
    const key = part.key as AmountScaleKey;
    const statValue = part.bodyStat ? readStandingStat(standing, key as BodyScaleKey) : 0;
    const contribution = part.bodyStat ? coeff * statValue : 0;
    if (part.bodyStat) {
      scaledRaw += contribution;
      hasStatScaling = true;
    }
    const unitText = formatAmountTerm(part, coeff);
    terms.push({ key, label: part.label, coefficient: coeff, ratio: part.ratio, unitText, statValue, contribution });
  }
  const statTotal = a.flat + capAmountScaled(a, scaledRaw, max);
  const bits: string[] = [];
  if (a.flat > 0 || terms.length === 0) bits.push(fmtNum(a.flat));
  for (const t of terms) bits.push(t.unitText ?? `${fmtNum(t.coefficient)} ${t.label.toLowerCase()}`);
  const expr = bits.join(" + ");
  const text = hasStatScaling ? `${expr} = ${fmtNum(statTotal)}` : expr;
  return { flat: a.flat, terms, total: tidyNumber(statTotal), hasScaling: hasStatScaling, text };
}

/** Evaluates any valued parameter (Amount or scalable numeric parameter) against standing stats into a unified ValueBreakdown. */
export function describeValue(
  blockId: string,
  key: string,
  ps: ParamSpec,
  p: Record<string, unknown>,
  scales: NodeScaleMap | undefined,
  standing: Standing,
): ValueBreakdown {
  if (ps.kind === "amount") {
    const ab = describeAmount(p[key], standing, ps.max);
    const unit = blockId === "dmg.dot" ? "/s" : "";
    const terms: ValueTermView[] = ab.terms.map((t) => ({
      key: t.key,
      label: t.label,
      coefficient: t.coefficient,
      unitText: t.unitText ?? `${fmtNum(t.coefficient)} ${t.label.toLowerCase()}`,
      statValue: t.statValue,
      statUnit: t.key === "perStack" || t.key === "perMetre" ? "" : BODY_SCALE_MAP[t.key].unit,
      contribution: tidyNumber(t.contribution),
    }));
    const baseText = unit ? `${fmtNum(ab.flat)}${unit}` : fmtNum(ab.flat);
    const bits: string[] = [];
    if (ab.flat > 0 || terms.length === 0) bits.push(baseText);
    for (const t of terms) bits.push(t.unitText);
    const expr = bits.join(" + ");
    const totalText = unit ? `${fmtNum(ab.total)}${unit}` : fmtNum(ab.total);
    const text = ab.hasScaling ? `${expr} = ${totalText}` : expr;
    return {
      base: ab.flat,
      unit,
      terms,
      unclamped: ab.total,
      total: ab.total,
      max: ps.max,
      capped: false,
      hasScaling: ab.hasScaling,
      text,
    };
  }
  if (ps.kind !== "number") {
    return { base: 0, unit: "", terms: [], unclamped: 0, total: 0, max: 0, capped: false, hasScaling: false, text: "" };
  }
  const base = typeof p[key] === "number" ? (p[key] as number) : (ps.def ?? ps.min);
  const cap = scaledParamCap(blockId, key, ps, p, base);
  const scaleEntry = scales?.[key];
  const terms: ValueTermView[] = [];
  let sum = base;
  if (scaleEntry) {
    for (let i = 0; i < BODY_SCALE_STATS.length; i++) {
      const s = BODY_SCALE_STATS[i];
      const coeff = scaleEntry[s.key];
      if (coeff === undefined || coeff <= 0) continue;
      const statValue = readStandingStat(standing, s.key);
      const contribution = coeff * statValue;
      sum += contribution;
      terms.push({
        key: s.key,
        label: s.label,
        coefficient: coeff,
        unitText: formatScaleTerm(coeff, ps.unit, s),
        statValue,
        statUnit: s.unit,
        contribution: tidyNumber(contribution),
      });
    }
  }
  const unclamped = tidyNumber(sum);
  let total = Math.min(cap, Math.max(ps.min, unclamped));
  if (ps.integer) total = Math.round(total);
  total = tidyNumber(total);
  const capped = unclamped > cap + 1e-9;
  const baseText = fmtParamVal(base, ps.unit);
  const hasScaling = terms.length > 0;
  let text = baseText;
  if (hasScaling) {
    const expr = `${baseText} + ${terms.map((t) => t.unitText).join(" + ")}`;
    text = `${expr} = ${fmtParamVal(total, ps.unit)}${capped ? " (max)" : ""}`;
  }
  return { base, unit: ps.unit, terms, unclamped, total, max: cap, capped, hasScaling, text };
}

function labelForValue(blockId: string, key: string, ps: ParamSpec, data?: CatalogueData): string {
  if (ps.kind === "amount") {
    if (blockId === "dmg.direct") return "Damage";
    if (blockId === "dmg.dot") return "Damage/s";
    if (blockId === "def.heal") return "Heal";
    if (blockId === "def.shield") return "Shield";
    return key === "damage" ? "Damage" : "Amount";
  }
  const known = data?.paramSteps[`${blockId}.${key}`]?.label;
  if (known) return known;
  const spaced = key
    .replace(/_/g, " ")
    .replace(/([a-z0-9])([A-Z])/g, "$1 $2")
    .toLowerCase()
    .trim();
  return spaced.charAt(0).toUpperCase() + spaced.slice(1);
}

/** Collects resolved Amount breakdowns for every Amount parameter in a compiled Program. */
export function programAmounts(prog: CompiledProgram, standing: Standing): ProgramAmountView[] {
  const out: ProgramAmountView[] = [];
  for (const n of prog.nodes) {
    for (const param of Object.keys(n.spec.params)) {
      if (n.spec.params[param].kind !== "amount") continue;
      out.push({ path: n.path, block: n.block, param, breakdown: describeAmount(n.p[param], standing) });
    }
  }
  return out;
}

/** Collects resolved ValueBreakdowns for every Amount and scalable numeric parameter in a compiled Program. */
export function programValues(prog: CompiledProgram, standing: Standing, data?: CatalogueData): ProgramValueView[] {
  const out: ProgramValueView[] = [];
  for (const n of prog.nodes) {
    const inHeld = (n.path.startsWith("root.standing[") || n.path.startsWith("root.while[")) && n.chain.indexOf("wld.zone") < 0;
    for (const param of Object.keys(n.spec.params)) {
      const ps = n.spec.params[param];
      if (ps.kind === "amount") {
        out.push({
          path: n.path,
          block: n.block,
          param,
          label: labelForValue(n.block, param, ps, data),
          breakdown: describeValue(n.block, param, ps, n.p, n.scales, standing),
        });
      } else if (isScalableNumberParam(n.block, n.spec.category, param, ps, n.p, n.atCast, inHeld)) {
        out.push({
          path: n.path,
          block: n.block,
          param,
          label: labelForValue(n.block, param, ps, data),
          breakdown: describeValue(n.block, param, ps, n.p, n.scales, standing),
        });
      }
    }
  }
  return out;
}

/** Builds a canonical plain `scale` object (sorted keys, zero entries omitted), or undefined if empty. */
export function canonicalScaleJson(scales: NodeScaleMap | undefined): Record<string, Record<string, number>> | undefined {
  if (!scales) return undefined;
  const out: Record<string, Record<string, number>> = {};
  let any = false;
  for (const pName of Object.keys(scales).sort()) {
    const entry = scales[pName];
    if (!entry) continue;
    const eOut: Record<string, number> = {};
    let eAny = false;
    for (let i = 0; i < BODY_SCALE_STATS.length; i++) {
      const sk = BODY_SCALE_STATS[i].key;
      const v = entry[sk];
      if (v !== undefined && v > 0) {
        eOut[sk] = tidyNumber(v);
        eAny = true;
      }
    }
    if (eAny) {
      out[pName] = eOut;
      any = true;
    }
  }
  return any ? out : undefined;
}

/** Convenience re-export helper for describing a single CNode parameter directly. */
export function describeNodeValue(n: CNode, key: string, standing: Standing): ValueBreakdown {
  const ps = n.spec.params[key];
  if (!ps) return { base: 0, unit: "", terms: [], unclamped: 0, total: 0, max: 0, capped: false, hasScaling: false, text: "" };
  return describeValue(n.block, key, ps, n.p, n.scales, standing);
}
