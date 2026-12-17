// The menu's build-order tile: the saved presets, the one in force for the picked Operative, the way into the
// editor, and passing build orders on (file, clipboard). Draws menuModel.ts; the library itself is storage.ts.
import type { BuildPreset } from "@cyberlane/protocol";
import { figureLabel } from "../figureTable.ts";
import { button, el, setOptions } from "../menu/dom.ts";
import type { OrderProblem } from "./entries.ts";
import { adoptPreset, canAdd, choosePreset, deletePreset, draftPreset, duplicatePreset, savePreset } from "./library.ts";
import { presetMenuModel } from "./menuModel.ts";
import { importShared, sharedFileName, writeShared, type SharedOrder } from "./share.ts";
import { acceptDrop, copyText, downloadText, pasteText, pickFile } from "./shareView.ts";
import { PresetStore } from "./storage.ts";
import "../ui/presets.css";

export class PresetSection {
  readonly element: HTMLDetailsElement;
  private readonly store = new PresetStore(() => this.render());
  private readonly note: HTMLElement;
  private readonly body: HTMLElement;
  private figure: string | null = null;
  private editor: { dispose(): void } | null = null;
  /** What the last import, export or copy came to; shown until the next one. */
  private message = "";
  /** The orders checked against the shop, once its catalogue is loaded (only when there are orders to check). */
  private check: ((steps: readonly string[]) => OrderProblem[]) | null = null;
  private checking = false;

  constructor() {
    this.element = el("details", "menu-tile menu-tile-presets ui-panel ui-fold");
    const head = el("summary", "menu-tile-summary", this.element);
    el("span", "menu-tile-title", head, "Build orders");
    this.note = el("span", "menu-tile-note", head);
    this.body = el("div", "menu-tile-body preset-menu", this.element);
    acceptDrop(this.element, (text) => void this.importText(text), (message) => this.say(message));
    // Ctrl+V on the tile works where the browser does not hand the clipboard to a button.
    this.body.addEventListener("paste", (event) => {
      const text = event.clipboardData?.getData("text/plain");
      if (!text || (event.target instanceof HTMLElement && event.target.matches("input, textarea"))) return;
      event.preventDefault();
      void this.importText(text);
    });
    this.render();
  }

  /** The Operative picked in the menu or the room. */
  setFigure(figure: string | null): void {
    if (figure === this.figure) return;
    this.figure = figure;
    this.render();
  }

  setAccount(signedIn: boolean): void {
    void this.store.account(signedIn);
  }

  private say(message: string): void {
    this.message = message;
    this.render();
  }

  /** Loads the shop's catalogue once there is an order to check, so that the tile says what does not fit. */
  private loadCheck(): void {
    if (this.check || this.checking || this.store.library.presets.length === 0) return;
    this.checking = true;
    void Promise.all([import("./referencePreview.ts"), import("./entries.ts")]).then(([{ referencePreview }, { checkOrder }]) => {
      const preview = referencePreview();
      this.check = (steps) => checkOrder(preview, steps);
      this.render();
    });
  }

  private render(): void {
    this.loadCheck();
    const model = presetMenuModel(this.store.library, this.figure, figureLabel, this.store.state, this.check);
    this.note.textContent = model.note;
    const body = this.body;
    body.replaceChildren();
    el("p", "room-note", body, "A build order is a shopping list in order. In a match the game buys its next entries by itself whenever you stand in your base (or are offline) and can pay for them; you can pause that in the shop and buy by hand at any time.");
    if (model.choice) {
      const field = el("label", "lobby-field preset-choice", body);
      el("span", "ui-label", field, model.choice.label);
      const select = el("select", "", field);
      setOptions(select, model.choice.options, model.choice.selected);
      const figure = this.figure as string;
      select.addEventListener("change", () => void this.store.save(choosePreset(this.store.library, figure, select.value || null)));
    }
    const list = el("ul", "preset-list", body);
    for (const row of model.rows) {
      const item = el("li", `preset-item${row.active ? " active" : ""}`, list);
      const text = el("span", "preset-item-text", item);
      el("b", "", text, row.name);
      el("span", "preset-item-meta", text, `${row.scope} · ${row.entries}${row.active ? " · in use" : ""}`);
      if (row.warning) el("span", "preset-item-warning", text, row.warning);
      const preset = this.store.library.presets.find((p) => p.id === row.id) as BuildPreset;
      button(item, "Edit", () => this.edit(preset), "small");
      button(item, "Duplicate", () => void this.store.save(duplicatePreset(this.store.library, row.id, Date.now())), "small ghost").disabled = !model.canAdd;
      button(item, "Export", () => this.exportFile(preset), "small ghost").title = "Save as a file to pass on";
      button(item, "Copy", () => void this.copy(preset), "small ghost").title = "Copy as text to the clipboard";
      button(item, "Delete", () => void this.store.save(deletePreset(this.store.library, row.id)), "small danger");
    }
    const actions = el("div", "preset-actions", body);
    button(actions, "New build order", () => this.edit(draftPreset(this.store.library, null, Date.now())), "primary preset-new").disabled = !model.canAdd;
    button(actions, "Import file", () => pickFile((text) => void this.importText(text), (message) => this.say(message)), "ghost preset-import").disabled = !model.canAdd;
    button(actions, "Paste", () => void this.paste(), "ghost preset-paste").disabled = !model.canAdd;
    el("p", "room-note preset-share-note", body, "Build orders can be passed on: export one as a file or copy it as text; import by file, by dropping a file here, or by pasting.");
    const status = el("p", "preset-share-status", body, this.message);
    status.setAttribute("role", "status");
    status.hidden = this.message === "";
    el("p", "room-note preset-storage", body, model.storage);
  }

  private exportFile(preset: BuildPreset): void {
    downloadText(sharedFileName(preset.name), writeShared(preset));
    this.say(`Exported "${preset.name}" as ${sharedFileName(preset.name)}.`);
  }

  private async copy(preset: BuildPreset): Promise<void> {
    const ok = await copyText(writeShared(preset));
    this.say(ok ? `Copied "${preset.name}" to the clipboard.` : "The browser refused the clipboard. Use Export instead.");
  }

  private async paste(): Promise<void> {
    const text = await pasteText();
    if (text === null) this.say("The browser did not hand out the clipboard. Click into this tile and press Ctrl+V instead.");
    else await this.importText(text);
  }

  /** A text from a file or the clipboard: checked against the shop and saved as a new build order. */
  private async importText(text: string): Promise<void> {
    if (!canAdd(this.store.library)) {
      this.say("The library is full. Delete a build order before importing another.");
      return;
    }
    // The shop's catalogue is loaded when it is first needed, not with the menu.
    const { referencePreview } = await import("./referencePreview.ts");
    const read = importShared(referencePreview(), text);
    if (!read.ok) {
      this.say(read.message);
      return;
    }
    const preset = this.adopt(read.order);
    await this.store.save(savePreset(this.store.library, preset));
    this.say([`Imported "${preset.name}" (${preset.steps.length} entries) as a new build order. Edit it to rename or change it.`, ...read.notes].join(" "));
  }

  private adopt(order: SharedOrder): BuildPreset {
    return adoptPreset(this.store.library, order, Date.now());
  }

  private edit(preset: BuildPreset): void {
    if (this.editor) return;
    // The editor carries the shop's whole sheet: it is loaded when somebody opens it, not with the menu.
    void import("./editorView.ts").then(({ PresetEditor }) => {
      this.editor = new PresetEditor(document.body, preset, (order) => this.adopt(order), (saved) => {
        this.editor?.dispose();
        this.editor = null;
        if (!saved) return;
        const fresh = !this.store.library.presets.some((p) => p.id === saved.id);
        let library = savePreset(this.store.library, saved);
        // A new build order is put to use at once for the Operative at hand, unless another one is in use there.
        if (fresh && this.figure && !library.chosen[this.figure] && (saved.figure === null || saved.figure === this.figure)) library = choosePreset(library, this.figure, saved.id);
        void this.store.save(library);
      });
    });
  }
}
