// Build orders outside and inside a match, without a page: the reference of native/client/shop/orders.
//
// What packages/client/src/presets/menuPanel.ts (the "Build orders" tile), editorView.ts (the build-order editor),
// shareView.ts (file and clipboard), storage.ts (the library in localStorage) and matchAutoBuy.ts do, with the
// drawing taken out. Three things are turned inside out so that nothing here waits or is called back:
//   - the library is kept by a Store (connection.ts) under storage.ts's key and with its text;
//   - `Date.now()` as the seed of a new order's id is the `now` an intent arrives with;
//   - a file download, the clipboard and the file picker are the drawing side's: OrderExport answers with
//     `orders.outgoing`, an imported text arrives as OrderImport, and what the platform did with either comes back
//     as OrderShareResult, which words the status line the browser worded right after the call.
// Every text is the models' or the views'; nothing is worded here.
import type { BuildPreset, Command, MatchStart, PresetLibrary, ProgramDef } from "@cyberlane/protocol";
import { checkPresetLibrary, emptyPresetLibrary, FIGURES, PRESET_LIMITS } from "@cyberlane/protocol";
import type { Preview } from "@cyberlane/sim";
import { figureLabel } from "../../../packages/client/src/figureTable.ts";
import { assignSlots } from "../../../packages/client/src/game/hud/actionBarModel.ts";
import { PROGRAM_SLOTS } from "../../../packages/client/src/keybindings.ts";
import { AutoBuy } from "../../../packages/client/src/presets/autoBuy.ts";
import { checkOrder, confirmRepeat, problemNote, type OrderProblem } from "../../../packages/client/src/presets/entries.ts";
import { adoptPreset, canAdd, choosePreset, chosenFor, deletePreset, draftPreset, duplicatePreset, migrateLibrary, presetsFor, savePreset } from "../../../packages/client/src/presets/library.ts";
import { presetMenuModel, type PresetMenuModel } from "../../../packages/client/src/presets/menuModel.ts";
import { appendEntry, removeEntry, replayOrder, stepIdOf, takeBack, type Order } from "../../../packages/client/src/presets/orderModel.ts";
import { REFERENCE_BALANCE, referencePreview } from "../../../packages/client/src/presets/referencePreview.ts";
import { importShared, sharedFileName, writeShared, type SharedOrder } from "../../../packages/client/src/presets/share.ts";
import type { SyncState } from "../../../packages/client/src/presets/storage.ts";
import { ProgramBook } from "../../../packages/client/src/programs/model.ts";
import { characterModel, characterPlan, type PricedOffer } from "../../../packages/client/src/shop/characterModel.ts";
import { matchesPurchase } from "../../../packages/client/src/shop/purchase.ts";
import { buildSheetViewModel, type SheetViewModel } from "../../../packages/client/src/shop/sheetModel.ts";
import { findSheetStep, toggleSheetRow } from "../../../packages/client/src/shop/sheetNav.ts";
import { createSheetUiState, type SheetUiState } from "../../../packages/client/src/shop/sheetTypes.ts";
import type { Store } from "./connection.ts";
import { applySheetChoice, findSheetChoice, keyLabel, plain, querySheetRow, sheetArt, Visuals } from "./interface.ts";
import type { PlayerIntent } from "./session.ts";
import { intentType } from "./session.ts";

type Json = Record<string, unknown>;

/** storage.ts KEY. */
const KEY = "cyberlane.presets.v1";
/** BuildOrders.adoptUnchosen ran for this store (the port's own key: the browser needed no such repair). */
const ADOPTED_KEY = "cyberlane.presets.adopted.v1";
/** More than any build costs: every row of the sheet stays buyable (editorView.ts ENDLESS_CREDITS). */
const ENDLESS_CREDITS = 1e9;
/** shareView.ts TOO_LARGE. */
const TOO_LARGE = "That file is too large to be a build order.";

/** storage.ts saveLocal. */
function saveLocal(store: Store, library: PresetLibrary): void {
  store.set(KEY, JSON.stringify(library));
}

/** storage.ts loadLocalLibrary: the stored library, migrated (and written back) if an older build stored it. */
export function loadLocalLibrary(store: Store): PresetLibrary {
  let stored: PresetLibrary | null;
  try {
    const raw = store.get(KEY);
    stored = raw ? checkPresetLibrary(JSON.parse(raw)) : null;
  } catch {
    stored = null;
  }
  if (!stored) return emptyPresetLibrary();
  const m = migrateLibrary(stored);
  if (m.migrated) saveLocal(store, m.library);
  return m.library;
}

/** matchAutoBuy.ts startAutoBuy, the library read from the Store: null when no build order is in force for the seat's Operative (or it is empty). */
export function startAutoBuy(store: Store, match: MatchStart, preview: Preview, send: (cmd: Command) => number, notice: (text: string) => void): AutoBuy | null {
  const preset = chosenFor(loadLocalLibrary(store), match.roster[match.seat]?.figure ?? null);
  if (!preset || preset.steps.length === 0) return null;
  notice(`Build order ${preset.name}: auto-buy is on (pause it in the shop)`);
  // What of the order does not fit is said before anything is bought; it is passed over, never replaced.
  const note = problemNote(checkOrder(preview, preset.steps), "Fix it in the build-order editor after the match");
  if (note) notice(`Build order ${preset.name}: ${note}`);
  return new AutoBuy(preview, preset, { send, notice, same: (wanted, actual) => matchesPurchase(wanted, actual, preview) });
}

/** What lasts while the build-order editor is open (editorView.ts PresetEditor's fields). */
interface OpenEditor {
  id: string;
  /** The name field's text (the input's value). */
  name: string;
  /** The figure select's value; "" is "Any Operative". */
  figure: string;
  order: Order;
  slots: (string | null)[];
  /** The footer's status line. */
  status: string;
  // ---- the sheet inside it (sheetView.ts SheetView's fields)
  ui: SheetUiState;
  vm: SheetViewModel | null;
  pendingExpandEffect: { programId: string; known: Set<string> } | null;
}

export class BuildOrders {
  private readonly store: Store;
  // ---- storage.ts PresetStore
  private library: PresetLibrary;
  /** Without an account service here the library is this machine's (storage.ts `state` stays "local"). */
  private state: SyncState = "local";
  // ---- menuPanel.ts PresetSection
  private figure: string | null;
  /** What the last import, export or copy came to; shown until the next one. */
  private message = "";
  /** The orders checked against the shop, once there is an order to check. */
  private check: ((steps: readonly string[]) => OrderProblem[]) | null = null;
  private model: PresetMenuModel;
  // ---- editorView.ts PresetEditor
  private editor: OpenEditor | null = null;
  private preview: Preview | null = null;
  private visuals: Visuals | null = null;
  // ---- shareView.ts: what was last written out for the drawing side
  private outgoing = { serial: 0, toFile: false, fileName: "", text: "" };
  private outgoingName = "";
  private outgoingFromEditor = false;

  constructor(store: Store, figure: string | null) {
    this.store = store;
    this.library = loadLocalLibrary(store);
    this.figure = figure;
    this.model = this.render();
  }

  /** menuPanel.ts setFigure: the Operative picked in the menu or the room. */
  setFigure(figure: string | null): void {
    if (figure === this.figure) return;
    this.figure = figure;
    this.model = this.render();
  }

  /**
   * Once per store, with the Operative at hand known: if no build order is in force for any Operative, the first
   * saved one that fits is put in force for it. The game's menu knew no Operative before 2026-11-25, so menuPanel.ts's
   * rule (a new build order is put to use at once for the Operative at hand) had put none in force; this applies it
   * as it would have applied at the save. Marked in the store, so that a later "Off" stays off.
   */
  adoptUnchosen(): void {
    if (this.store.get(ADOPTED_KEY) === "1" || this.figure === null) return;
    this.store.set(ADOPTED_KEY, "1");
    if (Object.keys(this.library.chosen).length > 0) return;
    const first = presetsFor(this.library, this.figure);
    if (first.length === 0) return;
    this.save(choosePreset(this.library, this.figure, first[0].id));
  }

  /** matchAutoBuy.ts startAutoBuy. */
  startAutoBuy(match: MatchStart, preview: Preview, send: (cmd: Command) => number, notice: (text: string) => void): AutoBuy | null {
    return startAutoBuy(this.store, match, preview, send, notice);
  }

  /** referencePreview.ts referencePreview, made when it is first needed (menuPanel.ts loads it with a dynamic import). */
  private shopPreview(): Preview {
    if (!this.preview) this.preview = referencePreview();
    return this.preview;
  }

  /** editorView.ts `visuals` field. */
  private shopVisuals(): Visuals {
    if (!this.visuals) this.visuals = new Visuals(new ProgramBook(REFERENCE_BALANCE), this.shopPreview());
    return this.visuals;
  }

  /** menuPanel.ts loadCheck: the catalogue is loaded once there is an order to check. */
  private loadCheck(): void {
    if (this.check || this.library.presets.length === 0) return;
    const preview = this.shopPreview();
    this.check = (steps) => checkOrder(preview, steps);
  }

  /** menuPanel.ts render: the tile's model, asked again whenever the library, the figure or the status changed. */
  private render(): PresetMenuModel {
    this.loadCheck();
    return presetMenuModel(this.library, this.figure, figureLabel, this.state, this.check);
  }

  /** menuPanel.ts say. */
  private say(message: string): void {
    this.message = message;
    this.model = this.render();
  }

  /** storage.ts PresetStore.save (the account's copy is not this file's: no request goes out). */
  private save(library: PresetLibrary): void {
    this.library = library;
    saveLocal(this.store, library);
    this.model = this.render();
  }

  /** menuPanel.ts adopt. */
  private adopt(order: SharedOrder, now: number): BuildPreset {
    return adoptPreset(this.library, order, Math.floor(now));
  }

  /** menuPanel.ts importText: a text from a file or the clipboard, checked against the shop and saved as a new build order. */
  private importText(text: string, now: number): void {
    if (!canAdd(this.library)) {
      this.say("The library is full. Delete a build order before importing another.");
      return;
    }
    const read = importShared(this.shopPreview(), text);
    if (!read.ok) {
      this.say(read.message);
      return;
    }
    const preset = this.adopt(read.order, now);
    this.save(savePreset(this.library, preset));
    this.say([`Imported "${preset.name}" (${preset.steps.length} entries) as a new build order. Edit it to rename or change it.`, ...read.notes].join(" "));
  }

  /** menuPanel.ts edit and editorView.ts PresetEditor's constructor. */
  private edit(preset: BuildPreset): void {
    if (this.editor) return;
    const order = replayOrder(this.shopPreview(), preset.steps);
    const e: OpenEditor = {
      id: preset.id,
      name: preset.name,
      figure: preset.figure ?? "",
      order,
      slots: new Array<string | null>(PROGRAM_SLOTS).fill(null),
      status: "",
      ui: createSheetUiState(),
      vm: null,
      pendingExpandEffect: null,
    };
    this.editor = e;
    this.sayProblems(e);
    this.syncSlots(e, undefined, undefined);
    this.draw(e);
  }

  /** menuPanel.ts edit, the `done` callback: the editor closes; a saved order goes into the library. */
  private done(saved: BuildPreset | null): void {
    this.editor = null;
    if (!saved) return;
    const fresh = !this.library.presets.some((p) => p.id === saved.id);
    let library = savePreset(this.library, saved);
    // A new build order is put to use at once for the Operative at hand, unless another one is in use there.
    if (fresh && this.figure && !library.chosen[this.figure] && (saved.figure === null || saved.figure === this.figure)) library = choosePreset(library, this.figure, saved.id);
    this.save(library);
  }

  /** editorView.ts say. */
  private sayEditor(e: OpenEditor, text: string): void {
    e.status = text;
  }

  /** editorView.ts `current`: the order open in the editor as it would be written out. */
  private current(e: OpenEditor): SharedOrder {
    return { name: e.name.trim() || "Build order", figure: e.figure || null, steps: e.order.steps };
  }

  /** editorView.ts load: a dropped file's build order is taken into the editor as a new copy. */
  private load(e: OpenEditor, text: string, now: number): void {
    const read = importShared(this.shopPreview(), text);
    if (!read.ok) {
      this.sayEditor(e, read.message);
      return;
    }
    const copy = this.adopt(read.order, now);
    e.id = copy.id;
    e.name = copy.name;
    e.figure = copy.figure ?? "";
    e.order = replayOrder(this.shopPreview(), copy.steps);
    e.slots.fill(null);
    this.syncSlots(e, undefined, undefined);
    this.draw(e);
    this.sayEditor(e, [`Imported "${copy.name}" as a new build order (${copy.steps.length} entries). Save to keep it.`, ...read.notes].join(" "));
  }

  /** editorView.ts buy: a click on a row of the sheet becomes an entry, or takes one back. */
  private buy(e: OpenEditor, offer: PricedOffer, rowKey: string, index: number | undefined, spell: ProgramDef | undefined): void {
    const preview = this.shopPreview();
    const undone = takeBack(preview, e.order, offer.id, offer.build, (a, b) => matchesPurchase(a, b, preview));
    if (undone) {
      this.replace(e, undone);
      return;
    }
    if (e.order.steps.length >= PRESET_LIMITS.steps) {
      this.sayEditor(e, `A build order holds at most ${PRESET_LIMITS.steps} entries.`);
      return;
    }
    const next = appendEntry(preview, e.order, stepIdOf(offer));
    if (!next) {
      this.sayEditor(e, "The shop does not offer that step for this build.");
      return;
    }
    const added = next.entries.at(-1);
    this.sayEditor(e, added?.furtherCopy ? `${added.label}: this order holds that Program already, so this entry buys one more of it. Remove it with × if you meant an upgrade.` : "");
    e.order = next;
    this.syncSlots(e, index, spell?.id);
    if (index !== undefined && spell) this.onProgramInstalled(e, index, false);
    else if (rowKey.startsWith("padd:")) this.onProgramInstalled(e, undefined, true);
    else if (rowKey.startsWith("badd:")) this.onEffectAdded(e, rowKey.split(":")[1]);
    else if (rowKey.startsWith("radd:")) e.ui.openRechargeAdd.delete(rowKey.split(":")[1]); // sheetView.ts onRechargeAdded
    else if (rowKey.startsWith("selopt:")) this.onSelectorApplied(e, rowKey.split(":")[1]);
    this.draw(e);
  }

  /** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
  private onProgramInstalled(e: OpenEditor, slotIndex: number | undefined, isPassive: boolean): void {
    if (slotIndex !== undefined && e.ui.openStarterSlot === slotIndex) {
      e.ui.openStarterSlot = null;
      e.ui.familyFilter.delete("starters");
    }
    if (isPassive) {
      e.ui.addPassiveOpen = false;
      e.ui.familyFilter.delete("passives");
    }
  }

  /** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
  private onEffectAdded(e: OpenEditor, programId: string): void {
    const prev = this.findEquipped(e, programId);
    e.pendingExpandEffect = { programId, known: new Set(prev ? prev.effects.map((x) => x.effectKey) : []) };
    e.ui.openAddEffects.delete(programId);
    e.ui.familyFilter.delete(`add:${programId}`);
  }

  /** sheetView.ts onSelectorApplied: the Program's open trays close. */
  private onSelectorApplied(e: OpenEditor, programId: string): void {
    for (const k of [...e.ui.openSelectors]) {
      if (k.startsWith(`sel:${programId}:`)) e.ui.openSelectors.delete(k);
    }
  }

  /** sheetView.ts findEquipped. */
  private findEquipped(e: OpenEditor, programId: string) {
    if (!e.vm) return null;
    for (const s of e.vm.programSlots) if (s.kind === "equipped" && s.programId === programId) return s;
    for (const p of e.vm.passives) if (p.programId === programId) return p;
    return null;
  }

  /** editorView.ts replace: the order after entries were taken out. */
  private replace(e: OpenEditor, next: Order): void {
    const gone = e.order.steps.length - next.steps.length;
    e.order = next;
    this.sayEditor(e, gone > 1 ? `${gone} entries removed (the later ones depended on the first).` : "");
    this.syncSlots(e, undefined, undefined);
    this.draw(e);
  }

  /** editorView.ts sayProblems: what of the loaded order does not fit, said once when it is opened. */
  private sayProblems(e: OpenEditor): void {
    const problems: OrderProblem[] = e.order.entries.flatMap((x, index) => (x.problem ? [{ index, id: x.id, reason: x.problem, repeat: x.waiting }] : []));
    if (problems.length > 0) this.sayEditor(e, problemNote(problems, "They are marked in the list"));
  }

  /** editorView.ts confirm: a repeat purchase from an older build order, kept by the player as a second copy. */
  private confirm(e: OpenEditor, index: number): void {
    this.replace(e, replayOrder(this.shopPreview(), confirmRepeat(e.order.steps, index)));
    this.sayEditor(e, `Entry ${index + 1} now buys a second copy of the Program.`);
  }

  /** editorView.ts syncSlots: active Programs take the key the player bought them on, else the first free one. */
  private syncSlots(e: OpenEditor, index: number | undefined, id: string | undefined): void {
    const visuals = this.shopVisuals();
    const active = (e.order.build.programs ?? []).filter((def) => visuals.of(def)?.info.kind !== "passive").map((def) => def.id);
    const next = assignSlots(e.slots, active);
    if (index !== undefined && id !== undefined && next[index] === null) {
      const at = next.indexOf(id);
      if (at >= 0) next[at] = null;
      next[index] = id;
    }
    e.slots.splice(0, e.slots.length, ...next);
  }

  /** editorView.ts draw with sheetView.ts draw: the sheet's rows for the order's build, with endless Credits. */
  private draw(e: OpenEditor): void {
    const plan = characterPlan(REFERENCE_BALANCE, e.order.build, this.shopPreview(), e.slots);
    const model = characterModel(plan, { canShop: true, credits: ENDLESS_CREDITS }, false);
    const key = (i: number) => keyLabel(`program${i + 1}`);
    let vm = buildSheetViewModel(model, key, keyLabel("uplink"), e.ui, null, null);
    if (e.pendingExpandEffect) {
      const { programId, known } = e.pendingExpandEffect;
      e.pendingExpandEffect = null;
      const eq = [...vm.programSlots, ...vm.passives].find((s) => s.kind === "equipped" && s.programId === programId);
      if (eq && eq.kind === "equipped") {
        let added = false;
        for (const x of eq.effects) {
          if (!known.has(x.effectKey)) {
            e.ui.expandedEffects.add(x.effectKey);
            added = true;
          }
        }
        if (added) vm = buildSheetViewModel(model, key, keyLabel("uplink"), e.ui, null, null);
      }
    }
    e.vm = vm;
  }

  /** An intent of the "Build orders" block (view/intents.h), and the sheet's own while the editor is open. Returns whether it was one. */
  intent(i: PlayerIntent, now: number): boolean {
    const e = this.editor;
    switch (intentType(i)) {
      // ---- menuPanel.ts render: the tile's controls.
      case "OrderChoose": {
        // The select's change handler; the intent names the figure the chooser was drawn for.
        const figure = typeof i.figure === "string" && i.figure !== "" ? i.figure : this.figure;
        if (figure === null) return true;
        const id = String(i.id ?? "");
        this.save(choosePreset(this.library, figure, id || null));
        return true;
      }
      case "OrderNew":
        // The button is disabled while the library is full.
        if (!this.model.canAdd) return true;
        this.edit(draftPreset(this.library, null, Math.floor(now)));
        return true;
      case "OrderEdit": {
        const preset = this.library.presets.find((p) => p.id === String(i.id));
        if (preset) this.edit(preset);
        return true;
      }
      case "OrderDuplicate":
        if (!this.model.canAdd) return true;
        this.save(duplicatePreset(this.library, String(i.id), Math.floor(now)));
        return true;
      case "OrderDelete":
        this.save(deletePreset(this.library, String(i.id)));
        return true;
      case "OrderImport": {
        // menuPanel.ts importText on the tile; editorView.ts load while the editor is open (its drop stops there).
        const text = String(i.text ?? "");
        if (e) this.load(e, text, now);
        else this.importText(text, now);
        return true;
      }
      case "OrderExport": {
        // menuPanel.ts exportFile and copy; editorView.ts "Export file" and "Copy as text". The status line is
        // worded when the drawing side reports what became of it (OrderShareResult).
        const id = String(i.id ?? "");
        const toFile = i.toFile !== false;
        let order: SharedOrder | null = null;
        if (id === "") order = e ? this.current(e) : null;
        else order = this.library.presets.find((p) => p.id === id) ?? null;
        if (!order) return true;
        this.outgoing = { serial: this.outgoing.serial + 1, toFile, fileName: sharedFileName(order.name), text: writeShared(order) };
        this.outgoingName = order.name;
        this.outgoingFromEditor = id === "";
        return true;
      }
      case "OrderShareResult": {
        // The texts menuPanel.ts, editorView.ts and shareView.ts say after the browser's call came back.
        const outcome = String(i.outcome ?? "");
        const name = typeof i.name === "string" && i.name !== "" ? i.name : this.outgoingName;
        const inEditor = e !== null && this.outgoingFromEditor;
        if (outcome === "Exported") {
          if (inEditor) this.sayEditor(e, "Exported. Drop such a file onto this editor or the Build orders tile to import it.");
          else this.say(`Exported "${name}" as ${sharedFileName(name)}.`);
        } else if (outcome === "Copied") {
          if (inEditor) this.sayEditor(e, "Copied to the clipboard.");
          else this.say(`Copied "${name}" to the clipboard.`);
        } else if (outcome === "ClipboardRefused") {
          if (inEditor) this.sayEditor(e, "The browser refused the clipboard. Use Export file instead.");
          else this.say("The browser refused the clipboard. Use Export instead.");
        } else if (outcome === "PasteRefused") {
          this.say("The browser did not hand out the clipboard. Click into this tile and press Ctrl+V instead.");
        } else if (outcome === "TooLarge") {
          if (e) this.sayEditor(e, TOO_LARGE);
          else this.say(TOO_LARGE);
        } else if (outcome === "NothingDropped") {
          const text = "Nothing that could be read was dropped. Drop a build-order file.";
          if (e) this.sayEditor(e, text);
          else this.say(text);
        }
        return true;
      }
      // ---- editorView.ts: the editor's own controls.
      case "OrderName":
        // The input's maxLength.
        if (e) e.name = String(i.text ?? "").slice(0, PRESET_LIMITS.nameLength);
        return true;
      case "OrderFigure": {
        const figure = String(i.figure ?? "");
        if (e && (figure === "" || (FIGURES as readonly string[]).includes(figure))) e.figure = figure;
        return true;
      }
      case "OrderRemoveEntry":
        if (e) this.replace(e, removeEntry(this.shopPreview(), e.order, Number(i.index)));
        return true;
      case "OrderKeepCopy":
        if (e) this.confirm(e, Number(i.index));
        return true;
      case "OrderUndo":
        if (e) this.replace(e, removeEntry(this.shopPreview(), e.order, e.order.steps.length - 1));
        return true;
      case "OrderSave":
        if (e) this.done({ id: e.id, name: e.name, figure: e.figure || null, steps: e.order.steps });
        return true;
      case "OrderClose":
        if (e) this.done(null);
        return true;
      // ---- sheetView.ts inside the editor: the sheet's rows are the match shop's.
      case "ShopSearch":
        if (!e) return false;
        e.ui.query = String(i.text ?? "");
        this.draw(e);
        return true;
      case "ShopRowToggle":
        if (!e) return false;
        if (e.vm && toggleSheetRow(e.ui, e.vm, String(i.row), null)) this.draw(e);
        return true;
      case "ShopStep": {
        // sheetView.ts act / startHold fire: the step under the key, unless it is locked.
        if (!e) return false;
        const rowKey = String(i.row);
        const h = e.vm ? findSheetStep(e.vm, rowKey, i.up === false ? "down" : "up") : null;
        if (h && !h.offer.lock) this.buy(e, h.offer, rowKey, h.slotIndex, h.spell);
        return true;
      }
      case "ShopRowChoice": {
        // A button or chip inside a row: the callback of sheetView.ts behind it, the sheet's `buy` being editorView.ts's
        // (a sale or removal takes the order's entry back); `Editor ›` only says where the advanced editor is.
        if (!e) return false;
        const choice = e.vm ? findSheetChoice(e.vm, String(i.row), String(i.id ?? "")) : null;
        if (!choice) return true;
        if (applySheetChoice(e.ui, choice)) this.draw(e);
        else if (choice.kind === "editor") this.sayEditor(e, "Build orders are made of shop steps; the advanced editor stays in the match shop.");
        else if (choice.kind === "buy" && !choice.offer.lock) this.buy(e, choice.offer, choice.rowKey, undefined, undefined);
        return true;
      }
      case "ShopRowQuery":
        if (!e) return false;
        if (querySheetRow(e.ui, String(i.row), String(i.text ?? ""))) this.draw(e);
        return true;
      default:
        return false;
    }
  }

  /** The parts `orders` and `orderEditor` (view/shop.h BuildOrders, OrderEditor), and the sheet while the editor is open. */
  frame(_now: number): { orders: Json; orderEditor: Json; shop: Json | null } {
    const model = this.model;
    // menuPanel.ts render.
    const orders: Json = {
      figure: this.figure ?? "",
      outgoing: { ...this.outgoing },
      note: model.note,
      intro: "A build order is a shopping list in order. In a match the game buys its next entries by itself whenever you stand in your base (or are offline) and can pay for them; you can pause that in the shop and buy by hand at any time.",
      chooserLabel: model.choice ? model.choice.label : "",
      chooser: model.choice ? model.choice.options.map((o) => ({ id: o.value, label: o.label, selected: o.value === model.choice?.selected })) : [],
      rows: model.rows.map((row) => ({ id: row.id, name: row.name, meta: `${row.scope} · ${row.entries}${row.active ? " · in use" : ""}`, warning: row.warning, inForce: row.active })),
      canAdd: model.canAdd,
      shareNote: "Build orders can be passed on: export one as a file or copy it as text; import by file, by dropping a file here, or by pasting.",
      status: this.message,
      storage: model.storage,
    };
    const e = this.editor;
    if (!e) return { orders, orderEditor: { open: false }, shop: null };
    // editorView.ts constructor and draw; orderList.ts drawOrderList. Whether the list follows its end when an
    // entry is added (the browser reads the list's scroll position) is the drawing side's.
    const sum = e.order.entries.at(-1)?.total ?? 0;
    const orderEditor: Json = {
      open: true,
      name: e.name,
      figures: [{ id: "", label: "Any Operative", selected: e.figure === "" }, ...FIGURES.map((id) => ({ id, label: figureLabel(id), selected: e.figure === id }))],
      entries: e.order.entries.map((entry) => ({
        id: entry.id,
        label: entry.label,
        detail: entry.detail,
        cost: entry.problem ? "—" : entry.cost >= 0 ? `${entry.cost} CR` : `${-entry.cost} CR back`,
        total: String(entry.total),
        problem: entry.problem ? `Not bought: ${entry.problem}.` : "",
        furtherCopy: entry.furtherCopy,
        waiting: entry.waiting,
      })),
      emptyText: "Nothing bought yet. Buy on the right, as in the match shop: the order of your clicks is the order of the purchases.",
      footer: `${e.order.entries.length} entries · ${sum} CR`,
      message: e.status,
      hints: "Buy in the order the match should buy · − takes the last such step back · reference prices",
    };
    const shop: Json = { open: true, canShop: true, access: "Endless Credits", credits: ENDLESS_CREDITS, query: e.ui.query, sheet: e.vm ? (plain(e.vm) as Json) : null, art: e.vm ? sheetArt(e.vm, this.shopVisuals()) : {} };
    return { orders, orderEditor, shop };
  }
}
