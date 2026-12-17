// The build-order editor: the match shop's own character sheet with a wallet that never runs out, and the order
// of purchases beside it. Rendering only; what a click means for the list is orderModel.ts.
import type { BuildPreset, ProgramDef } from "@cyberlane/protocol";
import { FIGURES, PRESET_LIMITS } from "@cyberlane/protocol";
import { figureLabel } from "../figureTable.ts";
import { assignSlots, programAction } from "../game/hud/actionBarModel.ts";
import { KeyMap, PROGRAM_SLOTS } from "../keybindings.ts";
import { ProgramBook } from "../programs/model.ts";
import { ProgramVisuals } from "../programs/visuals.ts";
import { characterModel, characterPlan, type PricedOffer } from "../shop/characterModel.ts";
import { button, el } from "../shop/elements.ts";
import { matchesPurchase } from "../shop/purchase.ts";
import { SheetView } from "../shop/sheetView.ts";
import { confirmRepeat, problemNote, type OrderProblem } from "./entries.ts";
import { drawOrderList } from "./orderList.ts";
import { appendEntry, removeEntry, replayOrder, stepIdOf, takeBack, type Order } from "./orderModel.ts";
import { REFERENCE_BALANCE, referencePreview } from "./referencePreview.ts";
import { importShared, sharedFileName, writeShared, type SharedOrder } from "./share.ts";
import { acceptDrop, copyText, downloadText } from "./shareView.ts";
import "../ui/shop.css";
import "../ui/presets.css";

/** More than any build costs: every row of the sheet stays buyable. */
const ENDLESS_CREDITS = 1e9;

export class PresetEditor {
  private readonly root: HTMLElement;
  private readonly sheet: SheetView;
  private readonly list: HTMLElement;
  private readonly total: HTMLElement;
  private readonly status: HTMLElement;
  private readonly name: HTMLInputElement;
  private readonly figure: HTMLSelectElement;
  private readonly preview = referencePreview();
  private readonly visuals = new ProgramVisuals(new ProgramBook(REFERENCE_BALANCE), this.preview);
  private readonly keys = new KeyMap();
  private readonly slots = new Array<string | null>(PROGRAM_SLOTS).fill(null);
  private order: Order;
  private id: string;
  private readonly adopt: (order: SharedOrder) => BuildPreset;

  /** `adopt` makes a build order that came from a file a new preset of the library (an id and a free name). */
  constructor(parent: HTMLElement, preset: BuildPreset, adopt: (order: SharedOrder) => BuildPreset, done: (saved: BuildPreset | null) => void) {
    this.id = preset.id;
    this.adopt = adopt;
    this.order = replayOrder(this.preview, preset.steps);
    this.root = el("div", "shop preset-editor", parent);
    this.root.setAttribute("role", "dialog");
    this.root.setAttribute("aria-modal", "true");
    this.root.setAttribute("aria-label", "Build order editor");
    const win = el("div", "shop-window", el("div", "shop-window-shell", el("div", "character-panel", this.root)));

    const head = el("header", "shop-bar", win);
    const search = el("div", "shop-bar-search", head);
    el("span", "shop-access", head, "Endless Credits");
    const save = button("editor-link preset-save", head, "Save build order");
    save.onclick = () => done({ id: this.id, name: this.name.value, figure: this.figure.value || null, steps: this.order.steps });
    const close = button("shop-close", head, "×", "Close without saving (Esc)");
    close.setAttribute("aria-label", close.title);
    close.onclick = () => done(null);

    const main = el("div", "sheet-grid", win);
    this.sheet = new SheetView(win, main, search, "Build order", this.visuals, {
      key: (i) => this.keys.label(programAction(i)),
      uplinkKey: this.keys.label("uplink"),
      refresh: () => this.draw(),
      isPending: () => false,
      editProgram: () => this.say("Build orders are made of shop steps; the advanced editor stays in the match shop."),
      buy: (offer, rowKey, index, spell) => this.buy(offer, rowKey, index, spell),
    });
    this.sheet.hero.hidden = true;

    const side = el("aside", "preset-order", win);
    const fields = el("div", "preset-order-fields", side);
    this.name = el("input", "preset-name", fields);
    this.name.type = "text";
    this.name.maxLength = PRESET_LIMITS.nameLength;
    this.name.value = preset.name;
    this.name.setAttribute("aria-label", "Name of the build order");
    this.figure = el("select", "preset-figure", fields);
    this.figure.setAttribute("aria-label", "Operative this build order is for");
    for (const [value, label] of [["", "Any Operative"], ...FIGURES.map((id) => [id, figureLabel(id)])]) {
      const option = el("option", "", this.figure, label);
      option.value = value;
    }
    this.figure.value = preset.figure ?? "";
    el("h2", "preset-order-title", side, "Purchase order");
    this.list = el("ol", "preset-order-list", side);
    const foot = el("div", "preset-order-foot", side);
    this.total = el("span", "preset-order-total ui-num", foot);
    const undo = button("editor-link", foot, "Undo last");
    undo.onclick = () => this.replace(removeEntry(this.preview, this.order, this.order.steps.length - 1));
    const share = el("div", "preset-order-share", side);
    const current = (): SharedOrder => ({ name: this.name.value.trim() || "Build order", figure: this.figure.value || null, steps: this.order.steps });
    button("editor-link", share, "Export file", "Save this build order as a file to pass on").onclick = () => {
      downloadText(sharedFileName(current().name), writeShared(current()));
      this.say("Exported. Drop such a file onto this editor or the Build orders tile to import it.");
    };
    button("editor-link", share, "Copy as text", "Copy this build order to the clipboard").onclick = () => {
      void copyText(writeShared(current())).then((ok) => this.say(ok ? "Copied to the clipboard." : "The browser refused the clipboard. Use Export file instead."));
    };
    acceptDrop(this.root, (text) => this.load(text), (message) => this.say(message));

    const footer = el("footer", "shop-foot", win);
    this.status = el("span", "shop-status", footer);
    this.status.setAttribute("role", "status");
    el("span", "shop-hints", footer, "Buy in the order the match should buy · − takes the last such step back · reference prices");

    this.root.addEventListener("keydown", (event) => {
      event.stopPropagation();
      if (event.key === "Escape") done(null);
    });
    this.sayProblems();
    this.syncSlots();
    this.draw();
    close.focus({ preventScroll: true });
  }

  private say(text: string): void {
    this.status.textContent = text;
  }

  /**
   * A dropped file: its build order is taken into the editor as a new copy (saving it never replaces the preset
   * that was open). A file that cannot be read leaves the editor as it was.
   */
  private load(text: string): void {
    const read = importShared(this.preview, text);
    if (!read.ok) {
      this.say(read.message);
      return;
    }
    const copy = this.adopt(read.order);
    this.id = copy.id;
    this.name.value = copy.name;
    this.figure.value = copy.figure ?? "";
    this.order = replayOrder(this.preview, copy.steps);
    this.slots.fill(null);
    this.syncSlots();
    this.draw();
    this.say([`Imported "${copy.name}" as a new build order (${copy.steps.length} entries). Save to keep it.`, ...read.notes].join(" "));
  }

  private buy(offer: PricedOffer, rowKey: string, index?: number, spell?: ProgramDef): void {
    const undone = takeBack(this.preview, this.order, offer.id, offer.build, (a, b) => matchesPurchase(a, b, this.preview));
    if (undone) {
      this.replace(undone);
      return;
    }
    if (this.order.steps.length >= PRESET_LIMITS.steps) {
      this.say(`A build order holds at most ${PRESET_LIMITS.steps} entries.`);
      return;
    }
    const next = appendEntry(this.preview, this.order, stepIdOf(offer));
    if (!next) {
      this.say("The shop does not offer that step for this build.");
      return;
    }
    const added = next.entries.at(-1);
    this.say(added?.furtherCopy ? `${added.label}: this order holds that Program already, so this entry buys one more of it. Remove it with × if you meant an upgrade.` : "");
    this.order = next;
    this.syncSlots(index, spell?.id);
    if (index !== undefined && spell) this.sheet.onProgramInstalled(index, false);
    else if (rowKey.startsWith("padd:")) this.sheet.onProgramInstalled(undefined, true);
    else if (rowKey.startsWith("badd:")) this.sheet.onEffectAdded(rowKey.split(":")[1]);
    else if (rowKey.startsWith("radd:")) this.sheet.onRechargeAdded(rowKey.split(":")[1]);
    else if (rowKey.startsWith("selopt:")) this.sheet.onSelectorApplied(rowKey.split(":")[1]);
    this.draw();
  }

  private replace(next: Order): void {
    const gone = this.order.steps.length - next.steps.length;
    this.order = next;
    this.say(gone > 1 ? `${gone} entries removed (the later ones depended on the first).` : "");
    this.syncSlots();
    this.draw();
  }

  /** What of the loaded order does not fit, said once when it is opened. */
  private sayProblems(): void {
    const problems: OrderProblem[] = this.order.entries.flatMap((e, index) => (e.problem ? [{ index, id: e.id, reason: e.problem, repeat: e.waiting }] : []));
    if (problems.length > 0) this.say(problemNote(problems, "They are marked in the list"));
  }

  /** A repeat purchase from an older build order, kept by the player as a second copy. */
  private confirm(index: number): void {
    this.replace(replayOrder(this.preview, confirmRepeat(this.order.steps, index)));
    this.say(`Entry ${index + 1} now buys a second copy of the Program.`);
  }

  /** Active Programs take the key the player bought them on, else the first free one, as in a match. */
  private syncSlots(index?: number, id?: string): void {
    const active = (this.order.build.programs ?? []).filter((def) => this.visuals.of(def)?.info.kind !== "passive").map((def) => def.id);
    const next = assignSlots(this.slots, active);
    if (index !== undefined && id !== undefined && next[index] === null) {
      const at = next.indexOf(id);
      if (at >= 0) next[at] = null;
      next[index] = id;
    }
    this.slots.splice(0, this.slots.length, ...next);
  }

  private draw(): void {
    const plan = characterPlan(REFERENCE_BALANCE, this.order.build, this.preview, this.slots);
    this.sheet.draw(characterModel(plan, { canShop: true, credits: ENDLESS_CREDITS }, false), null, null);
    drawOrderList(this.list, this.order.entries, (index) => this.replace(removeEntry(this.preview, this.order, index)), (index) => this.confirm(index));
    const sum = this.order.entries.at(-1)?.total ?? 0;
    this.total.textContent = `${this.order.entries.length} entries · ${sum} CR`;
  }

  dispose(): void {
    this.sheet.dispose();
    this.root.remove();
  }
}
