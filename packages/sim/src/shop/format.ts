// Shared formatting, incremental validation, and build-editing helpers for the shop catalogue.
import type { Rules } from "../content/rules.ts";
import type { PriceBreakdown, PriceBuildCache, PriceContext } from "../pricing/price.ts";
import { createPriceCache, priceBuild } from "../pricing/price.ts";
import { BLOCKS } from "../programs/registry.ts";
import { MAX_BUILD_SCALE_PARTS, countNodeScaleParts, countProgramScaleParts } from "../programs/scaling.ts";
import type { Amount, BlockSpec, CNode, CompiledProgram, NodeScaleMap, ParamSpec, ProgramDef, ScaleKey, Standing } from "../programs/types.ts";
import { checkBuild, compileLeafParams, compileProgram, expansion } from "../programs/validate.ts";
import type { BuildRequest } from "../systems/commands.ts";
import { innatePrograms, normaliseBuild } from "../systems/transaction.ts";
import { fmtNum, fmtPct } from "./scaling.ts";
import type { CatalogueData, CatalogueFamily, CatalogueStep, ParamStepRule, StepDirection, StepKind } from "./types.ts";

export interface CandidateMeta {
  id: string;
  kind: StepKind;
  direction: StepDirection;
  label: string;
  targetId: string;
  path: string;
  field: string;
  block: string;
  before: string;
  after: string;
  resolvedBefore?: string;
  resolvedAfter?: string;
  scalesParam?: string;
  scaleStat?: ScaleKey;
  program?: ProgramDef;
  entryKind?: "active" | "passive";
  entrySummary?: string;
  entryFamily?: CatalogueFamily;
  entryDescription?: string;
  entryCounterplay?: string;
}

/** Pre-compiled build shared across all candidate steps in one catalogue or lookup call. */
export interface CompiledShopBase {
  pc: PriceContext;
  augments: Record<string, number>;
  /** Full compiled list (purchased followed by innate), matching `normaliseBuild`. */
  allPrograms: CompiledProgram[];
  /** Purchased Programs only, in exact `baseReq.programs` order. */
  purchased: CompiledProgram[];
  /** Reusable scratch copy of `purchased` for zero-allocation single-Program replacement pricing. */
  workPurchased: CompiledProgram[];
  /** Innate Programs appended after purchased ones. */
  innate: CompiledProgram[];
  baseReq: BuildRequest;
  basePrice: number;
  standing: Standing;
  breakdown: PriceBreakdown;
  reservedIds: Set<string>;
  /** Memoizes unchanged per-Program Pass 1/Pass 2 pricing across all steps of this catalogue call. */
  priceCache: PriceBuildCache;
  /** Total body-stat scaling parts across all equipped Programs in `baseReq`. */
  totalScaleParts: number;
  /** When set (`findStep`), skip compilation and pricing for every step id other than this one. */
  onlyId?: string;
}

const templateCompileCache = new WeakMap<Rules, WeakMap<ProgramDef, CompiledProgram | null>>();

function compileCachedTemplate(rules: Rules, def: ProgramDef): CompiledProgram | null {
  let byDef = templateCompileCache.get(rules);
  if (!byDef) {
    byDef = new WeakMap();
    templateCompileCache.set(rules, byDef);
  }
  const hit = byDef.get(def);
  if (hit !== undefined) return hit;
  const r = compileProgram(def, BLOCKS, rules.programs);
  const compiled = r.program;
  byDef.set(def, compiled);
  return compiled;
}

export function compileShopBase(pc: PriceContext, build: BuildRequest, onlyId?: string): CompiledShopBase | null {
  const norm = normaliseBuild(pc.rules, build);
  if ("reason" in norm) return null;
  const priceCache = createPriceCache();
  const breakdown = priceBuild(pc, norm.augments, norm.programs, [], priceCache);
  priceCache.recording = false;
  const purchased: CompiledProgram[] = [];
  const innate: CompiledProgram[] = [];
  for (const p of norm.programs) {
    if (p.innate === true) innate.push(p);
    else purchased.push(p);
  }
  const reservedIds = new Set<string>();
  for (const p of innatePrograms(pc.rules)) reservedIds.add(p.id);
  const baseReq = canonicalRequest(norm.augments, norm.programs);
  let totalScaleParts = 0;
  for (let i = 0; i < norm.programs.length; i++) totalScaleParts += countProgramScaleParts(norm.programs[i].nodes);
  return {
    pc,
    augments: norm.augments,
    allPrograms: norm.programs,
    purchased,
    workPurchased: purchased.slice(),
    innate,
    baseReq,
    basePrice: breakdown.total,
    standing: breakdown.standing,
    breakdown,
    reservedIds,
    priceCache,
    totalScaleParts,
    onlyId,
  };
}

export function statValueOf(standing: Standing, stat: string): number {
  if (stat === "attackDamage") return standing.weaponPower;
  if (stat === "attacksPerSecond") return standing.fireRate;
  if (stat === "attackRange") return standing.attackRange;
  if (stat === "projectileSpeed") return standing.projectileSpeed;
  if (stat === "critChance") return standing.critChance;
  if (stat === "lifesteal") return standing.lifesteal;
  if (stat === "kineticPen") return standing.kineticPen;
  if (stat === "techPen") return standing.techPen;
  if (stat === "integrity") return standing.integrity;
  if (stat === "regen") return standing.regen;
  if (stat === "plating") return standing.plating;
  if (stat === "firewall") return standing.firewall;
  if (stat === "radius") return standing.radius;
  if (stat === "resilience") return standing.resilience;
  if (stat === "healPower") return standing.healPower;
  if (stat === "moveSpeed") return standing.moveSpeed;
  if (stat === "visionRange") return standing.visionRange;
  if (stat === "compute") return standing.compute;
  if (stat === "bandwidth") return standing.bandwidth;
  if (stat === "bandwidthRegen") return standing.bandwidthRegen;
  if (stat === "energy") return standing.energy;
  if (stat === "energyRegen") return standing.energyRegen;
  if (stat === "rechargeHaste") return standing.rechargeHaste;
  return 0;
}

export function humanize(id: string): string {
  const spaced = id
    .replace(/_/g, " ")
    .replace(/([a-z0-9])([A-Z])/g, "$1 $2")
    .toLowerCase()
    .trim();
  return spaced.charAt(0).toUpperCase() + spaced.slice(1);
}

export function formatParamValue(v: number, unit: string): string {
  if (unit.startsWith("share")) return `${fmtPct(v)}${unit.slice(5)}`;
  if (unit === "degrees") return `${fmtNum(v)}°`;
  return unit ? `${fmtNum(v)} ${unit}` : fmtNum(v);
}

function defaultStepSize(ps: Extract<ParamSpec, { kind: "number" }>): number {
  if (ps.integer) return 1;
  const span = ps.max - ps.min;
  if (span <= 0.5) return 0.05;
  if (span <= 2) return 0.1;
  if (span <= 20) return 0.5;
  if (span <= 200) return 1;
  return 10;
}

export function ruleForParam(
  blockId: string,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  node: Record<string, unknown>,
  data: CatalogueData,
): ParamStepRule {
  const known = data.paramSteps[`${blockId}.${key}`];
  let step = known ? known.step : defaultStepSize(ps);
  if ((blockId === "st.buff" || blockId === "st.debuff") && (key === "amount" || key === "perStack")) {
    const stat = typeof node.stat === "string" ? node.stat : "";
    const byStat = data.statParamSteps[stat];
    if (byStat !== undefined) step = byStat;
  }
  return {
    step,
    invert: known?.invert === true,
    ...(known?.zeroIsMax === true ? { zeroIsMax: true, zeroLabel: known.zeroLabel } : {}),
    label: known?.label ?? humanize(key),
  };
}

export function amountLabel(blockId: string, key: keyof Amount, data: CatalogueData): string {
  if (key === "flat") {
    if (blockId === "dmg.direct") return "Damage";
    if (blockId === "dmg.dot") return "Damage/s";
    if (blockId === "def.heal") return "Heal";
    if (blockId === "def.shield") return "Shield";
  }
  return data.amountSteps[key]?.label ?? humanize(key);
}

export function blockLabel(blockId: string, data: CatalogueData): string {
  const specLabel = BLOCKS[blockId]?.label;
  if (specLabel) return specLabel;
  const add = data.additions.find((a) => a.node.block === blockId);
  if (add) return add.label;
  const tail = blockId.indexOf(".") >= 0 ? blockId.slice(blockId.indexOf(".") + 1) : blockId;
  return humanize(tail);
}

function deltaCredits(pc: PriceContext, before: number, after: number): { cost: number; refund: number } {
  const cost = Math.max(0, after - before);
  const refund = before > after ? Math.floor(pc.rules.credits.sellRefund * (before - after)) : 0;
  return { cost, refund };
}

function canonicalRequest(augments: Record<string, number>, programs: CompiledProgram[]): BuildRequest {
  const purchased: ProgramDef[] = [];
  for (const p of programs) if (p.innate !== true) purchased.push(p.def);
  return { augments: { ...augments }, programs: purchased };
}

/** Validates an Augment level step with zero Program recompilation. */
export function validateAugmentStep(base: CompiledShopBase, nextAug: Record<string, number>, meta: CandidateMeta): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const after = priceBuild(base.pc, nextAug, base.allPrograms, [], base.priceCache, true).total;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, after);
  return {
    ...meta,
    cost,
    refund,
    price: after,
    build: { augments: { ...nextAug }, programs: (base.baseReq.programs ?? []).slice() },
  };
}

/** Validates removing one equipped Program with zero Program recompilation. */
export function validateRemoveStep(base: CompiledShopBase, progIndex: number, meta: CandidateMeta): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const nextPurchased = base.purchased.slice();
  nextPurchased.splice(progIndex, 1);
  const nextAll = base.innate.length > 0 ? nextPurchased.concat(base.innate) : nextPurchased;
  const after = priceBuild(base.pc, base.augments, nextAll, [], base.priceCache, true).total;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, after);
  return {
    ...meta,
    cost,
    refund,
    price: after,
    build: canonicalRequest(base.augments, nextAll),
  };
}

/** Validates adding a starter Program, reusing the cached compiled template when its id is unchanged. */
export function validateAddStep(base: CompiledShopBase, templateDef: ProgramDef, id: string, meta: CandidateMeta): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const rules = base.pc.rules;
  if (base.purchased.length >= rules.programs.maxProgramsPerBuild) return null;
  if (base.reservedIds.has(id)) return null;
  let compiled: CompiledProgram | null;
  if (id === templateDef.id) {
    compiled = compileCachedTemplate(rules, templateDef);
  } else {
    const r = compileProgram({ ...templateDef, id }, BLOCKS, rules.programs, true);
    compiled = r.program;
  }
  if (compiled === null) return null;
  const nextPurchased = base.purchased.concat(compiled);
  if (checkBuild(nextPurchased, rules.programs).length > 0) return null;
  const nextAll = base.innate.length > 0 ? nextPurchased.concat(base.innate) : nextPurchased;
  const after = priceBuild(base.pc, base.augments, nextAll, [], base.priceCache, true).total;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, after);
  return {
    ...meta,
    program: compiled.def,
    cost,
    refund,
    price: after,
    build: canonicalRequest(base.augments, nextAll),
  };
}

function compileAndPriceReplacement(base: CompiledShopBase, progIndex: number, edited: ProgramDef): { after: number; def: ProgramDef } | null {
  const rules = base.pc.rules;
  const r = compileProgram(edited, BLOCKS, rules.programs, true);
  if (r.program === null) return null;
  if (base.reservedIds.has(r.program.id)) return null;
  const orig = base.purchased[progIndex];
  const origScale = orig.scaleParts ?? countProgramScaleParts(orig.nodes);
  const nextScale = r.program.scaleParts ?? countProgramScaleParts(r.program.nodes);
  if (base.totalScaleParts - origScale + nextScale > MAX_BUILD_SCALE_PARTS) return null;
  const work = base.workPurchased;
  work[progIndex] = r.program;
  const needsCycleOrIdCheck =
    r.program.id !== orig.id ||
    r.program.proc > 0 ||
    (r.program.trigger !== null && r.program.trigger.spec.listens === "hit");
  if (needsCycleOrIdCheck && checkBuild(work, rules.programs).length > 0) {
    work[progIndex] = orig;
    return null;
  }
  const after = priceBuild(base.pc, base.augments, work, [], base.priceCache, true).total;
  work[progIndex] = orig;
  return { after, def: r.program.def };
}

/** Validates replacing a single Program, compiling only that Program rather than the entire build. */
export function validateProgramStep(base: CompiledShopBase, progIndex: number, edited: ProgramDef, meta: CandidateMeta): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const priced = compileAndPriceReplacement(base, progIndex, edited);
  if (!priced) return null;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, priced.after);
  const nextDefs = (base.baseReq.programs ?? []).slice();
  nextDefs[progIndex] = priced.def;
  return { ...meta, cost, refund, price: priced.after, build: { augments: { ...base.augments }, programs: nextDefs } };
}

/**
 * Fast-path validation for single-node scalar edits (Amount parts and node-level `scale` maps) whose structure,
 * charges, costs, triggers, and expansion are unchanged. Runs the exact node `check`, tree `checkProgram`, and
 * `priceBuild` without re-walking or re-cloning the whole Program tree.
 */
export function validateScalarProgramStep(
  base: CompiledShopBase,
  progIndex: number,
  nodeIdx: number,
  nextP: Record<string, unknown>,
  nextScales: NodeScaleMap | undefined,
  buildEditedDef: () => ProgramDef | null,
  meta: CandidateMeta,
): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const origProg = base.purchased[progIndex];
  const origNode = origProg?.nodes[nodeIdx];
  if (!origProg || !origNode) return null;
  const patchedNode: CNode = nextScales !== undefined ? { ...origNode, p: nextP, scales: nextScales } : { ...origNode, p: nextP, scales: undefined };
  const nextNodeParts = countNodeScaleParts(patchedNode);
  const origNodeParts = countNodeScaleParts(origNode);
  const nextProgParts = (origProg.scaleParts ?? countProgramScaleParts(origProg.nodes)) - origNodeParts + nextNodeParts;
  if (base.totalScaleParts - (origProg.scaleParts ?? countProgramScaleParts(origProg.nodes)) + nextProgParts > MAX_BUILD_SCALE_PARTS) {
    return null;
  }
  const patchedNodes = origProg.nodes.slice();
  patchedNodes[nodeIdx] = patchedNode;
  let invalid = false;
  const onErr = (): void => {
    invalid = true;
  };
  if (patchedNode.spec.check) {
    patchedNode.spec.check(patchedNode, patchedNodes, onErr);
    if (invalid) return null;
  }
  for (let i = 0; i < patchedNodes.length; i++) {
    const n = patchedNodes[i];
    if (n.spec.checkProgram) {
      n.spec.checkProgram(n, patchedNodes, onErr);
      if (invalid) return null;
    }
  }
  let hasScales = nextScales !== undefined;
  if (!hasScales && origProg.hasScales) {
    for (let i = 0; i < patchedNodes.length; i++) {
      if (patchedNodes[i].scales !== undefined) {
        hasScales = true;
        break;
      }
    }
  }
  let sources = origProg.sources;
  if (origNode.spec.category === "source" && sources.length > 0) {
    sources = sources.map((s) => (s.idx === nodeIdx ? patchedNode : s));
  }
  const trigger = origProg.trigger !== null && origProg.trigger.idx === nodeIdx ? patchedNode : origProg.trigger;
  const recast = origProg.recast !== null && origProg.recast.idx === nodeIdx ? patchedNode : origProg.recast;
  const patchedProg: CompiledProgram = { ...origProg, nodes: patchedNodes, sources, trigger, recast, hasScales, scaleParts: nextProgParts };
  const work = base.workPurchased;
  work[progIndex] = patchedProg;
  const after = priceBuild(base.pc, base.augments, work, [], base.priceCache, true).total;
  work[progIndex] = origProg;
  const editedDef = buildEditedDef();
  if (!editedDef) return null;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, after);
  const nextDefs = (base.baseReq.programs ?? []).slice();
  nextDefs[progIndex] = editedDef;
  return {
    ...meta,
    cost,
    refund,
    price: after,
    build: { augments: { ...base.augments }, programs: nextDefs },
  };
}

const leafParamCache = new WeakMap<Record<string, unknown>, { normal: Record<string, unknown> | null; held: Record<string, unknown> | null }>();

function cachedLeafParams(rawNode: Record<string, unknown>, spec: BlockSpec, held: boolean): Record<string, unknown> | null {
  let entry = leafParamCache.get(rawNode);
  if (!entry) {
    const normal = compileLeafParams(rawNode, spec);
    let heldParams: Record<string, unknown> | null;
    if ("seconds" in rawNode) {
      const copy = { ...rawNode };
      delete copy.seconds;
      heldParams = compileLeafParams(copy, spec);
    } else {
      heldParams = normal;
    }
    entry = { normal, held: heldParams };
    leafParamCache.set(rawNode, entry);
  }
  return held ? entry.held : entry.normal;
}

/**
 * Fast-path validation for appending one slotless, aimless leaf block (e.g. `cc.*`, `dmg.*`, `def.*`, `st.*`)
 * to an existing `many` slot below cast level, avoiding full `compileProgram` tree walks.
 */
export function validateLeafAddStep(
  base: CompiledShopBase,
  progIndex: number,
  parentNodeIdx: number,
  slot: string,
  addNode: Record<string, unknown>,
  addSpec: BlockSpec,
  held: boolean,
  buildEditedDef: () => ProgramDef | null,
  meta: Omit<CandidateMeta, "direction">,
): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const rules = base.pc.rules;
  const origProg = base.purchased[progIndex];
  const parentNode = origProg?.nodes[parentNodeIdx];
  if (!origProg || !parentNode) return null;
  if (origProg.nodes.length >= rules.programs.maxNodesPerProgram) return null;
  if (parentNode.chain.length >= 12) return null;
  const ss = parentNode.spec.slots[slot];
  if (!ss || !ss.many || ss.accepts.indexOf(addSpec.category) < 0) return null;
  const p = cachedLeafParams(addNode, addSpec, held);
  if (!p) return null;
  const unit = ss.target === "unit" ? true : ss.target === "none" ? false : parentNode.hasUnit;
  if (addSpec.category === "effect" && addSpec.hostile && !unit) return null;

  const newIdx = origProg.nodes.length;
  const prevKids = parentNode.kids[slot] ?? [];
  const childIndex = prevKids.length;
  const nextChain = parentNode.chain.slice();
  nextChain.push(addSpec.id);
  const childNode: CNode = {
    idx: newIdx,
    parent: parentNodeIdx,
    slot: `${slot}[${childIndex}]`,
    block: addSpec.id,
    spec: addSpec,
    p,
    kids: {},
    chain: nextChain,
    path: `${parentNode.path}.${slot}[${childIndex}]`,
    hasUnit: unit,
    atCast: false,
  };
  const addedParts = countNodeScaleParts(childNode);
  const origScale = origProg.scaleParts ?? countProgramScaleParts(origProg.nodes);
  if (addedParts > 0 && base.totalScaleParts + addedParts > MAX_BUILD_SCALE_PARTS) return null;

  const nextKids = prevKids.slice();
  nextKids.push(newIdx);
  const patchedParent: CNode = { ...parentNode, kids: { ...parentNode.kids, [slot]: nextKids } };
  const patchedNodes = origProg.nodes.slice();
  patchedNodes[parentNodeIdx] = patchedParent;
  patchedNodes.push(childNode);

  let invalid = false;
  const onErr = (): void => {
    invalid = true;
  };
  if (childNode.spec.check) {
    childNode.spec.check(childNode, patchedNodes, onErr);
    if (invalid) return null;
  }
  if (patchedParent.spec.check) {
    patchedParent.spec.check(patchedParent, patchedNodes, onErr);
    if (invalid) return null;
  }
  for (let i = 0; i < patchedNodes.length; i++) {
    const n = patchedNodes[i];
    if (n.spec.checkProgram) {
      n.spec.checkProgram(n, patchedNodes, onErr);
      if (invalid) return null;
    }
  }
  const exp = expansion(patchedNodes, patchedNodes[0]);
  if (exp > rules.programs.expansionLimit) return null;

  const b = addSpec.id;
  const hasPass1Stats = origProg.hasPass1Stats === true || b === "st.buff" || b === "mob.haste" || b === "frm.stance" || b === "st.steal";
  const trigger = origProg.trigger !== null && origProg.trigger.idx === parentNodeIdx ? patchedParent : origProg.trigger;
  const recast = origProg.recast !== null && origProg.recast.idx === parentNodeIdx ? patchedParent : origProg.recast;
  const patchedProg: CompiledProgram = {
    ...origProg,
    nodes: patchedNodes,
    trigger,
    recast,
    expansion: exp,
    scaleParts: origScale + addedParts,
    hasPass1Stats,
  };
  const work = base.workPurchased;
  work[progIndex] = patchedProg;
  const after = priceBuild(base.pc, base.augments, work, [], base.priceCache, true).total;
  work[progIndex] = origProg;
  const editedDef = buildEditedDef();
  if (!editedDef) return null;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, after);
  const direction = refund > 0 && cost === 0 ? "down" : "up";
  const nextDefs = (base.baseReq.programs ?? []).slice();
  nextDefs[progIndex] = editedDef;
  return { ...meta, direction, cost, refund, price: after, build: { augments: { ...base.augments }, programs: nextDefs } };
}

/** Validates a mode/shape/rule switch on a single Program, choosing direction "down" on a pure refund. */
export function validateProgramTransform(
  base: CompiledShopBase,
  progIndex: number,
  edited: ProgramDef,
  meta: Omit<CandidateMeta, "direction">,
): CatalogueStep | null {
  if (base.onlyId !== undefined && meta.id !== base.onlyId) return null;
  const priced = compileAndPriceReplacement(base, progIndex, edited);
  if (!priced) return null;
  const { cost, refund } = deltaCredits(base.pc, base.basePrice, priced.after);
  const direction = refund > 0 && cost === 0 ? "down" : "up";
  const nextDefs = (base.baseReq.programs ?? []).slice();
  nextDefs[progIndex] = priced.def;
  return { ...meta, direction, cost, refund, price: priced.after, build: { augments: { ...base.augments }, programs: nextDefs } };
}
