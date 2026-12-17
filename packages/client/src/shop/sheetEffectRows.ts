import { markSellLock } from "./sellLockControl.ts";
// Interior row renderers for expanded Programs and Effects: step pairs with per-value stat scaling,
// expandable Effect blocks (both base and added effects), block additions, and block removals.
import { button, el } from "./elements.ts";
import { familyMeta } from "./sheetCopy.ts";
import { blockIconTile, stepIconTile } from "./sheetIcons.ts";
import {
  attachRowNotice, bindInspect, drawPrice, drawSingleBuyButton,
  drawStepButtons, tileImage, type RowCallbacks,
} from "./sheetControls.ts";
import { drawSelectors } from "./sheetDrawers.ts";
import type { BlockAddRowView, BlockRemoveRowView, EffectRowView, ProgramStepRowView } from "./sheetTypes.ts";

/** Renders one parameter or scaling row, plus any active stat-scaling rows and its expandable `+ scaling (N)` chooser. */
export function drawStepPairRow(parent: HTMLElement, r: ProgramStepRowView, activeKey: string | null, cb: RowCallbacks): void {
  const p = r.pair;
  const row = el("div", p.kind === "scaling" ? "sheet-row sub-row scaling-row" : "sheet-row sub-row", parent);
  row.dataset.rowKey = r.rowKey;
  row.tabIndex = activeKey === r.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(r.rowKey));
  row.addEventListener("click", () => cb.focusRow(r.rowKey));
  bindInspect(row, {
    title: p.label,
    badge: p.kind === "scaling" ? "Scaling" : "Step",
    summary: r.copy.summary,
    counterplay: r.copy.counterplay,
    side: "right",
  }, cb);

  tileImage(row, stepIconTile(p.block, p.field, p.kind), "sub-tile");

  const info = el("div", "row-ident", row);
  el("span", "row-name", info, p.label);
  const readout = p.kind !== "scaling" && p.resolved
    ? p.resolved
    : p.next ? `${p.current} → ${p.next}` : p.current;
  const sub = el("span", "row-sub-text ui-num", info, readout);
  sub.title = readout;
  if (p.resolvedNext && p.kind === "scaling") sub.title = `Next: ${p.resolvedNext}`;

  drawPrice(row, p.up ? p.up.price : null, !p.up || !!p.up.lock);
  drawStepButtons(row, {
    rowKey: r.rowKey,
    focusBase: r.rowKey,
    up: p.up,
    down: p.down,
    upTitle: p.up ? `${p.label} · ${p.up.before} → ${p.up.after}` : p.label,
    downTitle: p.down ? `Lower ${p.label} · ${p.down.before} → ${p.down.after}` : `Lower ${p.label}`,
    repeat: true,
  }, cb);
  attachRowNotice(row, parent, r.notice);

  if (r.activeScaling.length > 0 || r.availableScaling.length > 0) {
    const scaleWrap = el("div", "param-scaling", parent);
    for (const s of r.activeScaling) drawStepPairRow(scaleWrap, s, activeKey, cb);
    if (r.availableScaling.length > 0) {
      const toggle = button(
        "drawer-link param-scaling-link",
        scaleWrap,
        `${r.scalingOpen ? "▾" : "+"} scaling (${r.availableScaling.length})`,
      );
      toggle.dataset.rowKey = r.scalingRowKey;
      toggle.dataset.focus = r.scalingRowKey;
      toggle.tabIndex = activeKey === r.scalingRowKey ? 0 : -1;
      toggle.setAttribute("aria-expanded", String(r.scalingOpen));
      toggle.addEventListener("focus", () => cb.focusRow(r.scalingRowKey));
      toggle.addEventListener("pointerdown", ev => ev.stopPropagation());
      toggle.addEventListener("click", ev => { ev.stopPropagation(); cb.toggleParamScaling(r.scalingRowKey); });
      if (r.scalingOpen) {
        const input = el("input", "shop-search scaling-search", scaleWrap);
        input.type = "search";
        input.placeholder = "Find a scaling stat…";
        input.setAttribute("aria-label", `Filter scaling for ${p.label}`);
        input.dataset.focus = `filter:${r.scalingRowKey}`;
        input.value = r.scalingQuery;
        input.addEventListener("input", () => cb.filterScaling(r.scalingRowKey, input.value));
        const list = el("div", "param-scaling-list", scaleWrap);
        list.dataset.scrollKey = r.scalingRowKey;
        input.addEventListener("keydown", event => {
          if (event.key === "ArrowDown") {
            event.preventDefault();
            list.querySelector<HTMLElement>("[data-row-key]")?.focus();
          }
        });
        for (const group of r.scalingGroups) {
          el("div", "family-head", list, group.label);
          for (const item of group.items) drawStepPairRow(list, item, activeKey, cb);
        }
        if (!r.scalingGroups.length) el("div", "picker-empty", list, "No matching stats.");
      }
    }
  }
}

/** Renders an expandable Effect row (both core and added effects) with its own selectors, level rows, and per-value scaling. */
export function drawEffectBlock(parent: HTMLElement, eff: EffectRowView, activeKey: string | null, cb: RowCallbacks): void {
  const wrap = el("div", eff.expanded ? "effect-block expanded" : "effect-block", parent);
  wrap.dataset.effectBlock = eff.block;
  const row = el("div", "sheet-row sub-row effect-head", wrap);
  row.dataset.rowKey = eff.rowKey;
  row.dataset.focus = eff.rowKey;
  row.tabIndex = activeKey === eff.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(eff.rowKey));
  row.addEventListener("click", () => {
    cb.focusRow(eff.rowKey);
    cb.toggleEffect(eff.effectKey);
  });
  bindInspect(row, {
    title: eff.label,
    badge: eff.remove ? `Effect · Refund +${eff.remove.refund} CR` : "Effect",
    summary: eff.copy.summary,
    counterplay: eff.copy.counterplay,
    side: "right",
  }, cb);

  tileImage(row, blockIconTile(eff.block), "sub-tile");
  const info = el("div", "row-ident", row);
  const titleLine = el("div", "prog-title-line", info);
  el("span", "row-name", titleLine, eff.label);
  el("span", eff.expanded ? "row-chev open" : "row-chev", titleLine, "▸").setAttribute("aria-hidden", "true");
  if (eff.summaryText) el("span", "row-sub-text ui-num", info, eff.summaryText);

  if (eff.headerUp) drawPrice(row, eff.headerUp.price, !!eff.headerUp.lock);
  drawStepButtons(row, {
    rowKey: eff.rowKey,
    focusBase: eff.rowKey,
    up: eff.headerUp,
    down: eff.headerDown,
    upTitle: eff.headerUp ? `${eff.label} · ${eff.headerUp.before} → ${eff.headerUp.after}` : eff.label,
    downTitle: eff.headerDownRemoves
      ? `Remove ${eff.label}`
      : eff.headerDown ? `Lower ${eff.label} · ${eff.headerDown.before} → ${eff.headerDown.after}` : `Lower ${eff.label}`,
    repeat: !eff.headerDownRemoves,
  }, cb);
  attachRowNotice(row, wrap, eff.notice);

  if (!eff.expanded) return;

  const body = el("div", "effect-drawer", wrap);
  drawSelectors(body, eff.selectors, activeKey, cb);
  for (const r of eff.params) drawStepPairRow(body, r, activeKey, cb);
  if (eff.orphanScaling.length > 0) {
    const toggle = button(
      "drawer-link param-scaling-link",
      body,
      `${eff.orphanOpen ? "▾" : "+"} scaling (${eff.orphanScaling.length})`,
    );
    toggle.dataset.rowKey = eff.orphanRowKey;
    toggle.tabIndex = activeKey === eff.orphanRowKey ? 0 : -1;
    toggle.setAttribute("aria-expanded", String(eff.orphanOpen));
    toggle.addEventListener("focus", () => cb.focusRow(eff.orphanRowKey));
    toggle.addEventListener("pointerdown", ev => ev.stopPropagation());
    toggle.addEventListener("click", ev => { ev.stopPropagation(); cb.toggleParamScaling(eff.orphanRowKey); });
    if (eff.orphanOpen) {
      const list = el("div", "param-scaling-list", body);
      for (const s of eff.orphanScaling) drawStepPairRow(list, s, activeKey, cb);
    }
  }
  if (eff.remove) {
    const rem = eff.remove;
    const foot = el("div", "effect-actions", body);
    const btn = button("drawer-action sell-all", foot, rem.refund > 0 ? `Remove +${rem.refund}` : "Remove");
    btn.disabled = !!rem.lock;
    btn.dataset.offer = rem.id;
    markSellLock(btn, rem);
    btn.title = `Remove ${eff.label}${rem.refund > 0 ? ` · +${rem.refund} CR` : ""}`;
    btn.addEventListener("pointerdown", ev => ev.stopPropagation());
    btn.addEventListener("click", ev => { ev.stopPropagation(); if (!btn.disabled) cb.buy(rem, eff.rowKey); });
  }
}

export function drawBlockRemoveRow(parent: HTMLElement, r: BlockRemoveRowView, activeKey: string | null, cb: RowCallbacks): void {
  const o = r.offer;
  const row = el("div", "sheet-row sub-row remove-row", parent);
  row.dataset.rowKey = r.rowKey;
  row.tabIndex = activeKey === r.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(r.rowKey));
  bindInspect(row, {
    title: o.name,
    badge: o.refund > 0 ? `Refund +${o.refund} CR` : "Remove",
    summary: r.copy.summary,
    counterplay: r.copy.counterplay,
    side: "right",
  }, cb);

  tileImage(row, blockIconTile(o.block), "sub-tile");
  const info = el("div", "row-ident", row);
  el("span", "row-name", info, o.name);
  el("span", "row-sub-text", info, o.refund > 0 ? `Refund +${o.refund} CR` : "Remove block");
  if (o.price > 0) drawPrice(row, o.price, !!o.lock);
  drawStepButtons(row, {
    rowKey: r.rowKey, focusBase: `brem-${o.id}`, up: null, down: o, upTitle: o.name, downTitle: o.name,
  }, cb);
  attachRowNotice(row, parent, r.notice);
}

export function drawBlockAddRow(parent: HTMLElement, r: BlockAddRowView, activeKey: string | null, cb: RowCallbacks): void {
  const o = r.offer;
  const row = el("div", "sheet-row sub-row add-choice-row", parent);
  row.dataset.rowKey = r.rowKey;
  row.tabIndex = activeKey === r.rowKey ? 0 : -1;
  row.addEventListener("focus", () => cb.focusRow(r.rowKey));
  const label = o.name.replace(/^Add\s+/i, "");
  bindInspect(row, {
    title: label,
    badge: `${familyMeta(r.family).label} · ${o.price} CR`,
    summary: r.copy.summary,
    counterplay: r.copy.counterplay,
    side: "right",
  }, cb);

  tileImage(row, blockIconTile(o.block), "sub-tile");
  const info = el("div", "row-ident", row);
  el("span", "row-name", info, label);
  el("span", "row-sub-text ui-num", info, o.after);
  drawPrice(row, o.price, !!o.lock);

  const title = [`${o.name} (${o.after})`, `${o.price} CR`, o.lock].filter(Boolean).join(" · ");
  drawSingleBuyButton(row, o, `badd-${o.id}`, title, () => cb.buy(o, r.rowKey));
  attachRowNotice(row, parent, r.notice);
}
