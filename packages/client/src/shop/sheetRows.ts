import { markSellLock } from "./sellLockControl.ts";
// Top-level row renderers for the character-sheet shop: Body stats, empty Program slots, and equipped Programs/Passives.
import { iconElement, type ProgramVisuals } from "../programs/visuals.ts";
import { button, el } from "./elements.ts";
import {
  attachRowNotice, bindInspect, drawPips, drawPrice, drawStepButtons,
  programArt, statIcon, type RowCallbacks,
} from "./sheetControls.ts";
import { drawFamilyBar, drawFamilyGroups, drawPassiveChoices, drawRechargeSection, drawSelectors, drawStarterChoiceRow } from "./sheetDrawers.ts";
import { drawBlockAddRow, drawBlockRemoveRow, drawEffectBlock, drawStepPairRow } from "./sheetEffectRows.ts";
import type { EmptySlotView, EquippedProgramView, SheetViewModel, StatRowView } from "./sheetTypes.ts";

export { sectionHeaderIcon, type RowCallbacks } from "./sheetControls.ts";

export function drawStatRow(parent: HTMLElement, s: StatRowView, activeKey: string | null, cb: RowCallbacks): void {
  const row = el("div", s.rowHint ? "sheet-row stat-row has-hint" : "sheet-row stat-row", parent);
  row.dataset.rowKey = s.rowKey;
  row.tabIndex = activeKey === s.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(s.rowKey));
  row.addEventListener("click", () => cb.focusRow(s.rowKey));
  bindInspect(row, {
    title: s.label,
    badge: `Lv ${s.level}`,
    summary: s.summary,
    counterplay: s.counterplay,
    side: "body",
  }, cb);

  statIcon(row, s.id);

  const nameCol = el("div", "row-ident", row);
  const title = el("span", "row-name", nameCol, s.label);
  title.title = s.detail;
  const meta = el("div", "row-sub", nameCol);
  el("span", "row-lv ui-num", meta, `Lv ${s.level}`);
  drawPips(meta, s.pips);
  if (s.rowHint) el("span", "stat-hint", nameCol, s.rowHint);

  const vals = el("div", "stat-vals ui-num", row);
  el("b", "val-now", vals, s.currentText);
  if (s.nextText) {
    el("span", "val-arrow", vals, "→");
    el("span", "val-next", vals, s.nextText);
  } else {
    el("span", "val-max", vals, "Max");
  }

  drawPrice(row, s.up ? s.up.price : null, !s.up || !!s.up.lock);
  drawStepButtons(row, {
    rowKey: s.rowKey,
    focusBase: `stat-${s.id}`,
    up: s.up,
    down: s.down,
    upTitle: s.up ? `${s.label} · ${s.up.before} → ${s.up.after}` : s.label,
    downTitle: s.down ? `Sell ${s.label} · ${s.down.before} → ${s.down.after}` : `Sell ${s.label}`,
    repeat: true,
  }, cb);
  attachRowNotice(row, parent, s.notice);
}

export function drawEmptySlotRow(parent: HTMLElement, s: EmptySlotView, visuals: ProgramVisuals, activeKey: string | null, cb: RowCallbacks): void {
  const wrap = el("div", "prog-block empty-slot-block", parent);
  const row = el("div", s.open ? "sheet-row prog-row empty open" : "sheet-row prog-row empty", wrap);
  row.dataset.rowKey = s.rowKey;
  row.dataset.focus = `slot-${s.slotIndex}`;
  row.tabIndex = activeKey === s.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(s.rowKey));
  row.addEventListener("click", () => {
    cb.focusRow(s.rowKey);
    if (s.canOpen) cb.toggleStarterSlot(s.slotIndex);
  });

  el("kbd", "slot-key", row, s.keyLabel);
  el("span", "empty-socket-icon", row, "+").setAttribute("aria-hidden", "true");
  const ident = el("div", "row-ident", row);
  el("span", "row-name dim", ident, s.canOpen ? "Empty slot" : "Build full");
  if (s.canOpen) el("span", "row-sub-text", ident, s.open ? `Choose from ${s.choices.length} starters` : "Click + to install");

  if (s.minPrice !== null) drawPrice(row, s.minPrice, !!s.lock);
  drawStepButtons(row, {
    rowKey: s.rowKey,
    focusBase: `empty-${s.slotIndex}`,
    up: null,
    down: null,
    upTitle: `Choose starter for ${s.keyLabel}`,
    downTitle: `Empty slot ${s.keyLabel}`,
    onCustomUp: () => cb.toggleStarterSlot(s.slotIndex),
    customUpDisabled: !s.canOpen,
    customUpPrice: s.minPrice,
    customUpMissing: s.minMissing,
    customUpLock: s.lock,
  }, cb);

  if (s.open) {
    const drawer = el("div", "prog-drawer starter-drawer grouped-drawer", wrap);
    drawFamilyBar(drawer, s.choiceFamilies, s.activeFamily, "starters", cb);
    const list = el("div", "drawer-scroll", drawer);
    list.dataset.scrollKey = `drawer:starters`;
    drawFamilyGroups(list, s.choiceGroups, (grp, choice) => drawStarterChoiceRow(grp, choice, visuals, false, activeKey, cb), "No matching starters.");
  }
}

export function drawEquippedRow(
  parent: HTMLElement,
  eq: EquippedProgramView,
  visuals: ProgramVisuals,
  isPassive: boolean,
  activeKey: string | null,
  cb: RowCallbacks,
): void {
  const block = el("div", eq.expanded ? "prog-block expanded" : "prog-block", parent);
  const row = el("div", "sheet-row prog-row", block);
  row.dataset.rowKey = eq.rowKey;
  row.dataset.focus = eq.slotIndex !== null ? `slot-${eq.slotIndex}` : `passive-${eq.programId}`;
  row.tabIndex = activeKey === eq.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(eq.rowKey));
  row.addEventListener("click", () => {
    cb.focusRow(eq.rowKey);
    cb.toggleProgram(eq.programId);
  });
  bindInspect(row, {
    title: eq.name,
    badge: isPassive ? "Passive Daemon" : `Slot ${eq.keyLabel ?? ""}`,
    summary: eq.summary,
    counterplay: eq.counterplay,
    side: "right",
  }, cb);

  if (eq.keyLabel) el("kbd", "slot-key", row, eq.keyLabel);
  programArt(row, eq.spell, visuals, isPassive, eq.mainBlock);

  const ident = el("div", "row-ident", row);
  const headLine = el("div", "prog-title-line", ident);
  el("span", "row-name", headLine, eq.name);
  el("span", eq.expanded ? "row-chev open" : "row-chev", headLine, "▸").setAttribute("aria-hidden", "true");
  const meta = el("div", "row-sub", ident);
  el("span", "row-lv ui-num", meta, `Lv ${eq.investedLevel}`);
  drawPips(meta, eq.pips);
  if (eq.summaryText) el("span", "prog-summary ui-num", meta, eq.summaryText);

  drawPrice(row, eq.headerUp ? eq.headerUp.price : eq.programPrice, !eq.headerUp || !!eq.headerUp.lock);
  drawStepButtons(row, {
    rowKey: eq.rowKey,
    focusBase: `prog-${eq.programId}`,
    up: eq.headerUp,
    down: eq.headerDown,
    upTitle: eq.headerUp ? `${eq.name} · ${eq.headerUp.name} (${eq.headerUp.before} → ${eq.headerUp.after})` : eq.name,
    downTitle: eq.headerDownSells
      ? `Sell ${eq.name}`
      : eq.headerDown ? `${eq.name} · lower ${eq.headerDown.name}` : `Sell ${eq.name}`,
    downRefundLabel: eq.headerDown && eq.headerDown.refund > 0 ? `Refund ${eq.headerDown.refund}` : undefined,
    repeat: !eq.headerDownSells,
  }, cb);
  attachRowNotice(row, block, eq.notice);

  if (!eq.expanded) return;

  const drawer = el("div", "prog-drawer", block);
  drawSelectors(drawer, eq.selectors, activeKey, cb);
  drawRechargeSection(drawer, eq.programId, eq.rechargeSources, eq.rechargeChoices, eq.rechargeAddOpen, eq.rechargeAddRowKey, activeKey, cb);
  for (const eff of eq.effects) drawEffectBlock(drawer, eff, activeKey, cb);
  for (const r of eq.activeRows) drawStepPairRow(drawer, r, activeKey, cb);
  for (const r of eq.removalRows) drawBlockRemoveRow(drawer, r, activeKey, cb);

  const actions = el("div", "drawer-actions", drawer);
  if (eq.additionRows.length > 0) {
    const t = button("drawer-link", actions, `${eq.addEffectsOpen ? "▾" : "+"} add effect (${eq.additionRows.length})`);
    t.dataset.rowKey = eq.addEffectsRowKey;
    t.tabIndex = activeKey === eq.addEffectsRowKey ? 0 : -1;
    t.setAttribute("aria-expanded", String(eq.addEffectsOpen));
    t.addEventListener("focus", () => cb.focusRow(eq.addEffectsRowKey));
    t.addEventListener("pointerdown", ev => ev.stopPropagation());
    t.addEventListener("click", () => cb.toggleAddEffects(eq.programId));
  }
  if (eq.uninvestedScalingRows.length > 0) {
    const t = button("drawer-link subtle", actions, `${eq.scalingOpen ? "▾" : "+"} tuning (${eq.uninvestedScalingRows.length})`);
    t.dataset.rowKey = eq.scalingRowKey;
    t.tabIndex = activeKey === eq.scalingRowKey ? 0 : -1;
    t.setAttribute("aria-expanded", String(eq.scalingOpen));
    t.addEventListener("focus", () => cb.focusRow(eq.scalingRowKey));
    t.addEventListener("pointerdown", ev => ev.stopPropagation());
    t.addEventListener("click", () => cb.toggleAddScaling(eq.programId));
  }
  const edit = button("drawer-action", actions, "Editor ›");
  edit.addEventListener("click", () => cb.editProgram(eq.spell));
  if (eq.removeOffer && !eq.headerDownSells) {
    const rem = eq.removeOffer;
    const sell = button("drawer-action sell-all", actions, `Sell +${rem.refund}`);
    sell.disabled = !!rem.lock;
    sell.dataset.offer = rem.id;
    markSellLock(sell, rem);
    sell.title = `Sell ${eq.name} · +${rem.refund} CR`;
    sell.addEventListener("pointerdown", ev => ev.stopPropagation());
    sell.addEventListener("click", () => { if (!sell.disabled) cb.buy(rem, eq.rowKey); });
  }

  if (eq.addEffectsOpen && eq.additionRows.length > 0) {
    const sub = el("div", "drawer-sub grouped-drawer", drawer);
    drawFamilyBar(sub, eq.additionFamilies, eq.activeAdditionFamily, `add:${eq.programId}`, cb);
    const list = el("div", "drawer-scroll", sub);
    list.dataset.scrollKey = `drawer:add:${eq.programId}`;
    drawFamilyGroups(list, eq.additionGroups, (grp, r) => drawBlockAddRow(grp, r, activeKey, cb), "No matching effects.");
  }
  if (eq.scalingOpen && eq.uninvestedScalingRows.length > 0) {
    const sub = el("div", "drawer-sub", drawer);
    for (const r of eq.uninvestedScalingRows) drawStepPairRow(sub, r, activeKey, cb);
  }
}

export function drawSheetColumns(
  bodyList: HTMLElement, progList: HTMLElement, passiveList: HTMLElement,
  vm: SheetViewModel, visuals: ProgramVisuals, activeKey: string | null,
  cb: RowCallbacks, toggleGroup: (id: string) => void, toggleAddPassive: () => void,
): void {
  bodyList.replaceChildren();
  for (const g of vm.bodyGroups) {
    const grp = el("div", "body-group", bodyList);
    const head = button("group-toggle", grp, "");
    head.dataset.rowKey = g.rowKey;
    head.tabIndex = activeKey === g.rowKey ? 0 : -1;
    head.setAttribute("aria-expanded", String(!g.collapsed));
    el("span", g.collapsed ? "row-chev" : "row-chev open", head, "▸").setAttribute("aria-hidden", "true");
    el("span", "group-label", head, g.label);
    el("span", "group-count ui-num", head, String(g.rows.length));
    head.addEventListener("focus", () => cb.focusRow(g.rowKey));
    head.addEventListener("click", () => toggleGroup(g.id));
    if (!g.collapsed) { const list = el("div", "group-rows", grp); for (const s of g.rows) drawStatRow(list, s, activeKey, cb); }
  }
  if (vm.bodyGroups.length === 0) el("p", "drawer-empty", bodyList, "No matching Body stats.");

  progList.replaceChildren();
  for (const slot of vm.programSlots) {
    if (slot.kind === "equipped") drawEquippedRow(progList, slot, visuals, false, activeKey, cb);
    else drawEmptySlotRow(progList, slot, visuals, activeKey, cb);
  }
  if (vm.innate) {
    const native = el("div", "sheet-row prog-row innate-slot", progList);
    const uplink = visuals.of(vm.innate.spell);
    native.title = uplink?.desc.summary ?? "Return to your base";
    el("kbd", "slot-key", native, vm.innate.key);
    native.append(iconElement(uplink));
    const ident = el("div", "row-ident", native);
    el("span", "row-name", ident, vm.innate.name);
    el("span", "row-sub-text", ident, "Innate · Return to base");
    el("span", "innate-tag", native, "Innate");
  }
  if (vm.programSlots.length === 0 && !vm.innate) el("p", "drawer-empty", progList, "No matching Programs.");

  passiveList.replaceChildren();
  for (const p of vm.passives) drawEquippedRow(passiveList, p, visuals, true, activeKey, cb);
  if (vm.totalPassiveOffers > 0) {
    const addToggle = button("drawer-toggle passive-add-btn", passiveList, `${vm.addPassiveOpen ? "▾" : "+"} add passive (${vm.totalPassiveOffers})`);
    addToggle.dataset.rowKey = vm.addPassiveRowKey;
    addToggle.tabIndex = activeKey === vm.addPassiveRowKey ? 0 : -1;
    addToggle.setAttribute("aria-expanded", String(vm.addPassiveOpen));
    addToggle.addEventListener("focus", () => cb.focusRow(vm.addPassiveRowKey));
    addToggle.addEventListener("click", toggleAddPassive);
    if (vm.addPassiveOpen) drawPassiveChoices(passiveList, vm.passiveGroups, vm.passiveFamilies, vm.activePassiveFamily, visuals, activeKey, cb);
  } else if (vm.passives.length === 0) el("p", "drawer-empty", passiveList, "Program limit reached.");
}
