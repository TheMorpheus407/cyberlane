// Pure ProgramDef tree inspection & baseline diff helpers for the character-sheet shop.
import { DEFAULT_CATALOGUE, type ProgramDef } from "@cyberlane/sim";
import type { StepPair } from "./sheetPairs.ts";

export function readNodeAtPath(root: unknown, path: string): Record<string, unknown> | null {
  if (!path || path === "root") return typeof root === "object" && root !== null ? (root as Record<string, unknown>) : null;
  const stripped = path.startsWith("root.") ? path.slice(5) : path;
  let cur: unknown = root;
  for (const seg of stripped.split(".")) {
    if (typeof cur !== "object" || cur === null) return null;
    const m = /^([^[]+)(?:\[(\d+)\])?$/.exec(seg);
    if (!m) return null;
    cur = (cur as Record<string, unknown>)[m[1]];
    if (m[2] !== undefined) {
      if (!Array.isArray(cur)) return null;
      cur = cur[Number(m[2])];
    }
  }
  return typeof cur === "object" && cur !== null ? (cur as Record<string, unknown>) : null;
}

export function readFieldNumeric(def: ProgramDef, path: string, field: string): number | null {
  if (field === "proc") return typeof def.proc === "number" ? def.proc : 1;
  const node = readNodeAtPath(def.root, path);
  if (!node) return null;
  const dot = field.indexOf(".");
  if (dot < 0) {
    const val = node[field];
    return typeof val === "number" ? val : null;
  }
  const param = node[field.slice(0, dot)];
  const part = field.slice(dot + 1);
  if (typeof param === "number") return part === "flat" ? param : 0;
  if (typeof param === "object" && param !== null) {
    const v = (param as Record<string, unknown>)[part];
    return typeof v === "number" ? v : 0;
  }
  return null;
}

export function findTemplate(spell: ProgramDef): ProgramDef | null {
  const baseId = spell.id.replace(/-\d+$/, "");
  return DEFAULT_CATALOGUE.programs.find(p => p.id === spell.id || p.id === baseId)?.def ?? null;
}

export function stripOptionalDefaults(value: unknown): unknown {
  if (Array.isArray(value)) return value.map(stripOptionalDefaults);
  if (typeof value !== "object" || value === null) return value;
  const out: Record<string, unknown> = {};
  for (const key of Object.keys(value as Record<string, unknown>).sort()) {
    const v = (value as Record<string, unknown>)[key];
    if (v !== undefined) out[key] = stripOptionalDefaults(v);
  }
  return out;
}

export function countPrimaryDelta(spell: ProgramDef, template: ProgramDef, primary: StepPair | null): number {
  if (!primary) return 0;
  const cur = readFieldNumeric(spell, primary.path, primary.field);
  const base = readFieldNumeric(template, primary.path, primary.field);
  if (cur === null || base === null || cur === base) return 0;
  const stepProbe = primary.up ?? primary.down;
  if (!stepProbe) return 0;
  const probeProg = stepProbe.build.programs?.find(p => p.id === spell.id);
  const probeVal = probeProg ? readFieldNumeric(probeProg, primary.path, primary.field) : null;
  if (probeVal === null || probeVal === cur) return 0;
  const stepSize = Math.abs(probeVal - cur);
  const upIncreases = stepProbe.direction === "up" ? probeVal > cur : probeVal < cur;
  const moved = upIncreases ? cur - base : base - cur;
  if (moved <= 1e-6 || stepSize <= 1e-6) return 0;
  return Math.max(1, Math.round(moved / stepSize));
}

export function collectExistingRechargeNodes(spell: ProgramDef): { block: string; path: string }[] {
  const root = spell.root as Record<string, unknown>;
  const charges = root?.charges;
  if (!charges || typeof charges !== "object") return [];
  const sources = (charges as Record<string, unknown>).sources;
  if (!Array.isArray(sources)) return [];
  const out: { block: string; path: string }[] = [];
  for (let i = 0; i < sources.length; i++) {
    const src = sources[i];
    if (src && typeof src === "object" && typeof (src as { block?: unknown }).block === "string") {
      out.push({ block: (src as { block: string }).block, path: `root.charges.sources[${i}]` });
    }
  }
  return out;
}
