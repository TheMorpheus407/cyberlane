// Pure grouping of per-Program step pairs into expandable Effect rows with per-value stat scaling.
// Driven generically from @cyberlane/sim BLOCKS and catalogue step paths/fields so future effects and scaling stats appear automatically.
import { BLOCKS } from "@cyberlane/sim";
import type { PricedSpellOffer } from "./characterModel.ts";
import { blockName } from "./editorModel.ts";
import type { SelectorBucket, StepPair } from "./sheetPairs.ts";

export interface EffectGroup {
  effectKey: string;
  path: string;
  block: string;
  label: string;
  primary: StepPair | null;
  headerUp: PricedSpellOffer | null;
  headerDown: PricedSpellOffer | null;
  headerDownRemoves: boolean;
  summaryText: string;
  selectors: SelectorBucket[];
  params: StepPair[];
  orphanScaling: StepPair[];
  remove: PricedSpellOffer | null;
}

export interface GroupedProgramSteps {
  programSelectors: SelectorBucket[];
  programActive: StepPair[];
  programTuning: StepPair[];
  programRemovals: PricedSpellOffer[];
  effects: EffectGroup[];
}

export function isZeroValue(before: string): boolean {
  return before === "0%" || before === "0" || before === "—" || /^0(?:\.0+)?\s+\S/.test(before);
}

function isProgramLevelPath(path: string, block: string, hasRemoval: boolean): boolean {
  if (!path || path === "root" || path === "root.trigger" || path.startsWith("root.charges") || path.startsWith("root.cost")) {
    return true;
  }
  const cat = BLOCKS[block]?.category;
  return cat === "delivery" && !hasRemoval;
}

function baseParamOf(field: string): string {
  const dot = field.indexOf(".");
  return dot >= 0 ? field.slice(0, dot) : field;
}

function matchesParamField(paramField: string, baseParam: string): boolean {
  return paramField === baseParam || paramField === `${baseParam}.flat`;
}

/** Attaches every scaling pair to its owning parameter pair and groups effect-path steps into expandable EffectGroups. */
export function groupProgramEffects(
  programId: string,
  nonRechargePairs: readonly StepPair[],
  allSelectors: readonly SelectorBucket[],
  removals: readonly PricedSpellOffer[],
): GroupedProgramSteps {
  const valuePairs: StepPair[] = [];
  const scalingPairs: StepPair[] = [];
  for (const p of nonRechargePairs) {
    if (p.kind === "scaling") scalingPairs.push(p);
    else valuePairs.push(p);
  }

  // Attach every `kind === "scaling"` step to the valued parameter at the same node path whose field matches `<base>` or `<base>.flat`.
  const orphanScaling: StepPair[] = [];
  for (const s of scalingPairs) {
    const base = (s.up ?? s.down)?.scalesParam ?? baseParamOf(s.field);
    const owner = valuePairs.find(v => v.path === s.path && matchesParamField(v.field, base));
    if (owner) {
      const invested = s.down !== null || !isZeroValue(s.current);
      if (invested) owner.activeScaling.push(s);
      else owner.availableScaling.push(s);
    } else {
      orphanScaling.push(s);
    }
  }

  const removalByPath = new Map<string, PricedSpellOffer>();
  for (const r of removals) {
    if (!removalByPath.has(r.path)) removalByPath.set(r.path, r);
  }

  // Track order of first appearance for every distinct effect path.
  const effectOrder: string[] = [];
  const effectBlock = new Map<string, string>();
  const effectParams = new Map<string, StepPair[]>();
  const effectSelectors = new Map<string, SelectorBucket[]>();
  const effectOrphans = new Map<string, StepPair[]>();

  const registerEffect = (path: string, block: string) => {
    if (!effectBlock.has(path)) {
      effectOrder.push(path);
      effectBlock.set(path, block);
      effectParams.set(path, []);
      effectSelectors.set(path, []);
      effectOrphans.set(path, []);
    }
  };

  const programActive: StepPair[] = [];
  const programTuning: StepPair[] = [];
  for (const p of valuePairs) {
    if (isProgramLevelPath(p.path, p.block, removalByPath.has(p.path))) {
      if (p.uninvested) programTuning.push(p);
      else programActive.push(p);
    } else {
      registerEffect(p.path, p.block);
      effectParams.get(p.path)!.push(p);
    }
  }

  for (const s of orphanScaling) {
    if (isProgramLevelPath(s.path, s.block, removalByPath.has(s.path))) {
      programTuning.push(s);
    } else {
      registerEffect(s.path, s.block);
      effectOrphans.get(s.path)!.push(s);
    }
  }

  const programSelectors: SelectorBucket[] = [];
  for (const sel of allSelectors) {
    if (sel.kind !== "mode" || isProgramLevelPath(sel.path, sel.currentBlock, removalByPath.has(sel.path))) {
      programSelectors.push(sel);
    } else {
      registerEffect(sel.path, sel.currentBlock);
      effectSelectors.get(sel.path)!.push(sel);
    }
  }

  const programRemovals: PricedSpellOffer[] = [];
  for (const rem of removals) {
    if (isProgramLevelPath(rem.path, rem.block, true)) {
      programRemovals.push(rem);
    } else {
      registerEffect(rem.path, rem.block);
    }
  }

  const effects: EffectGroup[] = effectOrder.map((path): EffectGroup => {
    const block = effectBlock.get(path)!;
    const params = effectParams.get(path)!;
    const selectors = effectSelectors.get(path)!;
    const orphans = effectOrphans.get(path)!;
    const remove = removalByPath.get(path) ?? null;
    const primary = params.find(p => p.field.endsWith(".flat") && !isZeroValue(p.current))
      ?? params.find(p => p.up !== null && !p.uninvested)
      ?? params.find(p => p.up !== null)
      ?? params[0]
      ?? null;
    const headerDown = primary?.down ?? remove;
    const headerDownRemoves = !primary?.down && remove !== null;
    const summaryText = primary?.resolved
      ?? (primary ? primary.current : (selectors[0]?.current ?? (remove ? "Active" : "")));
    return {
      effectKey: `eff:${programId}:${path}`,
      path,
      block,
      label: blockName(block, BLOCKS),
      primary,
      headerUp: primary?.up ?? null,
      headerDown,
      headerDownRemoves,
      summaryText,
      selectors,
      params,
      orphanScaling: orphans,
      remove,
    };
  });

  return { programSelectors, programActive, programTuning, programRemovals, effects };
}
