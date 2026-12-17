import { patchSellLocks } from "./sellLockControl.ts";
// Character-sheet DOM controller: Operative stage (scaling with chassis size), Body/Programs/Passives
// columns, non-overlapping inspector, live in-place credit patching, nested scroll preservation, and keyboard nav.
import type { ProgramDef } from "@cyberlane/protocol";
import type { ProgramVisuals } from "../programs/visuals.ts";
import { button, el } from "./elements.ts";
import type { CharacterModel, PricedOffer } from "./characterModel.ts";
import type { RowError, StepFeedback } from "./purchase.ts";
import { patchCreditsDom } from "./sheetControls.ts";
import { HoldRepeater } from "./sheetHold.ts";
import { SheetInspector } from "./sheetInspector.ts";
import { buildSheetViewModel, createSheetUiState, type SheetUiState, type SheetViewModel } from "./sheetModel.ts";
import { findSheetStep, toggleSheetRow } from "./sheetNav.ts";
import { drawSheetColumns, sectionHeaderIcon, type RowCallbacks } from "./sheetRows.ts";

export interface SheetActions {
  buy(offer: PricedOffer, rowKey: string, slotIndex?: number, spell?: ProgramDef): void;
  key(index: number): string;
  uplinkKey: string;
  refresh(): void;
  editProgram(spell: ProgramDef): void;
  isPending(): boolean;
}

export class SheetView {
  readonly hero: HTMLElement;
  readonly stage: HTMLElement;
  readonly searchInput: HTMLInputElement;
  private readonly root: HTMLElement;
  private readonly bodyList: HTMLElement;
  private readonly progList: HTMLElement;
  private readonly passiveList: HTMLElement;
  private readonly chassisBadge: HTMLElement;
  private readonly creditsNum: HTMLElement;
  private readonly creditsDelta: HTMLElement;
  private readonly creditsBar: HTMLElement;
  private readonly inspector: SheetInspector;
  private readonly searchClear: HTMLButtonElement;
  private readonly visuals: ProgramVisuals;
  private readonly actions: SheetActions;
  private readonly ui: SheetUiState = createSheetUiState();
  private readonly repeater = new HoldRepeater();
  private readonly resetScrollKeys = new Set<string>();
  private pendingExpandEffect: { programId: string; known: Set<string> } | null = null;
  private vm: SheetViewModel | null = null;
  private activeRowKey: string | null = null;
  private lastCredits = -1;
  private lastFeedbackAt = 0;
  private deltaTimer: number | null = null;
  private readonly onWindowPointerUp = () => this.repeater.stop();
  private readonly onWindowPointerCancel = (ev: PointerEvent) => {
    if (ev.target instanceof Node && !ev.target.isConnected) return;
    this.repeater.stop();
  };

  constructor(heroMount: HTMLElement, columnsRoot: HTMLElement, searchMount: HTMLElement, operativeName: string, visuals: ProgramVisuals, actions: SheetActions) {
    this.root = columnsRoot;
    this.visuals = visuals;
    this.actions = actions;

    const searchWrap = el("div", "shop-search-wrap", searchMount);
    this.searchInput = el("input", "shop-search", searchWrap);
    this.searchInput.type = "search";
    this.searchInput.placeholder = "Filter stats, programs, effects, descriptions…";
    this.searchInput.setAttribute("aria-label", "Filter shop rows by name or description");
    this.searchInput.addEventListener("input", () => {
      this.ui.query = this.searchInput.value;
      this.searchClear.hidden = !this.ui.query;
      this.actions.refresh();
    });
    this.searchInput.addEventListener("keydown", ev => {
      if (ev.key === "ArrowDown" && this.vm?.navRows.length) { ev.preventDefault(); this.focusRowElement(this.vm.navRows[0]); }
    });
    this.searchClear = button("shop-search-clear", searchWrap, "×", "Clear filter");
    this.searchClear.hidden = true;
    this.searchClear.addEventListener("click", () => {
      this.ui.query = ""; this.searchInput.value = ""; this.searchClear.hidden = true;
      this.actions.refresh(); this.searchInput.focus({ preventScroll: true });
    });

    this.hero = el("section", "sheet-hero", heroMount);
    this.hero.dataset.operative = operativeName.toLowerCase();
    const caption = el("div", "hero-caption", this.hero);
    el("span", "small-label", caption, "Operative");
    el("h1", "", caption, operativeName);
    this.stage = el("div", "character-stage", this.hero);
    this.stage.dataset.chassis = "0";
    const heroBottom = el("div", "hero-bottom", this.hero);
    this.chassisBadge = el("div", "chassis-badge ui-num", heroBottom);
    this.chassisBadge.hidden = true;
    this.creditsBar = el("div", "sheet-credits", heroBottom);
    el("i", "sheet-coin lg", this.creditsBar).setAttribute("aria-hidden", "true");
    el("span", "sheet-credits-label", this.creditsBar, "Credits");
    this.creditsNum = el("b", "sheet-credits-num ui-num", this.creditsBar, "0");
    this.creditsDelta = el("span", "sheet-credits-delta ui-num", this.creditsBar);

    const makePanel = (cls: string, sec: "body" | "programs" | "passives", title: string, parent: HTMLElement): HTMLElement => {
      const p = el("section", `sheet-panel ${cls}`, parent);
      const h = el("div", "sheet-panel-head", p);
      sectionHeaderIcon(h, sec);
      el("h2", "", h, title);
      const scroller = el("div", `sheet-scroll ${sec}-list`, p);
      scroller.dataset.scrollKey = `col:${sec}`;
      return scroller;
    };
    this.bodyList = makePanel("sheet-body", "body", "Body", columnsRoot);
    const rightCol = el("div", "sheet-right", columnsRoot);
    this.progList = makePanel("sheet-programs", "programs", "Programs", rightCol);
    this.passiveList = makePanel("sheet-passives", "passives", "Passives", rightCol);

    this.inspector = new SheetInspector(columnsRoot);

    heroMount.addEventListener("keydown", ev => { if (!heroMount.classList.contains("editing")) this.onKeyDown(ev); });
    window.addEventListener("pointerup", this.onWindowPointerUp);
    window.addEventListener("pointercancel", this.onWindowPointerCancel);
    window.addEventListener("blur", this.onWindowPointerUp);
  }

  incomeChangesControls(before: number, after: number): boolean { return Math.min(before, after) < (this.vm?.affordableAt ?? 0); }
  updateLocks(locks: Record<string, number>): void { patchSellLocks(this.root, locks); }
  stopHold(): void { this.repeater.stop(); }
  notifySettled(): void { this.repeater.notifySettled(); }
  clearInspector(): void { this.inspector.hideNow(); }

  updateCredits(credits: number, feedback: StepFeedback | null): void {
    if (this.lastCredits !== credits) {
      this.lastCredits = credits;
      this.creditsNum.textContent = credits.toLocaleString("en-US");
    }
    if (!feedback || feedback.at === this.lastFeedbackAt) return;
    this.lastFeedbackAt = feedback.at;
    this.creditsBar.classList.remove("pulse-buy", "pulse-sell");
    void this.creditsBar.offsetWidth;
    this.creditsBar.classList.add(feedback.kind === "sell" ? "pulse-sell" : "pulse-buy");
    this.creditsDelta.textContent = feedback.delta > 0 ? `+${feedback.delta}` : feedback.delta < 0 ? `${feedback.delta}` : "";
    this.creditsDelta.className = `sheet-credits-delta ui-num show ${feedback.kind}`;
    if (this.deltaTimer !== null) window.clearTimeout(this.deltaTimer);
    this.deltaTimer = window.setTimeout(() => {
      this.creditsDelta.classList.remove("show"); this.creditsBar.classList.remove("pulse-buy", "pulse-sell"); this.deltaTimer = null;
    }, 1500);
  }

  /** Patches affordability and shortfall counts in place on passive income ticks so scroll and clicks stay undisturbed. */
  patchCredits(model: CharacterModel, feedback: StepFeedback | null, rowError: RowError | null, credits: number, canShop: boolean, busy: boolean): void {
    this.vm = buildSheetViewModel(model, this.actions.key, this.actions.uplinkKey, this.ui, feedback, rowError);
    patchCreditsDom(this.root, credits, canShop, busy);
  }

  onProgramInstalled(slotIndex?: number, isPassive = false): void {
    if (slotIndex !== undefined && this.ui.openStarterSlot === slotIndex) { this.ui.openStarterSlot = null; this.ui.familyFilter.delete("starters"); }
    if (isPassive) { this.ui.addPassiveOpen = false; this.ui.familyFilter.delete("passives"); }
  }

  onEffectAdded(programId: string): void {
    const prev = this.findEquipped(programId);
    this.pendingExpandEffect = { programId, known: new Set(prev ? prev.effects.map(e => e.effectKey) : []) };
    this.ui.openAddEffects.delete(programId);
    this.ui.familyFilter.delete(`add:${programId}`);
  }

  onRechargeAdded(programId: string): void { this.ui.openRechargeAdd.delete(programId); }
  onSelectorApplied(programId: string): void {
    for (const k of [...this.ui.openSelectors]) if (k.startsWith(`sel:${programId}:`)) this.ui.openSelectors.delete(k);
  }

  private findEquipped(programId: string) {
    if (!this.vm) return null;
    for (const s of this.vm.programSlots) if (s.kind === "equipped" && s.programId === programId) return s;
    for (const p of this.vm.passives) if (p.programId === programId) return p;
    return null;
  }

  draw(model: CharacterModel, feedback: StepFeedback | null, rowError: RowError | null): void {
    const active = document.activeElement;
    const focusedData = active instanceof HTMLElement && this.root.contains(active) ? active.dataset.focus ?? null : null;
    const focusedRow = active instanceof HTMLElement && this.root.contains(active)
      ? active.closest<HTMLElement>("[data-row-key]")?.dataset.rowKey ?? null : null;

    let vm = buildSheetViewModel(model, this.actions.key, this.actions.uplinkKey, this.ui, feedback, rowError);
    if (this.pendingExpandEffect) {
      const { programId, known } = this.pendingExpandEffect;
      this.pendingExpandEffect = null;
      const eq = [...vm.programSlots, ...vm.passives].find(s => s.kind === "equipped" && s.programId === programId);
      if (eq && eq.kind === "equipped") {
        let added = false;
        for (const e of eq.effects) if (!known.has(e.effectKey)) { this.ui.expandedEffects.add(e.effectKey); added = true; }
        if (added) vm = buildSheetViewModel(model, this.actions.key, this.actions.uplinkKey, this.ui, feedback, rowError);
      }
    }
    this.vm = vm;
    if (!this.activeRowKey || !vm.navRows.includes(this.activeRowKey)) this.activeRowKey = vm.navRows[0] ?? null;

    this.stage.dataset.chassis = String(Math.min(15, Math.max(0, vm.chassisLevel)));
    this.chassisBadge.hidden = vm.chassisLevel <= 0;
    if (vm.chassisLevel > 0) this.chassisBadge.textContent = `Chassis ${vm.chassisRadius.toFixed(2)} m · +${vm.chassisBonusHp} HP`;

    const savedScrolls = new Map<string, number>();
    for (const node of this.root.querySelectorAll<HTMLElement>("[data-scroll-key]")) {
      const key = node.dataset.scrollKey;
      if (key && !this.resetScrollKeys.has(key)) savedScrolls.set(key, node.scrollTop);
    }
    this.resetScrollKeys.clear();

    const cb: RowCallbacks = {
      buy: (offer, rowKey, slotIndex, spell) => this.actions.buy(offer, rowKey, slotIndex, spell),
      startHold: (rowKey, dir) => this.startHold(rowKey, dir),
      toggleProgram: id => this.toggleSet(this.ui.expandedPrograms, id),
      toggleEffect: key => this.toggleSet(this.ui.expandedEffects, key),
      filterScaling: (key, query) => {
        this.ui.scalingQueries.set(key, query);
        this.resetScrollKeys.add(key);
        this.actions.refresh();
      },
      toggleParamScaling: key => this.toggleSet(this.ui.openParamScaling, key),
      toggleStarterSlot: idx => { this.ui.openStarterSlot = this.ui.openStarterSlot === idx ? null : idx; this.actions.refresh(); },
      toggleAddEffects: id => this.toggleSet(this.ui.openAddEffects, id),
      toggleAddScaling: id => this.toggleSet(this.ui.openAddScaling, id),
      toggleSelector: key => this.toggleSet(this.ui.openSelectors, key),
      toggleRechargeAdd: id => this.toggleSet(this.ui.openRechargeAdd, id),
      setFamilyFilter: (key, fam) => {
        this.ui.familyFilter.set(key, fam);
        this.resetScrollKeys.add(`drawer:${key}`);
        this.actions.refresh();
      },
      editProgram: spell => this.actions.editProgram(spell),
      focusRow: key => { this.activeRowKey = key; },
      inspect: data => this.inspector.show(data),
      clearInspect: () => this.inspector.scheduleHide(),
    };

    drawSheetColumns(
      this.bodyList, this.progList, this.passiveList, vm, this.visuals, this.activeRowKey, cb,
      id => this.toggleSet(this.ui.collapsedGroups, id),
      () => { this.ui.addPassiveOpen = !this.ui.addPassiveOpen; this.actions.refresh(); },
    );

    for (const node of this.root.querySelectorAll<HTMLElement>("[data-scroll-key]")) {
      const y = node.dataset.scrollKey ? savedScrolls.get(node.dataset.scrollKey) : undefined;
      if (y !== undefined) node.scrollTop = y;
    }
    const liveLocks = Object.fromEntries([...model.slots, ...model.passives].filter(s => s.id).map(s => [s.id!, s.sellLockSeconds]));
    this.updateLocks(liveLocks);
    if (focusedData) {
      const next = this.root.querySelector<HTMLElement>(`[data-focus="${CSS.escape(focusedData)}"]:not(:disabled)`);
      if (next) {
        next.focus({ preventScroll: true });
        if (next instanceof HTMLInputElement && active instanceof HTMLInputElement) next.setSelectionRange(active.selectionStart, active.selectionEnd);
        return;
      }
    }
    if (focusedRow) this.root.querySelector<HTMLElement>(`[data-row-key="${CSS.escape(focusedRow)}"]`)?.focus({ preventScroll: true });
  }

  private toggleSet(set: Set<string>, id: string): void {
    if (set.has(id)) set.delete(id); else set.add(id);
    this.actions.refresh();
  }

  private startHold(rowKey: string, dir: "up" | "down"): void {
    const hit = () => this.vm ? findSheetStep(this.vm, rowKey, dir) : null;
    const initialId = hit()?.offer.id;
    // A downgrade can turn into a whole-Program sale when the last purchased level is gone.
    this.repeater.start({
      rowKey, direction: dir, isPending: () => this.actions.isPending() || !!this.vm?.pending,
      canFire: () => { const h = hit(); return !!h && h.offer.id === initialId && !h.offer.lock; },
      fire: () => { const h = hit(); if (h && h.offer.id === initialId && !h.offer.lock) this.actions.buy(h.offer, rowKey, h.slotIndex, h.spell); },
    });
  }

  private focusRowElement(rowKey: string): void {
    this.activeRowKey = rowKey;
    const elNode = this.root.querySelector<HTMLElement>(`[data-row-key="${CSS.escape(rowKey)}"]`);
    if (!elNode) return;
    for (const prev of this.root.querySelectorAll<HTMLElement>('[data-row-key][tabindex="0"]')) prev.tabIndex = -1;
    elNode.tabIndex = 0;
    elNode.focus({ preventScroll: true });
    elNode.scrollIntoView({ block: "nearest" });
  }

  private onKeyDown(ev: KeyboardEvent): void {
    const vm = this.vm;
    const target = ev.target instanceof HTMLElement ? ev.target : null;
    if (!vm || target?.matches("input, textarea, select")) return;
    if (ev.key === "/") { ev.preventDefault(); this.searchInput.focus(); this.searchInput.select(); return; }
    if (!vm.navRows.length) return;
    const rowKey = target?.closest<HTMLElement>("[data-row-key]")?.dataset.rowKey ?? this.activeRowKey ?? vm.navRows[0];
    const list = target?.closest<HTMLElement>("[data-scroll-key]");
    const rows = list ? [...list.querySelectorAll<HTMLElement>("[data-row-key]")].filter(n => n.closest("[data-scroll-key]") === list).map(n => n.dataset.rowKey!) : vm.navRows;
    const idx = rows.indexOf(rowKey);
    const jump = ev.key === "ArrowDown" ? 1 : ev.key === "ArrowUp" ? -1 : ev.key === "PageDown" ? 6 : ev.key === "PageUp" ? -6 : 0;
    if (jump !== 0 || ev.key === "Home" || ev.key === "End") {
      ev.preventDefault();
      const next = ev.key === "Home" ? 0 : ev.key === "End" ? rows.length - 1
        : Math.max(0, Math.min(rows.length - 1, (idx < 0 ? 0 : idx) + jump));
      if (rows[next]) this.focusRowElement(rows[next]);
      if (list && ev.key === "Home") list.scrollTop = 0;
      if (list && ev.key === "End") list.scrollTop = list.scrollHeight;
      return;
    }
    const act = (dir: "up" | "down") => { const h = findSheetStep(vm, rowKey, dir); if (h && !h.offer.lock) { this.actions.buy(h.offer, rowKey, h.slotIndex, h.spell); return true; } return false; };
    if (ev.key === "+" || ev.key === "=" || ev.code === "NumpadAdd") { ev.preventDefault(); if (!act("up") && toggleSheetRow(this.ui, vm, rowKey, true)) this.actions.refresh(); return; }
    if (ev.key === "-" || ev.key === "_" || ev.code === "NumpadSubtract") { ev.preventDefault(); act("down"); return; }
    if (ev.key === "ArrowRight" && toggleSheetRow(this.ui, vm, rowKey, true)) { ev.preventDefault(); this.actions.refresh(); return; }
    if (ev.key === "ArrowLeft" && toggleSheetRow(this.ui, vm, rowKey, false)) { ev.preventDefault(); this.actions.refresh(); return; }
    if ((ev.key === "Enter" || ev.key === " ") && target?.hasAttribute("data-row-key") && !target.matches("button")) {
      ev.preventDefault();
      if (toggleSheetRow(this.ui, vm, rowKey, null)) this.actions.refresh(); else act("up");
    }
  }

  dispose(): void {
    this.repeater.stop();
    this.inspector.hideNow();
    if (this.deltaTimer !== null) window.clearTimeout(this.deltaTimer);
    window.removeEventListener("pointerup", this.onWindowPointerUp);
    window.removeEventListener("pointercancel", this.onWindowPointerCancel);
    window.removeEventListener("blur", this.onWindowPointerUp);
  }
}
