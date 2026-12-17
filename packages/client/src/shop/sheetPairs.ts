// Pure pairing of per-Program catalogue steps into sheet rows: selectors (shape, activation, hitRule, modes),
// recharge sources, numeric/scaling step pairs, grouped additions/wrappers, removals, and base-template diffing.
import { BLOCKS, type ProgramDef, type ProgramValueView, type StepKind } from "@cyberlane/sim";
import type { PricedSpellOffer } from "./characterModel.ts";
import { blockName } from "./editorModel.ts";
import { groupProgramEffects, isZeroValue, type EffectGroup } from "./sheetEffects.ts";
import {
  collectExistingRechargeNodes, countPrimaryDelta, findTemplate, readNodeAtPath, stripOptionalDefaults,
} from "./sheetTree.ts";

export type { EffectGroup } from "./sheetEffects.ts";

export interface StepPair {
  rowKey: string;
  pairKey: string;
  label: string;
  kind: StepKind;
  block: string;
  path: string;
  field: string;
  current: string;
  next: string | null;
  resolved: string | null;
  resolvedNext: string | null;
  up: PricedSpellOffer | null;
  down: PricedSpellOffer | null;
  uninvested: boolean;
  activeScaling: StepPair[];
  availableScaling: StepPair[];
}

export interface SelectorBucket {
  selectorKey: string;
  kind: "shape" | "activation" | "hitRule" | "mode";
  path: string;
  label: string;
  current: string;
  currentBlock: string;
  options: PricedSpellOffer[];
}

export interface RechargeSourceEntry {
  block: string;
  path: string;
  label: string;
  step: StepPair | null;
  remove: PricedSpellOffer | null;
}

export interface PairedProgram {
  selectors: SelectorBucket[];
  rechargeSources: RechargeSourceEntry[];
  rechargeAdditions: PricedSpellOffer[];
  activePairs: StepPair[];
  effects: EffectGroup[];
  uninvestedScaling: StepPair[];
  additions: PricedSpellOffer[];
  removals: PricedSpellOffer[];
  primary: StepPair | null;
  headerUp: PricedSpellOffer | null;
  headerDown: PricedSpellOffer | null;
  headerDownSells: boolean;
  atBase: boolean;
  investedLevel: number;
}

interface MutablePair {
  pairKey: string;
  label: string;
  kind: StepKind;
  block: string;
  path: string;
  field: string;
  up: PricedSpellOffer | null;
  down: PricedSpellOffer | null;
  order: number;
}

function pairPriority(p: MutablePair): number {
  const cur = p.up?.before ?? p.down?.before ?? "";
  if (p.field.endsWith(".flat")) return cur !== "0" ? 0 : 4;
  if (p.kind === "param") {
    const metaPath = p.path === "root"
      || p.path === "root.trigger"
      || p.path.startsWith("root.charges")
      || p.path.startsWith("root.cost");
    return metaPath ? 3 : 1;
  }
  if (p.kind === "scaling") return isZeroValue(cur) ? 5 : 2;
  return 4;
}

function selectorOrder(kind: SelectorBucket["kind"]): number {
  if (kind === "shape") return 0;
  if (kind === "activation") return 1;
  if (kind === "hitRule") return 2;
  return 3;
}

export function pairProgramSteps(
  programId: string,
  upgrades: readonly PricedSpellOffer[],
  remove: PricedSpellOffer | null,
  spell: ProgramDef,
  values: readonly ProgramValueView[] = [],
): PairedProgram {
  const map = new Map<string, MutablePair>();
  const selectorMap = new Map<string, SelectorBucket>();
  const rechargeAdditions: PricedSpellOffer[] = [];
  const rechargeRemoves = new Map<string, PricedSpellOffer>();
  const additionByKey = new Map<string, PricedSpellOffer>();
  const removals: PricedSpellOffer[] = [];
  let seq = 0;

  const pushSelector = (
    selectorKey: string, kind: SelectorBucket["kind"], path: string, label: string,
    current: string, currentBlock: string, step: PricedSpellOffer,
  ) => {
    let bucket = selectorMap.get(selectorKey);
    if (!bucket) {
      bucket = { selectorKey, kind, path, label, current, currentBlock, options: [] };
      selectorMap.set(selectorKey, bucket);
    }
    bucket.options.push(step);
  };

  for (const step of upgrades) {
    if (step.kind === "programRemove") continue;
    if (step.kind === "shape") {
      const curNode = readNodeAtPath(spell.root, step.path);
      const curBlock = typeof curNode?.block === "string" ? curNode.block : step.block;
      pushSelector(`shape:${step.path}`, "shape", step.path, "Shape", step.before, curBlock, step);
      continue;
    }
    if (step.kind === "activation") {
      const root = spell.root as Record<string, unknown>;
      const curBlock = typeof root.trigger === "object" && root.trigger && typeof (root.trigger as { block?: string }).block === "string"
        ? (root.trigger as { block: string }).block
        : String(root.block ?? "act.active");
      pushSelector("activation", "activation", "root", "Mode", step.before, curBlock, step);
      continue;
    }
    if (step.kind === "hitRule") {
      const lineNode = readNodeAtPath(spell.root, step.path);
      const hitNode = lineNode?.hit as { block?: string } | undefined;
      pushSelector(`hit:${step.path}`, "hitRule", step.path, "Hit rule", step.before, hitNode?.block ?? "hit.first", step);
      continue;
    }
    if (step.kind === "mode") {
      const label = step.name.includes(":") ? step.name.slice(0, step.name.indexOf(":")).trim() : step.name;
      pushSelector(`mode:${step.path}:${step.field}`, "mode", step.path, label, step.before, step.block, step);
      continue;
    }
    if (step.kind === "sourceAdd") { rechargeAdditions.push(step); continue; }
    if (step.kind === "blockAdd" || step.kind === "conditionWrap") {
      // Deduplicate identical additions emitted across nested effect slots, keeping the shallowest target path.
      const dedupKey = `${step.kind}|${step.block}|${step.name}|${step.after}`;
      const prev = additionByKey.get(dedupKey);
      if (!prev || step.path.length < prev.path.length) additionByKey.set(dedupKey, step);
      continue;
    }
    if (step.kind === "blockRemove") {
      if (step.block.startsWith("rch.")) rechargeRemoves.set(step.path, step);
      else removals.push(step);
      continue;
    }
    const pairKey = `${step.path}|${step.field}`;
    let entry = map.get(pairKey);
    if (!entry) {
      entry = {
        pairKey, label: step.name, kind: step.kind, block: step.block, path: step.path, field: step.field,
        up: null, down: null, order: seq++,
      };
      map.set(pairKey, entry);
    }
    if (step.direction === "up") entry.up = step;
    else entry.down = step;
  }

  const resolved = new Map(values.filter(v => v.breakdown.hasScaling).map(v => [`${v.path}|${v.param}`, v.breakdown.text]));
  const allPairs = [...map.values()]
    .sort((a, b) => pairPriority(a) - pairPriority(b) || a.order - b.order)
    .map((p): StepPair => {
      const current = p.up?.before ?? p.down?.before ?? "";
      const isRootTuning = p.path === "root" || p.path.startsWith("root.cost") || p.path === "root.trigger";
      const isZeroOptional = p.down === null && isZeroValue(current);
      const isMaxedDrawback = p.up === null && p.down !== null;
      const uninvested = (p.kind === "scaling" && p.down === null && isZeroValue(current))
        || isRootTuning || isZeroOptional || isMaxedDrawback || p.kind === "proc";
      return {
        rowKey: `step:${programId}:${p.pairKey}`, pairKey: p.pairKey, label: p.label,
        kind: p.kind, block: p.block, path: p.path, field: p.field, current,
        next: p.up?.after ?? null,
        resolved: resolved.get(p.pairKey.replace(/\.flat$/, "")) ?? p.up?.resolvedBefore ?? p.down?.resolvedBefore ?? null,
        resolvedNext: p.up?.resolvedAfter ?? null,
        up: p.up, down: p.down, uninvested,
        activeScaling: [],
        availableScaling: [],
      };
    });

  const rechargePairByPath = new Map<string, StepPair>();
  const nonRechargePairs: StepPair[] = [];
  for (const p of allPairs) {
    if (p.block.startsWith("rch.") && !rechargePairByPath.has(p.path)) rechargePairByPath.set(p.path, p);
    else nonRechargePairs.push(p);
  }
  const existingRch = collectExistingRechargeNodes(spell);
  const seenRchPaths = new Set<string>();
  const rechargeSources: RechargeSourceEntry[] = [];
  for (const r of existingRch) {
    seenRchPaths.add(r.path);
    rechargeSources.push({
      block: r.block, path: r.path, label: blockName(r.block, BLOCKS),
      step: rechargePairByPath.get(r.path) ?? null, remove: rechargeRemoves.get(r.path) ?? null,
    });
  }
  for (const [path, pair] of rechargePairByPath) {
    if (seenRchPaths.has(path)) continue;
    rechargeSources.push({
      block: pair.block, path, label: blockName(pair.block, BLOCKS),
      step: pair, remove: rechargeRemoves.get(path) ?? null,
    });
  }

  const additions = [...additionByKey.values()];
  const allSelectors = [...selectorMap.values()].sort((a, b) => selectorOrder(a.kind) - selectorOrder(b.kind));
  const grouped = groupProgramEffects(programId, nonRechargePairs, allSelectors, removals);
  const firstFlatEffect = grouped.effects.find(
    e => e.primary?.field.endsWith(".flat") && !isZeroValue(e.primary.current) && e.primary.up !== null,
  )?.primary ?? null;
  const primary = firstFlatEffect
    ?? grouped.programActive.find(p => p.up !== null)
    ?? grouped.effects.find(e => e.primary?.up !== null)?.primary
    ?? grouped.programActive[0]
    ?? grouped.effects[0]?.primary
    ?? rechargeSources[0]?.step
    ?? grouped.programTuning[0]
    ?? null;

  const template = findTemplate(spell);
  const primaryStepsAbove = template ? countPrimaryDelta(spell, template, primary) : 0;
  const atBase = template !== null
    && JSON.stringify(stripOptionalDefaults(spell.root)) === JSON.stringify(stripOptionalDefaults(template.root))
    && (spell.proc ?? 1) === (template.proc ?? 1);

  const canStepDownPrimary = primary !== null && primary.down !== null && primaryStepsAbove > 0;
  const headerDown = canStepDownPrimary ? primary.down : remove;
  const headerDownSells = !canStepDownPrimary && headerDown !== null;

  return {
    selectors: grouped.programSelectors,
    rechargeSources,
    rechargeAdditions,
    activePairs: grouped.programActive,
    effects: grouped.effects,
    uninvestedScaling: grouped.programTuning,
    additions,
    removals: grouped.programRemovals,
    primary,
    headerUp: primary?.up ?? null,
    headerDown,
    headerDownSells,
    atBase,
    investedLevel: 1 + primaryStepsAbove,
  };
}
