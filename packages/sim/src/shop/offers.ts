// Top-level shop catalogue views: all body stats, addable Programs/Daemons, full build catalogue, and step lookup.
import { MAX_AUGMENT_LEVEL } from "../content/statLimits.ts";
import type { PriceContext } from "../pricing/price.ts";
import { standingStats } from "../pricing/price.ts";
import type { BuildRequest } from "../systems/commands.ts";
import { innatePrograms } from "../systems/transaction.ts";
import type { CompiledShopBase } from "./format.ts";
import { compileShopBase, humanize, statValueOf, validateAddStep, validateAugmentStep } from "./format.ts";
import { applySellLockToStep, programCatalogueFromBase, removeProgramStep } from "./programSteps.ts";
import { fmtNum, tidyNumber } from "./scaling.ts";
import { freeProgramId } from "./tree.ts";
import type { BuildCatalogue, CatalogueData, CatalogueOptions, CatalogueStep, ProgramCatalogue, StatEntry, StepDirection } from "./types.ts";

function makeStatStep(base: CompiledShopBase, id: string, dir: StepDirection, data: CatalogueData, options?: CatalogueOptions): CatalogueStep | null {
  const stepId = `stat:${id}:${dir}`;
  if (base.onlyId !== undefined && stepId !== base.onlyId) return null;
  const aug = base.pc.rules.augments[id];
  if (!aug) return null;
  const level = base.augments[id] ?? 0;
  const nextLv = dir === "up" ? level + 1 : level - 1;
  if (nextLv < 0 || nextLv > MAX_AUGMENT_LEVEL) return null;
  const meta = data.stats[id] ?? { label: humanize(id), unit: "", group: "utility" as const };
  const value = tidyNumber(statValueOf(base.standing, aug.stat));
  const suffix = meta.unit ? ` ${meta.unit}` : "";
  const nextAug = { ...base.augments, [id]: nextLv };
  const nextStanding = standingStats(base.pc.rules, nextAug);
  const nextVal = tidyNumber(statValueOf(nextStanding, aug.stat));
  const step = validateAugmentStep(base, nextAug, {
    id: stepId,
    kind: "stat",
    direction: dir,
    label: meta.label,
    targetId: id,
    path: "",
    field: id,
    block: "",
    before: `${fmtNum(value)}${suffix}`,
    after: `${fmtNum(nextVal)}${suffix}`,
  });
  // Levels have no cap. A level up is not offered only where it would change nothing, so that the price of the
  // build does not move: the stat sits on its limit (a critical strike share of 100 %, the widest chassis the
  // map lets through) or so close to it that the step is worth less than a Credit.
  if (!step || (dir === "up" && step.cost < 1)) return null;
  const augLock = dir === "down" ? (options?.sellLockAugmentSeconds?.[id] ?? 0) : 0;
  return augLock > 0 ? applySellLockToStep(step, augLock) : step;
}

function statEntriesFromBase(base: CompiledShopBase, data: CatalogueData, options?: CatalogueOptions): StatEntry[] {
  const order = Object.keys(data.stats);
  const ids = base.pc.rules.augmentIds.slice().sort((a, b) => {
    const ia = order.indexOf(a);
    const ib = order.indexOf(b);
    if (ia >= 0 && ib >= 0) return ia - ib;
    if (ia >= 0) return -1;
    if (ib >= 0) return 1;
    return a.localeCompare(b);
  });
  const out: StatEntry[] = [];
  for (const id of ids) {
    const aug = base.pc.rules.augments[id];
    const meta = data.stats[id] ?? { label: humanize(id), unit: "", group: "utility" as const };
    const level = base.augments[id] ?? 0;
    const value = tidyNumber(statValueOf(base.standing, aug.stat));
    out.push({
      id,
      stat: aug.stat,
      label: meta.label,
      unit: meta.unit,
      group: meta.group,
      ...(meta.description !== undefined ? { description: meta.description } : {}),
      ...(meta.counterplay !== undefined ? { counterplay: meta.counterplay } : {}),
      ...(meta.tradeOff !== undefined ? { tradeOff: meta.tradeOff } : {}),
      level,
      maxLevel: aug.maxLevel,
      value,
      perLevel: aug.perLevel,
      up: makeStatStep(base, id, "up", data, options),
      down: makeStatStep(base, id, "down", data, options),
    });
  }
  return out;
}

function additionStepsFromBase(base: CompiledShopBase, data: CatalogueData): CatalogueStep[] {
  if (base.purchased.length >= base.pc.rules.programs.maxProgramsPerBuild) return [];
  const existingIds = (base.baseReq.programs ?? []).map((p) => p.id);
  const reserved = innatePrograms(base.pc.rules).map((p) => p.id);
  const out: CatalogueStep[] = [];
  for (const entry of data.programs) {
    const stepId = `add:${entry.id}`;
    if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
    const id = freeProgramId(entry.id, existingIds, reserved);
    const step = validateAddStep(base, entry.def, id, {
      id: stepId,
      kind: "programAdd",
      direction: "up",
      label: entry.name,
      targetId: entry.id,
      path: "",
      field: entry.id,
      block: "",
      before: "—",
      after: entry.summary,
      entryKind: entry.kind,
      entrySummary: entry.summary,
      ...(entry.family !== undefined ? { entryFamily: entry.family } : {}),
      ...(entry.description !== undefined ? { entryDescription: entry.description } : {}),
      ...(entry.counterplay !== undefined ? { entryCounterplay: entry.counterplay } : {}),
    });
    if (step) out.push(step);
  }
  return out;
}

/** Stat entries for every Augment defined in `pc.rules`, each with its step up and step down. */
export function statEntries(pc: PriceContext, build: BuildRequest, data: CatalogueData): StatEntry[] {
  const base = compileShopBase(pc, build);
  return base ? statEntriesFromBase(base, data) : [];
}

/** All active starters and attack passives that can be added to `build`. */
export function additionSteps(pc: PriceContext, build: BuildRequest, data: CatalogueData): CatalogueStep[] {
  const base = compileShopBase(pc, build);
  return base ? additionStepsFromBase(base, data) : [];
}

/** Full catalogue for a build: all stats, all equipped Programs with their steps, and all addable Programs/Daemons. */
export function buildCatalogue(pc: PriceContext, build: BuildRequest, data: CatalogueData, options?: CatalogueOptions): BuildCatalogue {
  const base = compileShopBase(pc, build);
  if (!base) return { price: 0, standing: standingStats(pc.rules, {}), stats: [], programs: [], additions: [], steps: [] };
  const stats = statEntriesFromBase(base, data, options);
  const additions = additionStepsFromBase(base, data);
  const programs: ProgramCatalogue[] = [];
  for (let i = 0; i < base.purchased.length; i++) {
    const pcEntry = programCatalogueFromBase(base, i, data, options);
    if (pcEntry) programs.push(pcEntry);
  }
  const steps: CatalogueStep[] = [];
  for (const s of stats) {
    if (s.up) steps.push(s.up);
    if (s.down) steps.push(s.down);
  }
  for (const a of additions) steps.push(a);
  for (const p of programs) for (const st of p.steps) steps.push(st);
  return { price: base.basePrice, standing: base.standing, stats, programs, additions, steps };
}

/** Finds and validates one step by its stable id (compiles base once, prices only the requested candidate). */
export function findStep(
  pc: PriceContext,
  build: BuildRequest,
  stepId: string,
  data: CatalogueData,
  options?: CatalogueOptions,
): CatalogueStep | null {
  if (stepId.startsWith("stat:")) {
    const rest = stepId.slice("stat:".length);
    const colon = rest.lastIndexOf(":");
    if (colon <= 0) return null;
    const id = rest.slice(0, colon);
    const dir = rest.slice(colon + 1);
    if (dir !== "up" && dir !== "down") return null;
    const base = compileShopBase(pc, build, stepId);
    return base ? makeStatStep(base, id, dir, data, options) : null;
  }
  if (stepId.startsWith("add:")) {
    const base = compileShopBase(pc, build, stepId);
    if (!base) return null;
    return additionStepsFromBase(base, data)[0] ?? null;
  }
  if (stepId.startsWith("remove:")) {
    const progId = stepId.slice("remove:".length);
    const base = compileShopBase(pc, build, stepId);
    if (!base) return null;
    const idx = base.purchased.findIndex((p) => p.id === progId);
    const step = idx >= 0 ? removeProgramStep(base, idx) : null;
    return step ? applySellLockToStep(step, options?.sellLockSeconds?.[progId] ?? 0) : null;
  }
  if (stepId.startsWith("prog:")) {
    const rest = stepId.slice("prog:".length);
    const colon = rest.indexOf(":");
    if (colon <= 0) return null;
    const progId = rest.slice(0, colon);
    const base = compileShopBase(pc, build, stepId);
    if (!base) return null;
    const idx = base.purchased.findIndex((p) => p.id === progId);
    if (idx < 0) return null;
    return programCatalogueFromBase(base, idx, data, options)?.steps.find((s) => s.id === stepId) ?? null;
  }
  return null;
}
