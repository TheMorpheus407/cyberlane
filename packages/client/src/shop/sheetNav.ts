// Pure row-order collection, step lookup, and expand/collapse helpers for sheet keyboard navigation.
import type { ProgramDef } from "@cyberlane/protocol";
import type { PricedOffer } from "./characterModel.ts";
import type {
  BodyGroupView, EquippedProgramView, FamilyGroupView, ProgramSlotView, ProgramStepRowView,
  SheetUiState, SheetViewModel, StarterChoiceView,
} from "./sheetTypes.ts";

export interface StepHit {
  offer: PricedOffer;
  slotIndex?: number;
  spell?: ProgramDef;
}

function pushStepRow(nav: string[], r: ProgramStepRowView): void {
  nav.push(r.rowKey);
  for (const s of r.activeScaling) nav.push(s.rowKey);
  if (r.availableScaling.length > 0) {
    nav.push(r.scalingRowKey);
    if (r.scalingOpen) for (const group of r.scalingGroups) for (const s of group.items) nav.push(s.rowKey);
  }
}

export function collectNavRows(
  bodyGroups: BodyGroupView[],
  programSlots: ProgramSlotView[],
  passives: EquippedProgramView[],
  addPassiveRowKey: string,
  hasPassiveOffers: boolean,
  addPassiveOpen: boolean,
  passiveGroups: FamilyGroupView<StarterChoiceView>[],
): string[] {
  const nav: string[] = [];
  for (const g of bodyGroups) {
    nav.push(g.rowKey);
    if (!g.collapsed) for (const r of g.rows) nav.push(r.rowKey);
  }
  const pushEq = (eq: EquippedProgramView) => {
    nav.push(eq.rowKey);
    if (!eq.expanded) return;
    for (const s of eq.selectors) {
      nav.push(s.rowKey);
      if (s.open) for (const o of s.options) nav.push(o.rowKey);
    }
    for (const r of eq.rechargeSources) nav.push(r.rowKey);
    if (eq.rechargeChoices.length > 0) {
      nav.push(eq.rechargeAddRowKey);
      if (eq.rechargeAddOpen) for (const c of eq.rechargeChoices) nav.push(c.rowKey);
    }
    for (const r of eq.activeRows) pushStepRow(nav, r);
    for (const eff of eq.effects) {
      nav.push(eff.rowKey);
      if (!eff.expanded) continue;
      for (const s of eff.selectors) {
        nav.push(s.rowKey);
        if (s.open) for (const o of s.options) nav.push(o.rowKey);
      }
      for (const r of eff.params) pushStepRow(nav, r);
      if (eff.orphanScaling.length > 0) {
        nav.push(eff.orphanRowKey);
        if (eff.orphanOpen) for (const s of eff.orphanScaling) nav.push(s.rowKey);
      }
    }
    for (const r of eq.removalRows) nav.push(r.rowKey);
    if (eq.additionRows.length > 0) {
      nav.push(eq.addEffectsRowKey);
      if (eq.addEffectsOpen) for (const g of eq.additionGroups) for (const r of g.items) nav.push(r.rowKey);
    }
    if (eq.uninvestedScalingRows.length > 0) {
      nav.push(eq.scalingRowKey);
      if (eq.scalingOpen) for (const r of eq.uninvestedScalingRows) pushStepRow(nav, r);
    }
  };
  for (const slot of programSlots) {
    if (slot.kind === "equipped") pushEq(slot);
    else {
      nav.push(slot.rowKey);
      if (slot.open) for (const g of slot.choiceGroups) for (const c of g.items) nav.push(c.rowKey);
    }
  }
  for (const p of passives) pushEq(p);
  if (hasPassiveOffers) {
    nav.push(addPassiveRowKey);
    if (addPassiveOpen) for (const g of passiveGroups) for (const c of g.items) nav.push(c.rowKey);
  }
  return nav;
}

function findInStepRow(r: ProgramStepRowView, rowKey: string, dir: "up" | "down"): StepHit | null {
  if (r.rowKey === rowKey) {
    const o = dir === "up" ? r.pair.up : r.pair.down;
    return o ? { offer: o } : null;
  }
  for (const s of [...r.activeScaling, ...r.availableScaling]) {
    if (s.rowKey === rowKey) {
      const o = dir === "up" ? s.pair.up : s.pair.down;
      return o ? { offer: o } : null;
    }
  }
  return null;
}

function findInEquipped(eq: EquippedProgramView, rowKey: string, dir: "up" | "down"): StepHit | null {
  if (eq.rowKey === rowKey) {
    const o = dir === "up" ? eq.headerUp : eq.headerDown;
    return o ? { offer: o } : null;
  }
  for (const s of eq.selectors) {
    const opt = s.options.find(o => o.rowKey === rowKey);
    if (opt && dir === "up") return { offer: opt.offer };
  }
  for (const r of [...eq.activeRows, ...eq.uninvestedScalingRows]) {
    const hit = findInStepRow(r, rowKey, dir);
    if (hit) return hit;
  }
  for (const eff of eq.effects) {
    if (eff.rowKey === rowKey) {
      const o = dir === "up" ? eff.headerUp : eff.headerDown;
      return o ? { offer: o } : null;
    }
    for (const s of eff.selectors) {
      const opt = s.options.find(o => o.rowKey === rowKey);
      if (opt && dir === "up") return { offer: opt.offer };
    }
    for (const r of [...eff.params, ...eff.orphanScaling]) {
      const hit = findInStepRow(r, rowKey, dir);
      if (hit) return hit;
    }
  }
  for (const r of eq.rechargeSources) {
    if (r.rowKey === rowKey) {
      const o = dir === "up" ? r.step?.up ?? null : r.step?.down ?? r.remove;
      return o ? { offer: o } : null;
    }
  }
  if (dir === "up") {
    const rAdd = eq.rechargeChoices.find(c => c.rowKey === rowKey);
    if (rAdd) return { offer: rAdd.offer };
    const add = eq.additionRows.find(r => r.rowKey === rowKey);
    if (add) return { offer: add.offer };
  } else {
    const rem = eq.removalRows.find(r => r.rowKey === rowKey);
    if (rem) return { offer: rem.offer };
  }
  return null;
}

export function findSheetStep(vm: SheetViewModel, rowKey: string, dir: "up" | "down"): StepHit | null {
  for (const g of vm.bodyGroups) {
    for (const s of g.rows) {
      if (s.rowKey === rowKey) {
        const o = dir === "up" ? s.up : s.down;
        return o ? { offer: o } : null;
      }
    }
  }
  for (const slot of vm.programSlots) {
    if (slot.kind === "equipped") {
      const hit = findInEquipped(slot, rowKey, dir);
      if (hit) return hit;
    } else if (dir === "up") {
      const choice = slot.choices.find(c => c.rowKey === rowKey);
      if (choice) return { offer: choice.offer, slotIndex: choice.slotIndex, spell: choice.offer.spell };
    }
  }
  for (const p of vm.passives) {
    const hit = findInEquipped(p, rowKey, dir);
    if (hit) return hit;
  }
  if (dir === "up") {
    const pChoice = vm.passiveChoices.find(c => c.rowKey === rowKey);
    if (pChoice) return { offer: pChoice.offer };
  }
  return null;
}

function toggleSetKey(set: Set<string>, key: string, current: boolean, want: boolean | null): boolean {
  const next = want === null ? !current : want;
  if (next === current) return false;
  if (next) set.add(key);
  else set.delete(key);
  return true;
}

function toggleInEquipped(ui: SheetUiState, eq: EquippedProgramView, rowKey: string, want: boolean | null): boolean {
  if (eq.rowKey === rowKey) return toggleSetKey(ui.expandedPrograms, eq.programId, eq.expanded, want);
  for (const s of eq.selectors) {
    if (s.rowKey === rowKey) return toggleSetKey(ui.openSelectors, s.rowKey, s.open, want);
  }
  for (const r of [...eq.activeRows, ...eq.uninvestedScalingRows]) {
    if (r.scalingRowKey === rowKey) return toggleSetKey(ui.openParamScaling, r.scalingRowKey, r.scalingOpen, want);
  }
  for (const eff of eq.effects) {
    if (eff.rowKey === rowKey) return toggleSetKey(ui.expandedEffects, eff.effectKey, eff.expanded, want);
    for (const s of eff.selectors) {
      if (s.rowKey === rowKey) return toggleSetKey(ui.openSelectors, s.rowKey, s.open, want);
    }
    for (const r of eff.params) {
      if (r.scalingRowKey === rowKey) return toggleSetKey(ui.openParamScaling, r.scalingRowKey, r.scalingOpen, want);
    }
    if (eff.orphanRowKey === rowKey) return toggleSetKey(ui.openParamScaling, eff.orphanRowKey, eff.orphanOpen, want);
  }
  if (eq.rechargeAddRowKey === rowKey) return toggleSetKey(ui.openRechargeAdd, eq.programId, eq.rechargeAddOpen, want);
  if (eq.scalingRowKey === rowKey) return toggleSetKey(ui.openAddScaling, eq.programId, eq.scalingOpen, want);
  if (eq.addEffectsRowKey === rowKey) return toggleSetKey(ui.openAddEffects, eq.programId, eq.addEffectsOpen, want);
  return false;
}

/** Mutates expand/collapse flags on `ui` for `rowKey`; returns true if UI state changed. */
export function toggleSheetRow(ui: SheetUiState, vm: SheetViewModel, rowKey: string, want: boolean | null): boolean {
  if (rowKey.startsWith("group:")) {
    const id = rowKey.slice(6);
    const collapsed = ui.collapsedGroups.has(id);
    const nextCollapsed = want === null ? !collapsed : !want;
    if (nextCollapsed === collapsed) return false;
    if (nextCollapsed) ui.collapsedGroups.add(id);
    else ui.collapsedGroups.delete(id);
    return true;
  }
  if (rowKey === vm.addPassiveRowKey) {
    const next = want === null ? !ui.addPassiveOpen : want;
    if (next === ui.addPassiveOpen) return false;
    ui.addPassiveOpen = next;
    return true;
  }
  for (const slot of vm.programSlots) {
    if (slot.kind === "empty" && slot.rowKey === rowKey && slot.canOpen) {
      const next = want === null ? !slot.open : want;
      if (next === slot.open) return false;
      ui.openStarterSlot = next ? slot.slotIndex : null;
      return true;
    }
    if (slot.kind === "equipped" && toggleInEquipped(ui, slot, rowKey, want)) return true;
  }
  for (const p of vm.passives) {
    if (toggleInEquipped(ui, p, rowKey, want)) return true;
  }
  return false;
}
