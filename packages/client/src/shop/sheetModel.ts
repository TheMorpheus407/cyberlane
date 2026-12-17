// Pure top-level view-model transformation for the character-sheet shop: dynamic Body stat groups,
// Programs & Passives delegation, family-grouped starters/passives, search, and keyboard nav order.
import type { CharacterModel } from "./characterModel.ts";
import type { RowError, StepFeedback } from "./purchase.ts";
import { collectNavRows } from "./sheetNav.ts";
import { buildEquippedProgramView, computePips, groupByFamily, matchesQuery, noticeFor } from "./sheetProgramView.ts";
import type {
  BodyGroupView, EquippedProgramView, ProgramSlotView, ProgramStepRowView,
  SheetUiState, SheetViewModel, StarterChoiceView, StatRowView,
} from "./sheetTypes.ts";

export { createSheetUiState } from "./sheetTypes.ts";
export { computePips } from "./sheetProgramView.ts";
export type * from "./sheetTypes.ts";

const PRIMARY_VISIBLE_SLOTS = 4;

export function humanizeGroup(id: string): string {
  const spaced = id.replace(/[_-]+/g, " ").replace(/([a-z0-9])([A-Z])/g, "$1 $2").trim();
  return spaced ? spaced.charAt(0).toUpperCase() + spaced.slice(1) : "Other";
}

export function buildSheetViewModel(
  model: CharacterModel,
  slotKey: (index: number) => string,
  uplinkKey: string,
  ui: SheetUiState,
  feedback: StepFeedback | null,
  rowError: RowError | null,
): SheetViewModel {
  const needle = ui.query.trim().toLowerCase();
  const searching = needle.length > 0;
  let affordableAt = 0;
  const track = (offer: { price: number; direction?: string } | null | undefined) => {
    if (offer && offer.price > affordableAt) affordableAt = offer.price;
  };
  const trackStep = (r: ProgramStepRowView) => {
    track(r.pair.up);
    for (const s of r.activeScaling) track(s.pair.up);
    if (r.scalingOpen) for (const s of r.availableScaling) track(s.pair.up);
  };
  const trackEq = (eq: EquippedProgramView) => {
    track(eq.headerUp);
    if (!eq.expanded) return;
    for (const s of eq.selectors) if (s.open) for (const o of s.options) track(o.offer);
    for (const r of eq.rechargeSources) track(r.step?.up);
    if (eq.rechargeAddOpen) for (const c of eq.rechargeChoices) track(c.offer);
    for (const r of eq.activeRows) trackStep(r);
    for (const r of eq.removalRows) track(r.offer);
    for (const e of eq.effects) {
      track(e.headerUp);
      if (!e.expanded) continue;
      for (const s of e.selectors) if (s.open) for (const o of s.options) track(o.offer);
      for (const r of e.params) trackStep(r);
      if (e.orphanOpen) for (const s of e.orphanScaling) track(s.pair.up);
    }
    if (eq.scalingOpen) for (const r of eq.uninvestedScalingRows) trackStep(r);
    if (eq.addEffectsOpen) for (const r of eq.additionRows) track(r.offer);
  };

  const chassisStat = model.stats.find(s => s.id === "chassis");
  const groupOrder: string[] = [];
  const groupBuckets = new Map<string, StatRowView[]>();
  for (const s of model.stats) {
    const gid = s.group?.trim() || "other";
    if (!groupBuckets.has(gid)) { groupOrder.push(gid); groupBuckets.set(gid, []); }
    if (searching && !matchesQuery(needle, s.label, s.id, humanizeGroup(gid), s.summary, s.counterplay, s.rowHint)) continue;
    const rowKey = `stat:${s.id}`;
    track(s.next);
    groupBuckets.get(gid)!.push({
      rowKey, id: s.id, label: s.label, unit: s.unit, group: gid,
      level: s.level, maxLevel: s.maxLevel, pips: computePips(s.level, s.maxLevel),
      currentText: s.unit ? `${s.value} ${s.unit}` : String(s.value),
      nextText: s.next ? s.next.after : null, detail: s.detail,
      summary: s.summary, counterplay: s.counterplay, rowHint: s.rowHint,
      up: s.next, down: s.prev, notice: noticeFor(rowKey, feedback, rowError),
    });
  }
  const bodyGroups: BodyGroupView[] = [];
  for (const gid of groupOrder) {
    const rows = groupBuckets.get(gid) ?? [];
    if (searching && rows.length === 0) continue;
    bodyGroups.push({
      id: gid, rowKey: `group:${gid}`, label: humanizeGroup(gid),
      collapsed: searching ? false : ui.collapsedGroups.has(gid), rows,
    });
  }

  const visibleIndices: number[] = [];
  let firstHiddenEmpty = -1;
  for (let i = 0; i < model.slots.length; i++) {
    if (i < PRIMARY_VISIBLE_SLOTS || model.slots[i].spell !== null || ui.openStarterSlot === i) visibleIndices.push(i);
    else if (firstHiddenEmpty < 0) firstHiddenEmpty = i;
  }
  if (!visibleIndices.some(i => model.slots[i].spell === null) && firstHiddenEmpty >= 0 && model.starters.length > 0) {
    visibleIndices.push(firstHiddenEmpty);
  }

  const cheapestStarter = model.starters[0] ?? null;
  const programSlots: ProgramSlotView[] = [];
  let searchStarterShown = false;
  for (const i of visibleIndices) {
    const s = model.slots[i];
    const keyLabel = slotKey(i);
    if (s.spell) {
      const equipped = buildEquippedProgramView(s, i, keyLabel, ui, needle, feedback, rowError);
      if (equipped) { trackEq(equipped); programSlots.push(equipped); }
      continue;
    }
    const matchingStarters = model.starters
      .filter(o => matchesQuery(needle, o.name, o.id, o.after, o.summary, o.counterplay, o.family, ...o.facts.map(f => `${f.label} ${f.value}`)))
      .map((offer): StarterChoiceView => ({
        rowKey: `starter:${i}:${offer.id}`, offer, family: offer.family, summary: offer.summary,
        counterplay: offer.counterplay, mainBlock: offer.mainBlock, slotIndex: i,
        notice: noticeFor(`starter:${i}:${offer.id}`, feedback, rowError),
      }));
    const open = searching ? !searchStarterShown && matchingStarters.length > 0 : ui.openStarterSlot === i && model.starters.length > 0;
    if (searching && !open && !matchesQuery(needle, keyLabel, "empty")) continue;
    if (open && searching) searchStarterShown = true;
    if (cheapestStarter) track(cheapestStarter);
    const grouped = open ? groupByFamily(matchingStarters, "starters", ui) : { groups: [], families: [], active: "all" as const };
    if (open) for (const c of matchingStarters) track(c.offer);
    programSlots.push({
      kind: "empty", rowKey: `slot:${i}`, slotIndex: i, keyLabel, open,
      canOpen: model.starters.length > 0, minPrice: cheapestStarter?.price ?? null,
      minMissing: cheapestStarter?.missing ?? 0, lock: cheapestStarter?.lock ?? null,
      choices: open ? matchingStarters : [], choiceGroups: grouped.groups,
      choiceFamilies: grouped.families, activeFamily: grouped.active,
    });
  }

  const passives: EquippedProgramView[] = [];
  for (const p of model.passives) {
    const equipped = buildEquippedProgramView(p, null, null, ui, needle, feedback, rowError);
    if (equipped) { trackEq(equipped); passives.push(equipped); }
  }
  const matchingPassives = model.passiveOffers
    .filter(o => matchesQuery(needle, o.name, o.id, o.after, o.summary, o.counterplay, o.family, ...o.facts.map(f => `${f.label} ${f.value}`)))
    .map((offer): StarterChoiceView => ({
      rowKey: `padd:${offer.id}`, offer, family: offer.family, summary: offer.summary,
      counterplay: offer.counterplay, mainBlock: offer.mainBlock,
      notice: noticeFor(`padd:${offer.id}`, feedback, rowError),
    }));
  const addPassiveOpen = searching ? matchingPassives.length > 0 : ui.addPassiveOpen && model.passiveOffers.length > 0;
  const groupedPassives = addPassiveOpen
    ? groupByFamily(matchingPassives, "passives", ui)
    : { groups: [], families: [], active: "all" as const };
  if (addPassiveOpen) for (const c of matchingPassives) track(c.offer);
  else track(model.passiveOffers[0]);

  const innate = model.innate && (!searching || matchesQuery(needle, model.innate.name ?? model.innate.id, uplinkKey, "innate"))
    ? { key: uplinkKey, name: model.innate.name ?? "Uplink", spell: model.innate }
    : null;
  const addPassiveRowKey = "passive-add-toggle";
  const passiveChoices = addPassiveOpen ? matchingPassives : [];

  return {
    credits: model.credits, canShop: model.canShop, pending: model.pending, query: ui.query, searching,
    chassisLevel: chassisStat?.level ?? 0,
    chassisRadius: chassisStat?.value ?? 0.5,
    chassisBonusHp: model.chassisBonusHp,
    bodyGroups, programSlots, innate, passives, addPassiveOpen, addPassiveRowKey,
    passiveChoices, passiveGroups: groupedPassives.groups, passiveFamilies: groupedPassives.families,
    activePassiveFamily: groupedPassives.active, totalPassiveOffers: model.passiveOffers.length,
    navRows: collectNavRows(bodyGroups, programSlots, passives, addPassiveRowKey, model.passiveOffers.length > 0, addPassiveOpen, groupedPassives.groups),
    affordableAt,
  };
}
