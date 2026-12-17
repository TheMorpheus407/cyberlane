import type { Command, BuildRequest, MatchStart, PlayerView, ProgramDef, ViewEvent } from "@cyberlane/protocol";
import type { Preview } from "@cyberlane/sim";
import type { ProgramVisuals } from "../programs/visuals.ts";
import { figureLabel } from "../figureTable.ts";
import { innateUplinkDef } from "../programs/model.ts";
import { AdvancedEditor } from "./advancedEditor.ts";
import { showCharacterStage } from "../menu/stageArt.ts";
import { canAffordPurchase, characterModel, characterPlan, type CharacterPlan } from "./characterModel.ts";
import { Checkout, matchesPurchase, type Placement } from "./purchase.ts";
import { remainingSellLocks } from "./sellLock.ts";
import { SheetView } from "./sheetView.ts";
import { button, el } from "./elements.ts";
import { reservedIds } from "./programIds.ts";
import { clone } from "./editorModel.ts";
import "../ui/shop.css";

export interface ShopHost {
  send(cmd: Command): number;
  toast(text: string): void;
  slots: (string | null)[];
  slotKey(index: number): string;
  /** The build order in force for this match, if the player chose one (presets/autoBuy.ts). */
  autoBuy?: { readonly name: string; readonly label: string; readonly paused: boolean; readonly done: boolean; toggle(): void } | null;
}

const FEEDBACK_MS = 1800;

export class Shop {
  open = false;
  private readonly host: ShopHost;
  private readonly match: MatchStart;
  private readonly preview: Preview;
  private readonly root: HTMLElement;
  private readonly win: HTMLElement;
  private readonly main: HTMLElement;
  private readonly advanced: HTMLElement;
  private readonly sheet: SheetView;
  private readonly editor: AdvancedEditor;
  private readonly checkout: Checkout;
  private readonly link: HTMLButtonElement;
  private readonly close: HTMLButtonElement;
  private readonly auto: HTMLButtonElement | null;
  private readonly access: HTMLElement;
  private readonly status: HTMLElement;
  private view: PlayerView | null = null;
  private plan: CharacterPlan | null = null;
  private version = -1;
  private rendered = "";
  private lastCredits = -1;
  private lockClock = "";
  private editing = false;
  private previousFocus: HTMLElement | null = null;

  constructor(parent: HTMLElement, match: MatchStart, visuals: ProgramVisuals, preview: Preview, host: ShopHost, closeKey: string, uplinkKey = "B") {
    this.host = host;
    this.match = match;
    this.preview = preview;
    this.checkout = new Checkout(cmd => host.send(cmd));
    this.root = el("div", "shop hidden", parent);
    this.root.setAttribute("role", "dialog");
    this.root.setAttribute("aria-modal", "true");
    this.root.setAttribute("aria-label", "Character shop");

    // Full-viewport centering wrapper keeps fullscreen layout checks intact while .shop-window floats over the match.
    const panel = el("div", "character-panel", this.root);
    const shell = el("div", "shop-window-shell", panel);
    const win = el("div", "shop-window", shell);
    this.win = win;

    const head = el("header", "shop-bar", win);
    const searchSlot = el("div", "shop-bar-search", head);
    this.access = el("span", "shop-access", head);
    this.auto = host.autoBuy ? button("editor-link autobuy-toggle", head, "") : null;
    if (this.auto) this.auto.onclick = () => {
      host.autoBuy?.toggle();
      this.drawAutoBuy();
    };
    this.link = button("editor-link", head, "Advanced editor");
    this.link.onclick = () => this.setEditor(!this.editing);
    this.close = button("shop-close", head, "×", "Close (" + closeKey + ")");
    this.close.setAttribute("aria-label", this.close.title);
    this.close.onclick = () => this.toggle(false);

    this.main = el("div", "sheet-grid", win);
    const id = match.roster[match.seat].figure;
    this.sheet = new SheetView(win, this.main, searchSlot, figureLabel(id), visuals, {
      key: i => host.slotKey(i),
      uplinkKey,
      refresh: () => this.refresh(),
      isPending: () => !!this.checkout.pending || !!this.checkout.installed,
      editProgram: spell => this.openInEditor(spell),
      buy: (offer, rowKey, index, spell) => {
        const self = this.view?.self;
        if (offer.lockedSeconds || !self || !self.canShop || !!this.checkout.pending || self.credits < offer.price) return;
        const placement = index !== undefined && spell ? { index, id: spell.id, key: host.slotKey(index) } : undefined;
        this.buy(offer.build, offer.name, offer.price, placement, offer.refund, rowKey);
      },
    });

    this.advanced = el("div", "advanced-editor", win);
    this.advanced.hidden = true;
    const innate = innateUplinkDef(match.balance);
    this.editor = new AdvancedEditor(this.advanced, preview, visuals, reservedIds(innate), (build, name, price, rowKey) => this.buy(build, name, price, undefined, 0, rowKey));

    const footer = el("footer", "shop-foot", win);
    this.status = el("span", "shop-status", footer);
    this.status.setAttribute("role", "status");
    el("span", "shop-hints", footer, "↑↓ Navigate · + / − Step · / Filter · Esc Close");

    this.root.addEventListener("keydown", event => {
      if (event.key === "Tab") {
        event.stopPropagation();
        const controls = [...this.root.querySelectorAll<HTMLElement>("button:not(:disabled), input:not(:disabled), select:not(:disabled), summary, textarea")]
          .filter(e => e.getClientRects().length);
        const first = controls[0], last = controls.at(-1);
        if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last?.focus(); }
        if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first?.focus(); }
      } else if (event.key === " " || event.key === "Enter") {
        event.stopPropagation();
      }
    });
  }

  get stats() { return this.checkout.stats; }
  /** A purchase by hand is on its way to the server. */
  get purchasing(): boolean { return !!this.checkout.pending; }

  private drawAutoBuy(): void {
    const auto = this.host.autoBuy;
    if (!auto || !this.auto) return;
    if (this.auto.textContent !== auto.label) this.auto.textContent = auto.label;
    this.auto.disabled = auto.done;
    this.auto.title = `Build order ${auto.name}: ${auto.paused ? "paused, nothing is bought for you" : "the next entries are bought whenever you can pay for them here"}`;
    this.auto.setAttribute("aria-pressed", String(auto.paused));
  }
  get draftBuild(): BuildRequest { return clone(this.view?.self.build ?? { augments: {}, programs: [] }); }

  hasAffordablePurchase(self: PlayerView["self"]): boolean {
    if (!self.inBase || !self.canShop) return false;
    return canAffordPurchase(this.planFor(self), self, !!this.checkout.pending, (build, estimate) => this.checkout.price(build, self.revision, estimate));
  }

  private planFor(self: PlayerView["self"]): CharacterPlan {
    if (this.version !== self.revision || !this.plan) {
      this.plan = characterPlan(this.match.balance, self.build, this.preview, this.host.slots);
      this.version = self.revision;
    }
    return this.plan;
  }

  private setEditor(active: boolean): void {
    if (!active) this.editor.closeMenu();
    this.sheet.stopHold();
    this.editing = active;
    this.win.classList.toggle("editing", active);
    this.advanced.hidden = !active;
    this.main.hidden = active;
    this.sheet.hero.hidden = active;
    this.sheet.searchInput.parentElement?.toggleAttribute("hidden", active);
    this.link.textContent = active ? "‹ Back to sheet" : "Advanced editor";
    if (this.open && !active) showCharacterStage(this.sheet.stage, this.match.roster[this.match.seat].figure);
    this.refresh();
  }

  private openInEditor(spell: ProgramDef): void {
    this.setEditor(true);
    if (this.view) {
      const busy = !!this.checkout.pending;
      const self = this.view.self;
      this.editor.update(this.view, busy, (b, cost) => this.checkout.price(b, self.revision, cost), remainingSellLocks(this.view, this.match.tickRate), this.checkout.rowError);
    }
    this.editor.openProgram(spell);
  }

  toggle(open = !this.open): void {
    if (open === this.open) return;
    this.open = open;
    this.root.classList.toggle("hidden", !open);
    if (open) {
      this.previousFocus = document.activeElement instanceof HTMLElement ? document.activeElement : null;
      this.setEditor(false);
      this.close.focus({ preventScroll: true });
    } else {
      this.sheet.stopHold();
      this.sheet.clearInspector();
      this.checkout.clearRowError();
      this.editor.closeMenu();
      const focused = document.activeElement;
      // A hidden text field can retain focus until layout, so a quick next key could still go to it.
      if (focused instanceof HTMLElement && this.root.contains(focused)) focused.blur();
      this.previousFocus?.focus({ preventScroll: true });
    }
  }

  private buy(build: BuildRequest, name: string, estimate: number, placement?: Placement, refund = 0, rowKey?: string): void {
    const self = this.view?.self;
    if (!self || estimate < 0 || (this.version !== self.revision && !this.editing)) return;
    const price = this.checkout.price(build, self.revision, estimate);
    this.checkout.buy({ build, name, revision: self.revision, price, refund, placement, rowKey }, self, performance.now());
    this.refresh();
  }

  private refresh(): void {
    this.rendered = "";
    if (this.view) this.update(this.view);
  }

  onAck(n: number, seq: number): void { this.checkout.ack(n, seq); }
  onRefused(n: number): void { this.checkout.refused(n, performance.now()); }
  onEvent(e: ViewEvent, view: PlayerView): void {
    const p = this.checkout.pending;
    if (e.type === "purchase" && p && !matchesPurchase(p.intent.build, view.self.build, this.preview)) return;
    this.checkout.event(e, performance.now());
    const installed = this.checkout.installed;
    if (e.type === "purchase" && installed && e.revision === installed.revision + 1) {
      this.plan = null;
    }
    if (!this.checkout.pending && this.checkout.bad) this.sheet.stopHold();
  }

  update(view: PlayerView): void {
    this.view = view;
    const now = performance.now();
    this.checkout.tick(now);
    const self = view.self;
    const installed = this.checkout.installed;
    if (installed && self.revision > installed.revision) {
      // assign() has already seen the confirmed build. Move its new id from the first free key to the chosen key.
      const place = installed.placement;
      if (place) {
        const slots = this.host.slots;
        const assigned = slots.indexOf(place.id);
        if (assigned >= 0 && slots[place.index] === null) {
          slots[assigned] = null;
          slots[place.index] = place.id;
        }
        this.sheet.onProgramInstalled(place.index, false);
      } else if (installed.rowKey?.startsWith("padd:")) {
        this.sheet.onProgramInstalled(undefined, true);
      } else if (installed.rowKey?.startsWith("badd:")) {
        const progId = installed.rowKey.split(":")[1];
        if (progId) this.sheet.onEffectAdded(progId);
      } else if (installed.rowKey?.startsWith("radd:")) {
        const progId = installed.rowKey.split(":")[1];
        if (progId) this.sheet.onRechargeAdded(progId);
      } else if (installed.rowKey?.startsWith("selopt:")) {
        const progId = installed.rowKey.split(":")[1];
        if (progId) this.sheet.onSelectorApplied(progId);
      }
      this.checkout.installed = null;
      if (!this.open) this.host.toast(this.checkout.message);
      this.rendered = "";
    }
    if (!this.open) return;
    this.drawAutoBuy();

    const busy = !!this.checkout.pending;
    // Confirmation pills fade in CSS; keeping the last feedback timestamp avoids a DOM rebuild mid-hover.
    const activeFeedback = this.checkout.feedback;
    const activeError = this.checkout.rowError;
    const sellLocks = remainingSellLocks(view, this.match.tickRate);
    const wallet = { canShop: self.canShop, credits: self.credits, sellLocks };
    const key = [
      this.editing, self.revision, self.canShop, busy, this.checkout.message,
      activeFeedback?.at ?? 0, activeError?.at ?? 0, Object.keys(sellLocks).join(","),
    ].join("|");
    const quote = (b: BuildRequest, amount: number, field?: "price" | "refund") => this.checkout.price(b, self.revision, amount, field);
    if (this.editing) this.editor.update(view, busy, quote, sellLocks, activeError);

    const income = this.lastCredits !== self.credits;
    const updateControls = income && this.sheet.incomeChangesControls(this.lastCredits, self.credits);
    this.sheet.updateCredits(self.credits, activeFeedback);
    if (income) this.lastCredits = self.credits;

    const freshFeedback = activeFeedback && now - activeFeedback.at < FEEDBACK_MS ? activeFeedback : null;
    const clock = JSON.stringify(sellLocks);
    if (key === this.rendered) {
      if (clock !== this.lockClock) this.sheet.updateLocks(sellLocks);
      this.lockClock = clock;
      if (updateControls && !this.editing) {
        this.sheet.patchCredits(characterModel(this.planFor(self), wallet, busy, quote), freshFeedback, activeError, self.credits, self.canShop, busy);
      }
      return;
    }
    this.lockClock = clock;
    this.rendered = key;
    this.access.textContent = self.canShop ? "Shop open" : "Return to base or buy while offline";
    this.access.classList.toggle("locked", !self.canShop);
    this.status.textContent = this.checkout.message;
    this.status.classList.toggle("bad", this.checkout.bad);
    if (this.editing) return;
    this.sheet.draw(characterModel(this.planFor(self), wallet, busy, quote), freshFeedback, activeError);
    if (!busy) this.sheet.notifySettled();
  }

  dispose(): void {
    this.sheet.dispose();
    this.editor.dispose();
    this.root.remove();
  }
}
