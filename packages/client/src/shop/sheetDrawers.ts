// Drawer sub-renderers for the character-sheet shop: family filter pills, grouped starter/passive choosers,
// Program shape/mode/hit-rule selectors, and the recharge sources add/remove list.
import type { ProgramVisuals } from "../programs/visuals.ts";
import { button, el } from "./elements.ts";
import { familyMeta, type FamilyMeta, type ShopFamily } from "./sheetCopy.ts";
import { blockIconTile, familyIconTile } from "./sheetIcons.ts";
import {
  attachRowNotice, bindInspect, drawPrice, drawPriceDelta, drawRemoveButton, drawSingleBuyButton,
  drawStepButtons, programArt, tileImage, type RowCallbacks,
} from "./sheetControls.ts";
import type {
  FamilyGroupView, ProgramSelectorView, RechargeAddChoiceView, RechargeSourceItemView, StarterChoiceView,
} from "./sheetTypes.ts";

/** Compact family filter chips for multi-family drawers (starters, passives, add-effect). */
export function drawFamilyBar(
  parent: HTMLElement,
  families: readonly FamilyMeta[],
  active: ShopFamily | "all",
  filterKey: string,
  cb: RowCallbacks,
): void {
  if (families.length < 2) return;
  const bar = el("div", "family-bar", parent);
  bar.setAttribute("role", "tablist");
  const allBtn = button(active === "all" ? "family-chip active" : "family-chip", bar, "All");
  allBtn.setAttribute("aria-selected", String(active === "all"));
  allBtn.addEventListener("pointerdown", ev => ev.stopPropagation());
  allBtn.addEventListener("click", ev => { ev.stopPropagation(); cb.setFamilyFilter(filterKey, "all"); });
  for (const fm of families) {
    const on = active === fm.id;
    const chip = button(on ? "family-chip active" : "family-chip", bar, fm.shortLabel);
    chip.dataset.family = fm.id;
    chip.setAttribute("aria-selected", String(on));
    chip.addEventListener("pointerdown", ev => ev.stopPropagation());
    chip.addEventListener("click", ev => { ev.stopPropagation(); cb.setFamilyFilter(filterKey, on ? "all" : fm.id); });
  }
}

/** Renders family group headings matching docs/rules/buyable.md around chooser items. */
export function drawFamilyGroups<T>(
  parent: HTMLElement,
  groups: readonly FamilyGroupView<T>[],
  drawItem: (container: HTMLElement, item: T) => void,
  emptyText: string,
): void {
  if (groups.length === 0) {
    el("p", "drawer-empty", parent, emptyText);
    return;
  }
  const single = groups.length === 1;
  for (const g of groups) {
    const sec = el("div", "family-group", parent);
    if (!single) {
      const head = el("div", "family-head", sec);
      tileImage(head, familyIconTile(g.id), "family-icon");
      el("span", "family-label", head, g.label);
      el("span", "family-count ui-num", head, String(g.items.length));
    }
    for (const item of g.items) drawItem(sec, item);
  }
}

/** Renders Shape, Activation Mode, Hit rule, and compact block Mode selectors inside an expanded Program. */
export function drawSelectors(
  parent: HTMLElement,
  selectors: readonly ProgramSelectorView[],
  activeKey: string | null,
  cb: RowCallbacks,
): void {
  if (selectors.length === 0) return;
  const wrap = el("div", "selector-section", parent);
  const primary = selectors.filter(s => s.kind !== "mode");
  const secondary = selectors.filter(s => s.kind === "mode");

  const renderPill = (container: HTMLElement, sel: ProgramSelectorView, compact: boolean) => {
    const cls = `${compact ? "selector-pill compact" : "selector-pill"}${sel.open ? " open" : ""}`;
    const pill = button(cls, container, "");
    pill.dataset.rowKey = sel.rowKey;
    pill.dataset.focus = sel.rowKey;
    pill.dataset.selectorKind = sel.kind;
    pill.tabIndex = activeKey === sel.rowKey ? 0 : -1;
    pill.setAttribute("aria-expanded", String(sel.open));
    if (!compact) tileImage(pill, blockIconTile(sel.currentBlock), "sel-icon");
    const text = el("span", compact ? "sel-text inline" : "sel-text", pill);
    el("span", "sel-label", text, sel.label);
    el("span", "sel-val", text, sel.current);
    el("span", sel.open ? "row-chev open" : "row-chev", pill, "▸").setAttribute("aria-hidden", "true");
    pill.addEventListener("focus", () => cb.focusRow(sel.rowKey));
    pill.addEventListener("click", ev => { ev.stopPropagation(); cb.toggleSelector(sel.rowKey); });
    bindInspect(pill, {
      title: `${sel.label}: ${sel.current}`,
      badge: `${sel.options.length} choices`,
      summary: sel.copy.summary,
      counterplay: sel.copy.counterplay,
      side: "right",
    }, cb);
  };

  if (primary.length > 0) {
    const strip = el("div", "selector-strip primary", wrap);
    for (const sel of primary) renderPill(strip, sel, false);
  }
  if (secondary.length > 0) {
    const strip = el("div", "selector-strip secondary", wrap);
    for (const sel of secondary) renderPill(strip, sel, true);
  }

  for (const sel of selectors) {
    if (!sel.open) continue;
    const tray = el("div", "selector-tray", wrap);
    tray.dataset.selectorTray = sel.kind;
    tray.dataset.scrollKey = `tray:${sel.rowKey}`;
    const head = el("div", "selector-tray-head", tray);
    el("span", "", head, `Switch ${sel.label.toLowerCase()} (current: ${sel.current})`);
    const close = button("selector-tray-close", head, "×", "Close choices");
    close.addEventListener("click", ev => { ev.stopPropagation(); cb.toggleSelector(sel.rowKey); });

    for (const opt of sel.options) {
      const row = el("div", "sheet-row sub-row selector-option", tray);
      row.dataset.rowKey = opt.rowKey;
      row.tabIndex = activeKey === opt.rowKey ? 0 : -1;
      row.addEventListener("focus", () => cb.focusRow(opt.rowKey));
      tileImage(row, blockIconTile(opt.block), "sub-tile");

      const info = el("div", "row-ident", row);
      el("span", "row-name", info, opt.label);
      el("span", "row-sub-text", info, opt.copy.summary);

      const dimmed = !!opt.offer.lock && !(opt.offer.refund > 0 && opt.offer.price === 0);
      drawPriceDelta(row, opt.offer.price, opt.offer.refund, dimmed);
      const deltaText = opt.offer.refund > 0 && opt.offer.price === 0
        ? `Refund +${opt.offer.refund} CR`
        : `${opt.offer.price} CR`;
      const title = [`Switch ${sel.label} to ${opt.label}`, deltaText, opt.offer.lock].filter(Boolean).join(" · ");
      drawSingleBuyButton(row, opt.offer, `selopt-${opt.offer.id}`, title, () => cb.buy(opt.offer, opt.rowKey), "✓");
      attachRowNotice(row, tray, opt.notice);
      bindInspect(row, {
        title: `${sel.label}: ${opt.label}`,
        badge: deltaText,
        summary: opt.copy.summary,
        counterplay: opt.copy.counterplay,
        side: "right",
      }, cb);
    }
  }
}

/** Renders the Program's recharge sources list with inline +/- tuning, removal, and + add source picker. */
export function drawRechargeSection(
  parent: HTMLElement,
  programId: string,
  sources: readonly RechargeSourceItemView[],
  choices: readonly RechargeAddChoiceView[],
  addOpen: boolean,
  addRowKey: string,
  activeKey: string | null,
  cb: RowCallbacks,
): void {
  if (sources.length === 0 && choices.length === 0) return;
  const sec = el("div", "recharge-section", parent);
  const head = el("div", "recharge-head", sec);
  el("span", "recharge-title", head, `Recharge (${sources.length})`);
  if (choices.length > 0) {
    const toggle = button("drawer-link recharge-add-btn", head, `${addOpen ? "▾" : "+"} add source (${choices.length})`);
    toggle.dataset.rowKey = addRowKey;
    toggle.dataset.focus = `rch-add-${programId}`;
    toggle.tabIndex = activeKey === addRowKey ? 0 : -1;
    toggle.setAttribute("aria-expanded", String(addOpen));
    toggle.addEventListener("focus", () => cb.focusRow(addRowKey));
    toggle.addEventListener("click", ev => { ev.stopPropagation(); cb.toggleRechargeAdd(programId); });
  }

  for (const r of sources) {
    const row = el("div", "sheet-row sub-row recharge-row", sec);
    row.dataset.rowKey = r.rowKey;
    row.tabIndex = activeKey === r.rowKey ? 0 : -1;
    row.addEventListener("focus", () => cb.focusRow(r.rowKey));
    tileImage(row, blockIconTile(r.block), "sub-tile");

    const info = el("div", "row-ident", row);
    const shortRaw = r.label.replace(/^Recharge\s+/i, "");
    const shortLabel = shortRaw ? shortRaw.charAt(0).toUpperCase() + shortRaw.slice(1) : r.label;
    el("span", "row-name", info, shortLabel);
    const valText = r.step ? (r.step.next ? `${r.step.current} → ${r.step.next}` : r.step.current) : "Active";
    el("span", "row-sub-text ui-num", info, valText);

    if (r.step) {
      drawPrice(row, r.step.up ? r.step.up.price : null, !r.step.up || !!r.step.up.lock);
      drawStepButtons(row, {
        rowKey: r.rowKey,
        focusBase: r.rowKey,
        up: r.step.up,
        down: r.step.down,
        upTitle: r.step.up ? `${r.label} · ${r.step.up.before} → ${r.step.up.after}` : r.label,
        downTitle: r.step.down ? `Lower ${r.label} · ${r.step.down.before} → ${r.step.down.after}` : r.label,
        repeat: true,
      }, cb);
    }
    if (r.remove) drawRemoveButton(row, r.remove, `remove:${r.rowKey}`, r.rowKey, r.label, cb);
    attachRowNotice(row, sec, r.notice);
    bindInspect(row, {
      title: r.label,
      badge: "Recharge source",
      summary: r.copy.summary,
      counterplay: r.copy.counterplay,
      side: "right",
    }, cb);
  }

  if (addOpen && choices.length > 0) {
    const sub = el("div", "drawer-sub recharge-choices", sec);
    sub.dataset.scrollKey = `rch:${programId}`;
    for (const c of choices) {
      const row = el("div", "sheet-row sub-row add-choice-row", sub);
      row.dataset.rowKey = c.rowKey;
      row.tabIndex = activeKey === c.rowKey ? 0 : -1;
      row.addEventListener("focus", () => cb.focusRow(c.rowKey));
      tileImage(row, blockIconTile(c.block), "sub-tile");

      const info = el("div", "row-ident", row);
      el("span", "row-name", info, c.label);
      el("span", "row-sub-text ui-num", info, c.value);
      drawPrice(row, c.offer.price, !!c.offer.lock);
      const title = [`Add ${c.label} (${c.value})`, `${c.offer.price} CR`, c.offer.lock].filter(Boolean).join(" · ");
      drawSingleBuyButton(row, c.offer, `radd-${c.offer.id}`, title, () => cb.buy(c.offer, c.rowKey));
      attachRowNotice(row, sub, c.notice);
      bindInspect(row, {
        title: c.label,
        badge: `${c.offer.price} CR`,
        summary: c.copy.summary,
        counterplay: c.copy.counterplay,
        side: "right",
      }, cb);
    }
  }
}

export function drawStarterChoiceRow(
  parent: HTMLElement,
  c: StarterChoiceView,
  visuals: ProgramVisuals,
  isPassive: boolean,
  activeKey: string | null,
  cb: RowCallbacks,
): void {
  const o = c.offer;
  const row = el("div", "sheet-row picker-row", parent);
  row.dataset.rowKey = c.rowKey;
  row.tabIndex = activeKey === c.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(c.rowKey));
  bindInspect(row, {
    title: o.name,
    badge: `${familyMeta(c.family).label} · ${o.price} CR`,
    summary: c.summary,
    counterplay: c.counterplay,
    side: "right",
  }, cb);

  programArt(row, o.spell, visuals, isPassive, c.mainBlock);
  const info = el("div", "row-ident", row);
  el("span", "row-name", info, o.name);
  const sub = o.facts.length > 0 ? o.facts.map(f => `${f.label} ${f.value}`).join(" · ") : o.after;
  el("span", "row-sub-text", info, sub);
  drawPrice(row, o.price, !!o.lock);
  const title = [`Buy ${o.name}`, `${o.price} CR`, o.lock].filter(Boolean).join(" · ");
  drawSingleBuyButton(row, o, `offer-${c.rowKey}`, title, () => {
    cb.buy(o, c.rowKey, c.slotIndex, c.slotIndex !== undefined ? o.spell : undefined);
  });
  attachRowNotice(row, parent, c.notice);
}

export function drawPassiveChoices(
  parent: HTMLElement,
  groups: readonly FamilyGroupView<StarterChoiceView>[],
  families: readonly FamilyMeta[],
  activeFamily: ShopFamily | "all",
  visuals: ProgramVisuals,
  activeKey: string | null,
  cb: RowCallbacks,
): void {
  const drawer = el("div", "prog-drawer passive-drawer grouped-drawer", parent);
  drawFamilyBar(drawer, families, activeFamily, "passives", cb);
  const list = el("div", "drawer-scroll", drawer);
  list.dataset.scrollKey = "drawer:passives";
  drawFamilyGroups(list, groups, (grp, c) => drawStarterChoiceRow(grp, c, visuals, true, activeKey, cb), "No matching passives.");
}
