import { markSellLock } from "./sellLockControl.ts";
// Shared DOM primitives for the character-sheet shop: stat/atlas icons, program image, level pips,
// price tags, +/- step buttons with hold-to-repeat and refund tooltip, and live in-place credit patching.
import type { ProgramDef } from "@cyberlane/protocol";
import { iconElement, type ProgramVisuals } from "../programs/visuals.ts";
import { button, el } from "./elements.ts";
import type { PricedOffer } from "./characterModel.ts";
import type { ShopFamily } from "./sheetCopy.ts";
import { programShopTile, sectionIconSpec, statIconSpec, statIconTile } from "./sheetIcons.ts";
import { sheetTileUrl } from "./sheetIconUrls.ts";
import type { InspectorData, PipsView, RowNotice } from "./sheetTypes.ts";

export interface RowCallbacks {
  buy(offer: PricedOffer, rowKey: string, slotIndex?: number, spell?: ProgramDef): void;
  startHold(rowKey: string, direction: "up" | "down"): void;
  toggleProgram(programId: string): void;
  toggleEffect(effectKey: string): void;
  filterScaling(key: string, query: string): void;
  toggleParamScaling(scalingRowKey: string): void;
  toggleStarterSlot(slotIndex: number): void;
  toggleAddEffects(programId: string): void;
  toggleAddScaling(programId: string): void;
  toggleSelector(selectorRowKey: string): void;
  toggleRechargeAdd(programId: string): void;
  setFamilyFilter(filterKey: string, family: ShopFamily | "all"): void;
  editProgram(spell: ProgramDef): void;
  focusRow(rowKey: string): void;
  inspect(data: InspectorData): void;
  clearInspect(): void;
}

export interface StepButtonsSpec {
  rowKey: string;
  focusBase: string;
  up: PricedOffer | null;
  down: PricedOffer | null;
  upTitle: string;
  downTitle: string;
  downRefundLabel?: string;
  slotIndex?: number;
  spell?: ProgramDef;
  repeat?: boolean;
  onCustomUp?: () => void;
  customUpDisabled?: boolean;
  customUpPrice?: number | null;
  customUpMissing?: number;
  customUpLock?: string | null;
}

export function bindInspect(node: HTMLElement, data: InspectorData, cb: RowCallbacks): void {
  node.addEventListener("mouseenter", () => cb.inspect(data));
  node.addEventListener("mouseleave", () => cb.clearInspect());
  node.addEventListener("focusin", () => cb.inspect(data));
  node.addEventListener("focusout", ev => {
    const next = ev.relatedTarget;
    if (!(next instanceof Node) || !node.contains(next)) cb.clearInspect();
  });
}

export function atlasIcon(parent: HTMLElement, cls: string, spec: { atlas: "base" | "extra"; col: number; row: number }): HTMLElement {
  const i = el("i", cls, parent);
  i.dataset.atlas = spec.atlas;
  i.dataset.cell = `${spec.col}-${spec.row}`;
  i.setAttribute("aria-hidden", "true");
  return i;
}

export function statIcon(parent: HTMLElement, statId: string): void {
  const tile = statIconTile(statId);
  if (tile) {
    tileImage(parent, tile, "stat-icon stat-tile");
    return;
  }
  atlasIcon(parent, "stat-icon", statIconSpec(statId));
}

export function sectionHeaderIcon(parent: HTMLElement, section: "body" | "programs" | "passives"): void {
  atlasIcon(parent, "sheet-sec-icon", sectionIconSpec(section));
}

export function tileImage(parent: HTMLElement, code: string, cls = "step-tile"): HTMLImageElement {
  const img = el("img", cls, parent);
  img.alt = "";
  img.draggable = false;
  img.src = sheetTileUrl(code);
  return img;
}

export function programArt(
  parent: HTMLElement, spell: ProgramDef, visuals: ProgramVisuals, isPassive: boolean, mainBlock: string | null = null,
): void {
  const override = programShopTile(spell.id, mainBlock, isPassive);
  if (override) { tileImage(parent, override, "prog-icon"); return; }
  parent.append(iconElement(visuals.of(spell)));
}

export function drawPips(parent: HTMLElement, pips: PipsView): void {
  const wrap = el("span", "sheet-pips", parent);
  wrap.setAttribute("aria-hidden", "true");
  for (let i = 0; i < pips.total; i++) {
    const dot = el("i", "sheet-pip", wrap);
    if (pips.tier > 0) dot.classList.add(i < pips.filled ? "tier-hi" : "on");
    else if (i < pips.filled) dot.classList.add("on");
  }
}

export function drawPrice(parent: HTMLElement, credits: number | null, dimmed: boolean): void {
  const box = el("span", dimmed ? "sheet-price dim" : "sheet-price", parent);
  if (credits === null) { box.textContent = "Max"; box.classList.add("max"); return; }
  box.dataset.price = String(credits);
  el("i", "sheet-coin", box).setAttribute("aria-hidden", "true");
  el("span", "ui-num", box, credits.toLocaleString("en-US"));
}

/** Shows the Credit delta for a transform (shape/mode/hitRule): gold +CR cost or green refund. */
export function drawPriceDelta(parent: HTMLElement, price: number, refund: number, dimmed: boolean): void {
  if (refund > 0 && price === 0) {
    const box = el("span", "sheet-price refund ui-num", parent);
    box.textContent = `+${refund.toLocaleString("en-US")} CR`;
    return;
  }
  const box = el("span", dimmed ? "sheet-price dim" : "sheet-price", parent);
  box.dataset.price = String(price);
  el("i", "sheet-coin", box).setAttribute("aria-hidden", "true");
  el("span", "ui-num", box, price > 0 ? `+${price.toLocaleString("en-US")}` : "0");
}

export function attachRowNotice(row: HTMLElement, parent: HTMLElement, notice: RowNotice): void {
  if (notice.feedback) {
    row.classList.add(notice.feedback.kind === "sell" ? "flash-sell" : "flash-buy");
    const badge = el("span", `row-confirm ${notice.feedback.kind}`, row, notice.feedback.text);
    badge.setAttribute("role", "status");
  }
  if (notice.error) {
    row.classList.add("has-error");
    const err = el("div", "row-error", parent, notice.error);
    err.setAttribute("role", "alert");
  }
}

function wireStepClick(btn: HTMLButtonElement, repeat: boolean, onHold: () => void, onClick: () => void): void {
  if (repeat) {
    btn.addEventListener("pointerdown", ev => {
      if (ev.button !== 0 || btn.disabled) return;
      ev.preventDefault();
      ev.stopPropagation();
      onHold();
    });
    btn.addEventListener("click", ev => {
      ev.stopPropagation();
      if (ev.detail === 0 && !btn.disabled) onClick();
    });
    return;
  }
  btn.addEventListener("pointerdown", ev => ev.stopPropagation());
  btn.addEventListener("click", ev => {
    ev.stopPropagation();
    if (!btn.disabled) onClick();
  });
}

export function drawRemoveButton(
  parent: HTMLElement, rem: PricedOffer, focusKey: string, rowKey: string, label: string, cb: RowCallbacks,
): void {
  const wrap = el("span", "btn-wrap", parent);
  const rmBtn = button("step-btn btn-minus recharge-rm", wrap, "×");
  rmBtn.disabled = !!rem.lock;
  rmBtn.dataset.offer = rem.id;
  rmBtn.dataset.focus = focusKey;
  markSellLock(rmBtn, rem);
  const refundText = rem.refund > 0 ? `Refund ${rem.refund}` : "Remove";
  rmBtn.title = `Remove ${label}${rem.refund > 0 ? ` · +${rem.refund} CR` : ""}`;
  rmBtn.setAttribute("aria-label", rmBtn.title);
  if (!rem.lock && rem.refund > 0) el("span", "refund-pop", wrap, refundText).setAttribute("aria-hidden", "true");
  rmBtn.addEventListener("pointerdown", ev => ev.stopPropagation());
  rmBtn.addEventListener("click", ev => { ev.stopPropagation(); if (!rmBtn.disabled) cb.buy(rem, rowKey); });
}

export function drawStepButtons(parent: HTMLElement, spec: StepButtonsSpec, cb: RowCallbacks): void {
  const controls = el("div", "step-controls", parent);

  const minusWrap = el("span", "btn-wrap", controls);
  const minus = button("step-btn btn-minus", minusWrap, "−");
  minus.dataset.focus = `${spec.focusBase}-down`;
  minus.dataset.dir = "down";
  const down = spec.down;
  const downEnabled = down !== null && !down.lock;
  minus.disabled = !downEnabled;
  if (down) {
    minus.dataset.offer = down.id;
    if (down.price) minus.dataset.price = String(down.price);
    markSellLock(minus, down);
    const refundWord = spec.downRefundLabel ?? (down.refund > 0 ? `Refund ${down.refund}` : "Step down");
    minus.title = `${spec.downTitle}${down.refund > 0 ? ` · +${down.refund} CR` : down.price ? ` · ${down.price} CR` : ""}${down.lock ? ` · ${down.lock}` : ""}`;
    minus.setAttribute("aria-label", minus.title);
    if (downEnabled && down.refund > 0) {
      el("span", "refund-pop", minusWrap, refundWord).setAttribute("aria-hidden", "true");
    }
    wireStepClick(minus, !!spec.repeat, () => cb.startHold(spec.rowKey, "down"), () => cb.buy(down, spec.rowKey));
  } else {
    minus.setAttribute("aria-label", `${spec.downTitle} unavailable`);
  }

  const plus = button("step-btn btn-plus", controls, "");
  plus.dataset.focus = `${spec.focusBase}-up`;
  plus.dataset.dir = "up";
  if (spec.onCustomUp) {
    const disabled = !!spec.customUpDisabled;
    plus.disabled = disabled;
    if (spec.customUpPrice !== undefined && spec.customUpPrice !== null) {
      plus.dataset.price = String(spec.customUpPrice);
      plus.dataset.allowShort = "1";
    }
    if (!disabled && !spec.customUpLock) plus.classList.add("lit");
    el("span", "plus-glyph", plus, "+");
    if ((spec.customUpMissing ?? 0) > 0) {
      plus.classList.add("short");
      el("small", "plus-miss", plus, `−${spec.customUpMissing}`);
    }
    plus.title = spec.upTitle + (spec.customUpLock ? ` · ${spec.customUpLock}` : "");
    plus.setAttribute("aria-label", plus.title);
    plus.addEventListener("pointerdown", ev => ev.stopPropagation());
    plus.addEventListener("click", ev => { ev.stopPropagation(); if (!plus.disabled) spec.onCustomUp?.(); });
    return;
  }

  const up = spec.up;
  const upEnabled = up !== null && !up.lock;
  plus.disabled = !upEnabled;
  el("span", "plus-glyph", plus, "+");
  if (up) {
    plus.dataset.offer = up.id;
    markSellLock(plus, up);
    plus.dataset.price = String(up.price);
    if (!upEnabled && up.missing > 0) {
      plus.classList.add("short");
      el("small", "plus-miss", plus, `−${up.missing}`);
    }
    if (upEnabled) plus.classList.add("lit");
    plus.title = `${spec.upTitle} · ${up.price} CR${up.lock ? ` · ${up.lock}` : ""}`;
    plus.setAttribute("aria-label", plus.title);
    wireStepClick(plus, !!spec.repeat, () => cb.startHold(spec.rowKey, "up"), () => cb.buy(up, spec.rowKey, spec.slotIndex, spec.spell));
  } else {
    plus.classList.add("maxed");
    plus.setAttribute("aria-label", `${spec.upTitle} maxed`);
  }
}

export function drawSingleBuyButton(
  parent: HTMLElement, offer: PricedOffer, focusKey: string, title: string, onBuy: () => void, glyph = "+",
): void {
  const isRefund = offer.refund > 0 && offer.price === 0;
  const cls = isRefund ? "step-btn btn-minus picker-buy" : "step-btn btn-plus picker-buy";
  const btn = button(cls, parent, "");
  btn.disabled = !!offer.lock;
  btn.dataset.offer = offer.id;
  markSellLock(btn, offer);
  btn.dataset.focus = focusKey;
  if (!isRefund) btn.dataset.price = String(offer.price);
  if (!offer.lock && !isRefund) btn.classList.add("lit");
  el("span", "plus-glyph", btn, isRefund ? "↩" : glyph);
  if (offer.lock && offer.missing > 0) {
    btn.classList.add("short");
    el("small", "plus-miss", btn, `−${offer.missing}`);
  }
  btn.title = title;
  btn.setAttribute("aria-label", title);
  btn.addEventListener("pointerdown", ev => ev.stopPropagation());
  btn.addEventListener("click", ev => { ev.stopPropagation(); if (!btn.disabled) onBuy(); });
}

/** Updates affordability and shortfall labels in place during passive income ticks without replacing DOM nodes. */
export function patchCreditsDom(root: HTMLElement, credits: number, canShop: boolean, busy: boolean): void {
  for (const tag of root.querySelectorAll<HTMLElement>(".sheet-price[data-price]")) {
    const price = Number(tag.dataset.price);
    if (!Number.isFinite(price)) continue;
    tag.classList.toggle("dim", !canShop || busy || credits < price);
  }
  for (const btn of root.querySelectorAll<HTMLButtonElement>("button[data-price]")) {
    const price = Number(btn.dataset.price);
    if (!Number.isFinite(price)) continue;
    const allowShort = btn.dataset.allowShort === "1";
    const missing = Math.max(0, price - credits);
    const affordable = canShop && !busy && !btn.dataset.lockProgram && missing === 0;
    if (!allowShort) btn.disabled = !affordable;
    btn.classList.toggle("lit", btn.classList.contains("btn-plus") && affordable && !btn.disabled);
    const showShort = missing > 0 && !btn.dataset.lockProgram;
    btn.classList.toggle("short", showShort);
    let missEl = btn.querySelector<HTMLElement>(".plus-miss");
    if (showShort) {
      if (!missEl) missEl = el("small", "plus-miss", btn);
      missEl.textContent = `−${missing}`;
    } else if (missEl) {
      missEl.remove();
    }
  }
}
