import { scalingChoices } from "./scalingChoices.ts";
// Pure view-model builder for an equipped Program or Passive Daemon: selectors, recharge sources,
// delivery parameters, expandable Effect rows with per-value stat scaling, tuning, and grouped additions.
import type { CharacterModel } from "./characterModel.ts";
import type { RowError, StepFeedback } from "./purchase.ts";
import { additionInfo, describeBlock, describeStep, FAMILY_ORDER, type FamilyMeta, type ShopFamily } from "./sheetCopy.ts";
import { pairProgramSteps, type EffectGroup, type SelectorBucket, type StepPair } from "./sheetPairs.ts";
import type {
  BlockAddRowView, BlockRemoveRowView, EffectRowView, EquippedProgramView, FamilyGroupView,
  PipsView, ProgramSelectorView, ProgramStepRowView, RechargeAddChoiceView, RechargeSourceItemView,
  RowNotice, SelectorOptionView, SheetUiState,
} from "./sheetTypes.ts";

export function computePips(level: number, maxLevel: number): PipsView {
  if (maxLevel <= 0) return { total: 0, filled: 0, tier: 0 };
  if (maxLevel <= 5) return { total: maxLevel, filled: Math.min(level, maxLevel), tier: 0 };
  if (level <= 0) return { total: 5, filled: 0, tier: 0 };
  return { total: 5, filled: ((level - 1) % 5) + 1, tier: Math.floor((level - 1) / 5) };
}

export function matchesQuery(needle: string, ...fields: (string | null | undefined)[]): boolean {
  return !needle || fields.some(f => f !== null && f !== undefined && f.toLowerCase().includes(needle));
}

export function pickMatches<T>(all: readonly T[], needle: string, keepAllOnEmpty: boolean, pred: (x: T) => boolean): T[] {
  if (!needle) return [...all];
  const matched = all.filter(pred);
  return matched.length > 0 ? matched : (keepAllOnEmpty ? [...all] : []);
}

export function noticeFor(rowKey: string, feedback: StepFeedback | null, rowError: RowError | null): RowNotice {
  return {
    feedback: feedback && feedback.rowKey === rowKey ? { kind: feedback.kind, text: feedback.text } : null,
    error: rowError && rowError.rowKey === rowKey ? rowError.text : null,
  };
}

export function groupByFamily<T extends { family: ShopFamily }>(
  items: readonly T[], filterKey: string, ui: SheetUiState,
): { groups: FamilyGroupView<T>[]; families: FamilyMeta[]; active: ShopFamily | "all" } {
  const buckets = new Map<ShopFamily, T[]>();
  for (const item of items) {
    let list = buckets.get(item.family);
    if (!list) { list = []; buckets.set(item.family, list); }
    list.push(item);
  }
  const families: FamilyMeta[] = [];
  const allGroups: FamilyGroupView<T>[] = [];
  for (const fm of FAMILY_ORDER) {
    const list = buckets.get(fm.id);
    if (!list || list.length === 0) continue;
    families.push(fm);
    allGroups.push({ id: fm.id, label: fm.label, shortLabel: fm.shortLabel, items: list });
  }
  const requested = ui.familyFilter.get(filterKey) ?? "all";
  const active = requested !== "all" && buckets.has(requested) ? requested : "all";
  return { groups: active === "all" ? allGroups : allGroups.filter(g => g.id === active), families, active };
}

function makeSelectorView(
  programId: string, sel: SelectorBucket, ui: SheetUiState, needle: string,
  keepAll: boolean, suppressAuto: boolean, feedback: StepFeedback | null, rowError: RowError | null,
): ProgramSelectorView {
  const selRowKey = `sel:${programId}:${sel.selectorKey}`;
  const opts = sel.options.map((offer): SelectorOptionView => {
    const optKey = `selopt:${programId}:${offer.id}`;
    return { rowKey: optKey, label: offer.after, block: offer.block, offer, copy: describeBlock(offer.block), notice: noticeFor(optKey, feedback, rowError) };
  });
  const matchedOpts = pickMatches(opts, needle, keepAll, o => (
    sel.kind === "mode"
      ? matchesQuery(needle, sel.label, sel.current, o.label)
      : matchesQuery(needle, sel.label, sel.current, o.label, o.copy.summary)
  ));
  const autoOpen = Boolean(needle) && !keepAll && !suppressAuto && matchedOpts.length > 0;
  return {
    rowKey: selRowKey, selectorKey: sel.selectorKey, kind: sel.kind, label: sel.label,
    current: sel.current, currentBlock: sel.currentBlock, open: ui.openSelectors.has(selRowKey) || autoOpen,
    options: matchedOpts, copy: describeBlock(sel.currentBlock),
  };
}

function makeStepRow(
  pair: StepPair, ui: SheetUiState, needle: string, keepAll: boolean, suppressAuto: boolean,
  feedback: StepFeedback | null, rowError: RowError | null,
): ProgramStepRowView {
  const copy = describeStep(pair);
  const makeChild = (s: StepPair): ProgramStepRowView => makeStepRow(s, ui, "", true, true, feedback, rowError);
  const allActiveScale = pair.activeScaling.map(makeChild);
  const allAvailScale = pair.availableScaling.map(makeChild);
  const selfMatches = matchesQuery(needle, pair.label, pair.current, pair.resolved, copy.summary);
  const keepScale = keepAll || selfMatches;
  const activeScaling = pickMatches(allActiveScale, needle, keepScale, s => matchesQuery(needle, s.pair.label, s.pair.current, s.copy.summary));
  const availableScaling = pickMatches(allAvailScale, needle, keepScale, s => matchesQuery(needle, s.pair.label, s.copy.summary));
  const scalingRowKey = `pscale:${pair.rowKey}`;
  const autoScale = Boolean(needle) && !keepScale && !suppressAuto && availableScaling.length > 0;
  const scalingQuery = ui.scalingQueries.get(scalingRowKey) ?? "";
  const scalingGroups = (ui.openParamScaling.has(scalingRowKey) || autoScale) ? scalingChoices(availableScaling, scalingQuery) : [];
  return {
    scalingGroups, scalingQuery,
    rowKey: pair.rowKey, pair, copy, notice: noticeFor(pair.rowKey, feedback, rowError),
    activeScaling, availableScaling, scalingOpen: ui.openParamScaling.has(scalingRowKey) || autoScale, scalingRowKey,
  };
}

function stepRowMatches(r: ProgramStepRowView, needle: string): boolean {
  if (!needle) return true;
  return matchesQuery(needle, r.pair.label, r.pair.current, r.pair.resolved, r.copy.summary)
    || r.activeScaling.some(s => matchesQuery(needle, s.pair.label, s.pair.current, s.copy.summary))
    || r.availableScaling.some(s => matchesQuery(needle, s.pair.label, s.copy.summary));
}

function makeEffectView(
  programId: string, eff: EffectGroup, ui: SheetUiState, needle: string,
  programNameMatches: boolean, suppressAuto: boolean, feedback: StepFeedback | null, rowError: RowError | null,
): EffectRowView | null {
  const copy = describeBlock(eff.block);
  const effNameMatches = programNameMatches || matchesQuery(needle, eff.label, eff.block, eff.summaryText);
  const effKeepAll = effNameMatches;
  const allSels = eff.selectors.map(s => makeSelectorView(programId, s, ui, needle, effKeepAll, suppressAuto, feedback, rowError));
  const selectors = pickMatches(allSels, needle, effKeepAll, s => s.options.length > 0 || matchesQuery(needle, s.label, s.current));
  const allParams = eff.params.map(p => makeStepRow(p, ui, needle, effKeepAll, suppressAuto, feedback, rowError));
  const params = pickMatches(allParams, needle, effKeepAll, r => stepRowMatches(r, needle));
  const allOrphans = eff.orphanScaling.map(s => makeStepRow(s, ui, "", true, true, feedback, rowError));
  const orphanScaling = pickMatches(allOrphans, needle, effKeepAll, r => matchesQuery(needle, r.pair.label, r.copy.summary));
  const childHits = selectors.length + params.length + orphanScaling.length;
  if (needle && !effNameMatches && !matchesQuery(needle, copy.summary) && childHits === 0) return null;

  const orphanRowKey = `pscale:${eff.effectKey}:orphan`;
  const hasScalingMatch = params.some(p => p.scalingOpen) || (!effKeepAll && orphanScaling.length > 0);
  const autoExpand = Boolean(needle) && !programNameMatches && !suppressAuto && (childHits > 0 || hasScalingMatch);
  return {
    rowKey: eff.effectKey, effectKey: eff.effectKey, path: eff.path, block: eff.block,
    label: eff.label, summaryText: eff.summaryText,
    expanded: ui.expandedEffects.has(eff.effectKey) || autoExpand,
    headerUp: eff.headerUp, headerDown: eff.headerDown, headerDownRemoves: eff.headerDownRemoves,
    remove: eff.remove, selectors, params, orphanScaling,
    orphanOpen: ui.openParamScaling.has(orphanRowKey) || (Boolean(needle) && !effKeepAll && !suppressAuto && orphanScaling.length > 0),
    orphanRowKey, copy, notice: noticeFor(eff.effectKey, feedback, rowError),
  };
}

export function buildEquippedProgramView(
  slot: CharacterModel["slots"][number], slotIndex: number | null, keyLabel: string | null,
  ui: SheetUiState, needle: string, feedback: StepFeedback | null, rowError: RowError | null,
): EquippedProgramView | null {
  const spell = slot.spell;
  if (!spell) return null;
  const programId = spell.id;
  const name = spell.name ?? programId;
  const rowKey = slotIndex !== null ? `slot:${slotIndex}` : `passive:${programId}`;
  const paired = pairProgramSteps(programId, slot.upgrades, slot.remove, spell, slot.values);
  const nameMatches = matchesQuery(needle, name, programId, keyLabel);
  const headerMatches = nameMatches || matchesQuery(needle, slot.summary, slot.counterplay);
  const userOpenedAdd = ui.openAddEffects.has(programId);

  const allAdditions = paired.additions.map((offer): BlockAddRowView => {
    const rk = `badd:${programId}:${offer.id}`;
    return { rowKey: rk, offer, ...additionInfo(offer), notice: noticeFor(rk, feedback, rowError) };
  });
  const additionRows = pickMatches(allAdditions, needle, nameMatches, r => matchesQuery(needle, r.offer.name, r.offer.after, r.copy.summary, r.copy.counterplay, r.family, r.offer.block));
  const suppressAuto = userOpenedAdd && additionRows.length > 0;

  const allSelectors = paired.selectors.map(s => makeSelectorView(programId, s, ui, needle, nameMatches, suppressAuto, feedback, rowError));
  const selectors = pickMatches(allSelectors, needle, nameMatches, s => s.options.length > 0 || matchesQuery(needle, s.label, s.current));
  const allActive = paired.activePairs.map(p => makeStepRow(p, ui, needle, nameMatches, suppressAuto, feedback, rowError));
  const activeRows = pickMatches(allActive, needle, nameMatches, r => stepRowMatches(r, needle));
  const effects = paired.effects
    .map(e => makeEffectView(programId, e, ui, needle, nameMatches, suppressAuto, feedback, rowError))
    .filter((e): e is EffectRowView => e !== null);
  const allTuning = paired.uninvestedScaling.map(p => makeStepRow(p, ui, needle, nameMatches, suppressAuto, feedback, rowError));
  const uninvestedScalingRows = pickMatches(allTuning, needle, nameMatches, r => stepRowMatches(r, needle));
  const allRemovals = paired.removals.map((offer): BlockRemoveRowView => {
    const rk = `brem:${programId}:${offer.id}`;
    return { rowKey: rk, offer, copy: describeBlock(offer.block), notice: noticeFor(rk, feedback, rowError) };
  });
  const removalRows = pickMatches(allRemovals, needle, nameMatches, r => matchesQuery(needle, r.offer.name, r.offer.before, r.copy.summary));
  const allRechargeSources = paired.rechargeSources.map((r): RechargeSourceItemView => {
    const rk = r.step ? r.step.rowKey : `rsrc:${programId}:${r.path}`;
    return { rowKey: rk, block: r.block, path: r.path, label: r.label, step: r.step, remove: r.remove, copy: describeBlock(r.block), notice: noticeFor(rk, feedback, rowError) };
  });
  const rechargeSources = pickMatches(allRechargeSources, needle, nameMatches, r => matchesQuery(needle, r.label, r.step?.current, r.copy.summary));
  const allRechargeChoices = paired.rechargeAdditions.map((offer): RechargeAddChoiceView => {
    const rk = `radd:${programId}:${offer.id}`;
    return { rowKey: rk, block: offer.block, label: offer.name.replace(/^Add\s+/i, ""), value: offer.after, offer, copy: describeBlock(offer.block), notice: noticeFor(rk, feedback, rowError) };
  });
  const rechargeChoices = pickMatches(allRechargeChoices, needle, nameMatches, c => matchesQuery(needle, c.label, c.value, c.copy.summary));

  const childMatchCount = activeRows.length + effects.length + uninvestedScalingRows.length + removalRows.length
    + additionRows.length + selectors.length + rechargeSources.length + rechargeChoices.length;
  if (needle && !headerMatches && childMatchCount === 0) return null;

  const autoSub = Boolean(needle) && !nameMatches && !suppressAuto;
  const groupedAdds = groupByFamily(additionRows, `add:${programId}`, ui);

  return {
    kind: "equipped", rowKey, programId, slotIndex, keyLabel, name, spell,
    mainBlock: slot.mainBlock, summary: slot.summary, counterplay: slot.counterplay,
    programPrice: slot.programPrice, investedLevel: paired.investedLevel,
    pips: computePips(paired.investedLevel, 4),
    summaryText: paired.primary?.resolved ?? paired.primary?.current ?? "",
    expanded: ui.expandedPrograms.has(programId) || (Boolean(needle) && !nameMatches),
    headerUp: paired.headerUp, headerDown: paired.headerDown,
    headerDownSells: paired.headerDownSells, removeOffer: slot.remove,
    selectors, rechargeSources, rechargeChoices,
    rechargeAddOpen: ui.openRechargeAdd.has(programId) || (autoSub && rechargeChoices.length > 0),
    rechargeAddRowKey: `rch-toggle:${programId}`,
    activeRows, effects, uninvestedScalingRows,
    scalingOpen: ui.openAddScaling.has(programId) || (autoSub && uninvestedScalingRows.length > 0),
    scalingRowKey: `scale-toggle:${programId}`,
    removalRows, additionRows, additionGroups: groupedAdds.groups,
    additionFamilies: groupedAdds.families, activeAdditionFamily: groupedAdds.active,
    addEffectsOpen: userOpenedAdd || (Boolean(needle) && !nameMatches && additionRows.length > 0),
    addEffectsRowKey: `add-toggle:${programId}`,
    notice: noticeFor(rowKey, feedback, rowError),
  };
}
