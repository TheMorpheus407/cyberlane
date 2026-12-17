// The advanced Program editor, without a page: the reference of native/client/shop/editor.
//
// What packages/client/src/shop/advancedEditor.ts (the list of the build's Programs, the install and remove
// buttons) and shop/editor.ts (the form over a Program's tree of blocks, generated from the block specifications)
// do, with the drawing taken out. The form's cards are plain data, flattened in display order; every label,
// range, step, reason and message comes out of the editor's pure modules (editorModel.ts and what it gathers).
// What the browser did with timers and with the page is turned inside out:
//   - `performance.now()` (undo merging) is the `now` an intent arrives with;
//   - the one onChange per animation frame is one check per `frame()`;
//   - the 7 s of a notice and the 350 ms after which a card is laid out again are times compared with `now`;
//   - focus, scrolling and flashes, which the browser did on the page, are the fields `focusPath`, `focusField`,
//     `flashPath`, `flashNew`, `flashAt` of the draft; the open add menu and the open scaling box are the
//     drawing side's own.
// Times in the parts are milliseconds of the caller's clock, as in the other parts of the reference frame.
import type { BuildRequest, PlayerView, ProgramDef } from "@cyberlane/protocol";
import type { BlockSpec, ParamSpec, Preview, PriceBreakdown, SlotSpec } from "@cyberlane/sim";
import { BLOCKS } from "@cyberlane/sim";
import { programIcon } from "../../../packages/client/src/programs/focus.ts";
import { purchaseLock } from "../../../packages/client/src/shop/characterModel.ts";
import { AMOUNT_PARTS, amountCap, amountParts, amountSummary, amountValue } from "../../../packages/client/src/shop/editorAmounts.ts";
import { hasDirectHits, inertParams } from "../../../packages/client/src/shop/editorContext.ts";
import { placeContext, shownDefault } from "../../../packages/client/src/shop/editorDefaults.ts";
import { addChild, changeTypeAt, moveAt, removeAt } from "../../../packages/client/src/shop/editorEdits.ts";
import { placeErrors } from "../../../packages/client/src/shop/editorErrors.ts";
import { EditHistory } from "../../../packages/client/src/shop/editorHistory.ts";
import { blockName, categoryName, lowerFirst, orderedSlots, paramLabel, plainText, readout, slotDoc, slotTitle, unitLabel, valueLabel } from "../../../packages/client/src/shop/editorLabels.ts";
import { acceptedBlocks, blocksOfCategory, changeType, createNode, type TypeChange } from "../../../packages/client/src/shop/editorNodes.ts";
import { clampNumber, sliderScale, stepFor } from "../../../packages/client/src/shop/editorNumbers.ts";
import { childPath, nodeAt } from "../../../packages/client/src/shop/editorPaths.ts";
import { clone, isNode, isObject, own, type NumberDomain, type PlainNode } from "../../../packages/client/src/shop/editorPrimitives.ts";
import { freeId, starterProgram } from "../../../packages/client/src/shop/programIds.ts";
import type { RowError } from "../../../packages/client/src/shop/purchase.ts";
import { restrictedEdits } from "../../../packages/client/src/shop/sellLock.ts";
import type { PlayerIntent } from "./session.ts";
import { intentType } from "./session.ts";

type Json = Record<string, unknown>;

/** editor.ts NAME_MAX. */
const NAME_MAX = 24;
/** editor.ts PROC_HINT. */
const PROC_HINT = "How strongly this Program's hits trigger your on-hit Daemons: 1 counts like a basic attack, 0.5 every second hit, 0 never.";
/** editor.ts showNotice: a notice hides by itself after this long. */
const NOTICE_MS = 7000;
/** editor.ts changed: a card whose settings went in or out of effect is laid out again this long after the edit. */
const INERT_MS = 350;
/** The proc coefficient's number control (editor.ts buildHeader). */
const PROC_DOMAIN: NumberDomain = { min: 0, max: 1, step: 0.05 };
/** The seam's names for editorNumbers.ts Scale. */
const SCALE: Record<string, string> = { lin: "Linear", log: "Log", sqrt: "Sqrt" };

/** editor.ts credits. */
function credits(v: number): string {
  const r = Math.round(v);
  return `${r < 0 ? "-" : "+"}${Math.abs(r).toLocaleString("en-US")} CR`;
}

/** editor.ts plural. */
function plural(n: number, one: string): string {
  return n === 1 ? `1 ${one}` : `${n} ${one}s`;
}

/** One block of the tree as a card (view/editor.h EditorCard). */
interface Card {
  path: string;
  depth: number;
  title: string;
  category: string;
  partial: boolean;
  partialTip: string;
  summary: string;
  cost: string;
  cheaper: boolean;
  dearest: boolean;
  errors: string[];
  params: Param[];
  slots: Slot[];
  changeTo: Json[];
  inList: boolean;
  canMoveUp: boolean;
  canMoveDown: boolean;
  canRemove: boolean;
  removeTip: string;
  unknown: string;
}

/** One setting (view/editor.h EditorParam); the fields of its kind are in `rest`'s place, spread into it. */
type Param = Json & { param: string; error: boolean };

/** One slot of a card (view/editor.h EditorSlot). */
type Slot = Json & { slot: string; error: string };

/** Where a card sits in its parent (editor.ts Place). */
interface Place {
  slotSpec: SlotSpec;
  index: number | null;
  count: number;
}

/** A row of the list with what its Remove button would buy (advancedEditor.ts `removals`). */
interface Removal {
  id: string;
  name: string;
  icon: Json | null;
  build: BuildRequest;
  estimate: number;
}

export class ProgramEditor {
  // ---- advancedEditor.ts AdvancedEditor
  private readonly preview: Preview;
  private readonly reserved: string[];
  private readonly buy: (build: BuildRequest, name: string, price: number, rowKey: string) => void;
  /** shop.ts `editing`: the editor is shown in place of the sheet. */
  private open = false;
  /** Whether a Program is being edited (advancedEditor.ts `editor` is set), else the list is shown. */
  private editing = false;
  /** The id the opened Program is installed under (advancedEditor.ts edit's `def.id`). */
  private openId = "";
  private sketch: ProgramDef | null = null;
  private revision = -1;
  private view: PlayerView | null = null;
  private target: BuildRequest | null = null;
  private estimate = -1;
  private unchanged = false;
  private restricted: string[] = [];
  private locks: Record<string, number> = {};
  private removals: Removal[] = [];
  /** The build's Programs as the list was last made (advancedEditor.ts list's `programs`). */
  private listed: ProgramDef[] = [];
  private busy = false;
  private quote: (b: BuildRequest, estimate: number) => number = (_b, estimate) => estimate;
  private rowError: RowError | null = null;
  private readonly icons = new Map<string, Json | null>();
  // ---- editor.ts ProgramEditor
  private readonly blocks: Record<string, BlockSpec> = BLOCKS;
  private def: ProgramDef = { id: "program", root: null };
  private readOnly = false;
  private errors: string[] = [];
  private costs = new Map<string, number>();
  private history = new EditHistory(this.def);
  /** An edit the host has not been told yet (editor.ts `frame`: one onChange per animation frame). */
  private pendingChange = false;
  /** Settings shown as without effect, per card path, as they were when the card was last laid out. */
  private readonly inertShown = new Map<string, Map<string, string>>();
  /** editor.ts `inertTimer`: the card to look at again, the field that was edited, and when. */
  private inertTimer: { path: string; key: string; at: number } | null = null;
  private notice = "";
  private noticeAt = 0;
  // ---- what the browser did on the page after a change
  private flashPath = "";
  private flashNew = false;
  private flashAt = 0;
  private focusPath = "";
  private focusField = "";
  private focusAt = 0;
  /** The cards of the tree; made again after anything they show changed. */
  private cards: Card[] | null = null;

  constructor(preview: Preview, reserved: string[], buy: (build: BuildRequest, name: string, price: number, rowKey: string) => void) {
    this.preview = preview;
    this.reserved = reserved;
    this.buy = buy;
  }

  /** What the shop shows (view/shop.h ShopView): the sheet, the editor's list, or a Program in the editor. */
  get shown(): "Sheet" | "EditorList" | "EditorProgram" {
    if (!this.open) return "Sheet";
    return this.editing ? "EditorProgram" : "EditorList";
  }

  /** advancedEditor.ts update, called by the shop while the editor is shown (shop.ts update). */
  update(view: PlayerView, busy: boolean, serverPrice: (b: BuildRequest, estimate: number) => number, locks: Record<string, number>, error: RowError | null): void {
    if (!this.open) return;
    this.locks = locks;
    this.view = view;
    if (this.revision !== view.self.revision) {
      this.revision = view.self.revision;
      this.list();
    }
    if (this.editing) this.setReadOnly(busy);
    // The buttons' texts are worded from these when the frame is made.
    this.busy = busy;
    this.quote = serverPrice;
    this.rowError = error;
  }

  /** shop.ts openInEditor with advancedEditor.ts openProgram: straight into editing one equipped Program from the sheet. */
  openProgram(def: ProgramDef): void {
    this.open = true;
    this.edit(def);
  }

  /** programs/visuals.ts ProgramVisuals.of, the icon's part: set, tile and tint of a Program's icon. */
  private iconOf(def: ProgramDef): Json | null {
    const key = JSON.stringify(def);
    const hit = this.icons.get(key);
    if (hit !== undefined) return hit;
    const prog = this.preview.validate(def).program;
    let out: Json | null = null;
    if (prog) {
      const r = this.preview.explain({ augments: {}, programs: [def] });
      const alone = "programs" in r ? ((r as PriceBreakdown).programs[0] ?? null) : null;
      const icon = programIcon(prog, alone ?? undefined);
      out = { set: icon.set, tile: icon.tile, tint: icon.damageType ?? "" };
    }
    if (this.icons.size > 300) this.icons.clear();
    this.icons.set(key, out);
    return out;
  }

  /** advancedEditor.ts list's `fresh`. */
  private fresh(base: string): string {
    return freeId(base, this.listed.map((p) => p.id), this.reserved);
  }

  /** advancedEditor.ts list: back to the build's Programs, each with what removing it would cost. */
  private list(): void {
    this.editing = false;
    this.sketch = null;
    this.target = null;
    this.removals = [];
    this.cards = null;
    this.pendingChange = false;
    this.inertTimer = null;
    this.listed = this.view?.self.build.programs ?? [];
    const owned = this.view?.self.build;
    for (const def of this.listed) {
      if (!owned) continue;
      const build = { ...owned, programs: owned.programs.filter((p) => p.id !== def.id) };
      const estimate = Math.max(0, this.preview.price(build) - this.preview.price(owned));
      this.removals.push({ id: def.id, name: def.name ?? def.id, icon: this.iconOf(def), build, estimate });
    }
  }

  /** advancedEditor.ts edit with editor.ts load: starts editing a deep copy of `def`; undo starts over. */
  private edit(def: ProgramDef): void {
    this.removals = [];
    this.sketch = clone(def);
    this.openId = def.id;
    this.editing = true;
    this.readOnly = false;
    this.pendingChange = false;
    this.inertTimer = null;
    this.notice = "";
    this.flashPath = "";
    this.def = isObject(def) ? clone(def) : { id: "program", root: null };
    this.history = new EditHistory(this.def);
    this.render(false, null, 0);
    this.check();
  }

  /** advancedEditor.ts check: the build with the sketch in it, its price, its errors and the price of every part. */
  private check(): void {
    if (!this.view || !this.sketch || !this.editing) return;
    const build = this.view.self.build;
    const def = this.sketch;
    const found = build.programs.some((p) => p.id === def.id);
    this.target = { augments: build.augments, programs: found ? build.programs.map((p) => (p.id === def.id ? def : p)) : [...build.programs, def] };
    this.unchanged = JSON.stringify(build.programs) === JSON.stringify(this.target.programs);
    const check = this.preview.explain(this.target);
    this.estimate = "errors" in check ? -1 : Math.max(0, check.total - this.preview.price(build));
    this.restricted = this.estimate >= 0 ? restrictedEdits(build, this.target, this.preview) : [];
    // editor.ts showErrors and showCosts.
    this.errors = "errors" in check ? check.errors.filter((e) => typeof e === "string") : [];
    const costs = new Map<string, number>();
    if ("programs" in check) {
      for (const l of check.programs.find((p) => p.id === def.id)?.lines ?? []) costs.set(l.path, (costs.get(l.path) ?? 0) + l.credits);
    }
    this.costs = costs;
    this.cards = null;
  }

  // ---- editor.ts: change notification, undo, notices

  /** editor.ts changed, the animation frame: the host hears of the edits once per frame (advancedEditor.ts onChange). */
  private flush(): void {
    if (!this.pendingChange) return;
    this.pendingChange = false;
    this.sketch = { ...clone(this.def), id: this.openId };
    this.check();
  }

  /** editor.ts setReadOnly: while a purchase is pending nothing can be edited. */
  private setReadOnly(on: boolean): void {
    if (this.readOnly === on) return;
    this.readOnly = on;
    this.render(true, null, 0);
  }

  /** editor.ts render: the cards are made again; errors and costs stay only if the structure is unchanged. */
  private render(keepMarks: boolean, focusKey: string | null, now: number): void {
    this.inertShown.clear();
    this.cards = null;
    if (!keepMarks) {
      this.errors = [];
      this.costs = new Map();
    }
    // The browser gives the focus to the control under `focusKey`; here it is named for the drawing side.
    const bar = focusKey === null ? -1 : focusKey.lastIndexOf("|");
    this.focusPath = focusKey === null || bar < 0 ? "" : focusKey.slice(0, bar);
    this.focusField = focusKey === null || bar < 0 ? "" : focusKey.slice(bar + 1);
    this.focusAt = now;
  }

  /** editor.ts changed: after every edit; `key` names the field, `record` is false for undo and redo themselves. */
  private changed(key: string | null, record: boolean, now: number): void {
    if (record) this.history.record(this.def, key, now);
    this.cards = null;
    if (key !== null && key.includes("|p:")) this.inertTimer = { path: key.slice(0, key.indexOf("|p:")), key, at: now + INERT_MS };
    this.pendingChange = true;
  }

  /** editor.ts structural. */
  private structural(focusKey: string | null, notice: string | null, now: number): void {
    this.render(false, focusKey, now);
    if (notice) this.showNotice(notice, now);
    this.changed(null, true, now);
  }

  /** editor.ts showNotice. */
  private showNotice(text: string, now: number): void {
    this.notice = text;
    this.noticeAt = now;
  }

  /** editor.ts restore: the definition an undo or redo gave back. */
  private restore(def: ProgramDef | null, what: string, now: number): void {
    if (!def || this.readOnly) return;
    this.def = def;
    this.render(false, null, now);
    this.showNotice(`${what}.`, now);
    this.changed(null, false, now);
  }

  /** The flash the browser gave a card after a change (editor.ts flash, and the class `ed-new` of a new card). */
  private flash(path: string, fresh: boolean, now: number): void {
    this.flashPath = path;
    this.flashNew = fresh;
    this.flashAt = now;
  }

  // ---- editor.ts: structural edits

  /** editor.ts add: a new block with values that fit where it goes. */
  private add(path: string, slot: string, id: string, now: number): void {
    const node = createNode(id, this.blocks, 0, placeContext(this.def, path, slot, this.blocks));
    const p = addChild(this.def, path, slot, node, this.blocks);
    this.structural(null, null, now);
    if (!p) return;
    this.flash(p, true, now);
    // The browser asks the page for the first enabled field or select of the new card; here the tree is asked.
    const first = this.firstField(nodeAt(this.def, p), p);
    if (first) {
      this.focusPath = first.path;
      this.focusField = first.field;
      this.focusAt = now;
    }
  }

  /** editor.ts add's querySelector: the first setting below a card whose control is a field or a select that can be used. */
  private firstField(value: unknown, path: string): { path: string; field: string } | null {
    const spec = isNode(value) ? this.blocks[value.block] : undefined;
    if (!isNode(value) || !spec) return null;
    const inert = inertParams(this.def, path, this.blocks);
    const names = Object.keys(spec.params);
    const ordered = [...names.filter((p) => !inert.has(p)), ...names.filter((p) => inert.has(p))];
    for (const name of ordered) {
      const ps = spec.params[name];
      // A set is chips (buttons), and a select that offers no choice is disabled.
      if (ps.kind === "set") continue;
      if (ps.kind === "enum" && this.enumDisabled(ps, value[name])) continue;
      return { path, field: `p:${name}` };
    }
    for (const slot of orderedSlots(spec)) {
      const ss = spec.slots[slot];
      const kid = own(value, slot) ? value[slot] : undefined;
      if (ss.many && Array.isArray(kid)) {
        for (let i = 0; i < kid.length; i++) {
          const hit = this.firstField(kid[i], childPath(path, slot, i));
          if (hit) return hit;
        }
      } else if (!ss.many && kid !== undefined) {
        const hit = this.firstField(kid, childPath(path, slot, null));
        if (hit) return hit;
      }
    }
    return null;
  }

  /** editor.ts remove. */
  private remove(path: string, now: number): void {
    if (removeAt(this.def, path)) this.structural(null, null, now);
  }

  /** editor.ts move: the focus stays on the pressed arrow, or goes to the other one when that one is now disabled. */
  private move(path: string, delta: number, now: number): void {
    const p = moveAt(this.def, path, delta);
    if (!p) return;
    this.structural(`${p}|${delta < 0 ? "up" : "down"}`, null, now);
    // The browser looks whether the focus was lost; the card's new place says the same: the first card of a list
    // has no way up, the last no way down.
    const m = /\[(\d+)\]$/.exec(p);
    const index = m ? Number(m[1]) : 0;
    const list = nodeAt(this.def, p.slice(0, p.lastIndexOf("."))) as PlainNode | undefined;
    const slotName = p.slice(p.lastIndexOf(".") + 1).replace(/\[\d+\]$/, "");
    const siblings = list && Array.isArray(list[slotName]) ? (list[slotName] as unknown[]).length : 0;
    const pressedDisabled = delta < 0 ? index === 0 : index >= siblings - 1;
    if (pressedDisabled) this.focusField = delta < 0 ? "down" : "up";
    this.flash(p, false, now);
  }

  /** editor.ts changeTypeOf. */
  private changeTypeOf(path: string, oldId: string, newId: string, now: number): void {
    const r = changeTypeAt(this.def, path, newId, this.blocks);
    if (!r) return;
    this.structural(`${path}|type`, this.describeChange(r, oldId, newId), now);
    this.flash(path, false, now);
  }

  /** editor.ts changeKind. */
  private changeKind(id: string, now: number): void {
    if (!this.blocks[id]) return;
    const oldId = isNode(this.def.root) ? this.def.root.block : "";
    const r = changeType(this.def.root, id, this.blocks);
    this.def.root = r.node;
    this.structural("header|kind", this.describeChange(r, oldId, id), now);
  }

  /** editor.ts describeChange: what a change of type moved and dropped, in one sentence. */
  private describeChange(r: TypeChange, oldId: string, newId: string): string | null {
    const parts: string[] = [];
    for (const m of r.moved) parts.push(`moved ${plural(m.count, "block")} from "${slotTitle(oldId, m.from)}" to "${slotTitle(newId, m.to)}"`);
    if (r.dropped > 0) parts.push(`removed ${plural(r.dropped, "block")} that ${blockName(newId, this.blocks)} has no place for`);
    if (parts.length === 0) return null;
    const text = parts.join("; ");
    return text.charAt(0).toUpperCase() + text.slice(1) + ".";
  }

  // ---- editor.ts: the settings

  /** editor.ts numberControl, the field's `input` and `change` handlers: a legal value is taken as it is, any other number is clamped. */
  private taken(o: NumberDomain, value: number): number | null {
    if (!Number.isFinite(value)) return null;
    const ok = value >= o.min && value <= o.max && (!o.integer || Number.isInteger(value));
    return ok ? value : clampNumber(o, value);
  }

  /** editor.ts paramRow, the enum's `disabled`: a select that offers no choice. */
  private enumDisabled(ps: Extract<ParamSpec, { kind: "enum" }>, cur: unknown): boolean {
    const valid = typeof cur === "string" && ps.values.indexOf(cur) >= 0;
    return ps.values.length < 2 && (valid || cur === undefined);
  }

  /** The node and the specification of a setting an intent names, or null when there is no such setting. */
  private setting(path: string, param: string): { node: PlainNode; spec: BlockSpec; ps: ParamSpec } | null {
    const node = nodeAt(this.def, path);
    if (!isNode(node)) return null;
    const spec = this.blocks[node.block];
    if (!spec || !own(spec.params as Record<string, unknown>, param)) return null;
    return { node, spec, ps: spec.params[param] };
  }

  /** editor.ts amountControl's domain of one scaling part. */
  private partDomain(key: string, ratio: boolean): NumberDomain {
    const step = key === "maxIntegrity" ? 0.01 : ratio ? 0.05 : undefined;
    return { min: 0, max: amountCap(key), step };
  }

  /** An intent of "The advanced Program editor" block (view/intents.h). Returns whether it was one. */
  intent(i: PlayerIntent, now: number): boolean {
    switch (intentType(i)) {
      // ---- shop.ts setEditor: the link of the sheet's top bar and back.
      case "EditorOpen":
        this.open = i.open !== false;
        return true;
      // ---- advancedEditor.ts list: the list's buttons.
      case "EditorNew":
        if (this.open && !this.editing) this.edit(starterProgram(this.fresh("custom")));
        return true;
      case "EditorEdit": {
        const def = this.listed.find((p) => p.id === String(i.id));
        if (this.open && !this.editing && def) this.edit(def);
        return true;
      }
      case "EditorDuplicate": {
        const def = this.listed.find((p) => p.id === String(i.id));
        if (this.open && !this.editing && def) this.edit({ ...def, id: this.fresh(def.id), name: ((def.name ?? def.id) + " copy").slice(0, 24) });
        return true;
      }
      case "EditorRemove": {
        const row = this.removals.find((r) => r.id === String(i.id));
        if (!this.open || this.editing || !row || !this.view) return true;
        // The button is disabled while a lock stands on it (advancedEditor.ts update).
        const price = this.quote(row.build, row.estimate);
        if (this.locks[row.id] || purchaseLock(this.view.self, price, this.busy)) return true;
        this.buy(row.build, "Remove " + row.name, row.estimate, `editor-remove:${row.id}`);
        return true;
      }
      // ---- advancedEditor.ts edit: the toolbar above a Program.
      case "EditorBack":
        if (this.open && this.editing) this.list();
        return true;
      case "EditorInstall": {
        // On the page a click never comes before the frame that follows an edit: the button is as that frame left it.
        if (this.open && this.editing) this.flush();
        if (!this.open || !this.editing || !this.target || !this.sketch || !this.view) return true;
        // The button's own state (advancedEditor.ts update), then its click handler.
        const price = this.quote(this.target, this.estimate);
        const seconds = Math.max(0, ...this.restricted.map((id) => this.locks[id] ?? 0));
        if (seconds || purchaseLock(this.view.self, price, this.busy) || this.estimate < 0 || this.unchanged) return true;
        this.buy(this.target, this.sketch.name ?? this.openId, this.estimate, `editor-install:${this.openId}`);
        return true;
      }
      case "EditorDismissNotice":
        this.notice = "";
        return true;
      default:
        break;
    }
    if (!intentType(i).startsWith("Editor")) return false;
    // Everything below edits the Program: the controls are absent or disabled outside a Program and while read-only.
    if (!this.open || !this.editing || this.readOnly) return true;
    const path = String(i.path ?? "");
    const param = String(i.param ?? "");
    switch (intentType(i)) {
      // ---- editor.ts buildHeader.
      case "EditorName": {
        const v = String(i.text ?? "").replace(/[\u0000-\u001f]/g, "").slice(0, NAME_MAX);
        if (v.length > 0) this.def.name = v;
        else delete this.def.name;
        this.changed("header|name", true, now);
        return true;
      }
      case "EditorKind":
        this.changeKind(String(i.block), now);
        return true;
      case "EditorProc": {
        const v = this.taken(PROC_DOMAIN, Number(i.value));
        if (v === null) return true;
        this.def.proc = v;
        this.changed("header|proc", true, now);
        return true;
      }
      case "EditorUndo":
        this.restore(this.history.undo(), "Undone", now);
        return true;
      case "EditorRedo":
        this.restore(this.history.redo(), "Redone", now);
        return true;
      // ---- editor.ts addControl, controls, slotSection.
      case "EditorAdd": {
        const parent = nodeAt(this.def, path);
        const slot = String(i.slot);
        const block = String(i.block);
        const ss = isNode(parent) ? this.blocks[parent.block]?.slots[slot] : undefined;
        // Only what the slot's add control offers can be chosen.
        if (!ss || !acceptedBlocks(ss, this.blocks).some((b) => b.id === block)) return true;
        this.add(path, slot, block, now);
        return true;
      }
      case "EditorRemoveBlock":
        this.remove(path, now);
        return true;
      case "EditorMove":
        this.move(path, Number(i.delta), now);
        return true;
      case "EditorChangeType": {
        const node = nodeAt(this.def, path);
        const block = String(i.block);
        if (isNode(node) && block) this.changeTypeOf(path, node.block, block, now);
        return true;
      }
      case "EditorClearSlot": {
        const node = nodeAt(this.def, path);
        if (!isNode(node)) return true;
        delete node[String(i.slot)];
        this.structural(null, null, now);
        return true;
      }
      // ---- editor.ts paramRow and its controls.
      case "EditorSetNumber": {
        const s = this.setting(path, param);
        if (!s) return true;
        const fk = `${path}|p:${param}`;
        if (s.ps.kind === "number") {
          // The on/off box of an optional number: off leaves the value out of the definition.
          if (i.set === false) {
            if (s.ps.optional !== true) return true;
            delete s.node[param];
            this.changed(fk, true, now);
            return true;
          }
          const v = this.taken({ min: s.ps.min, max: s.ps.max, integer: s.ps.integer }, Number(i.value));
          if (v === null) return true;
          s.node[param] = v;
          this.changed(fk, true, now);
        } else if (s.ps.kind === "amount") {
          // amountControl: the flat part.
          const v = this.taken({ min: 0, max: s.ps.max }, Number(i.value));
          if (v === null) return true;
          const parts = amountParts(own(s.node, param) ? s.node[param] : (s.ps.def ?? 0));
          parts.flat = v;
          s.node[param] = amountValue(parts);
          this.changed(fk, true, now);
        }
        return true;
      }
      case "EditorSetPart": {
        const s = this.setting(path, param);
        const part = AMOUNT_PARTS.find((p) => p.key === String(i.part) && p.key !== "flat");
        if (!s || s.ps.kind !== "amount" || !part) return true;
        const v = this.taken(this.partDomain(part.key, part.ratio), Number(i.value));
        if (v === null) return true;
        const parts = amountParts(own(s.node, param) ? s.node[param] : (s.ps.def ?? 0));
        parts[part.key] = v;
        s.node[param] = amountValue(parts);
        this.changed(`${path}|p:${param}.${part.key}`, true, now);
        return true;
      }
      case "EditorSetOption": {
        const s = this.setting(path, param);
        if (!s) return true;
        const fk = `${path}|p:${param}`;
        const value = String(i.value);
        if (s.ps.kind === "enum") {
          if (s.ps.values.indexOf(value) < 0) return true;
          s.node[param] = value;
          this.changed(fk, true, now);
        } else if (s.ps.kind === "set") {
          // setControl: one value toggled; a set needs at least one entry (the chip then only flashes, on the page).
          const ps = s.ps;
          if (ps.values.indexOf(value) < 0) return true;
          const cur = this.setValues(ps, s.node[param]);
          const on = cur.indexOf(value) >= 0;
          if (on && cur.length <= 1) return true;
          s.node[param] = ps.values.filter((x) => (x === value ? !on : cur.indexOf(x) >= 0));
          this.changed(fk, true, now);
        }
        return true;
      }
      case "EditorSetBool": {
        const s = this.setting(path, param);
        if (!s || s.ps.kind !== "bool") return true;
        s.node[param] = i.on === true;
        this.changed(`${path}|p:${param}`, true, now);
        return true;
      }
      case "EditorSetKey": {
        const s = this.setting(path, param);
        if (!s || s.ps.kind !== "key") return true;
        const clean = String(i.text ?? "").toLowerCase().replace(/[^a-z0-9_]/g, "_").slice(0, 24);
        if (clean.length > 0) s.node[param] = clean;
        else delete s.node[param];
        this.changed(`${path}|p:${param}`, true, now);
        return true;
      }
      default:
        return false;
    }
  }

  /** editor.ts setControl's `current`: the values of a set that are switched on. */
  private setValues(ps: Extract<ParamSpec, { kind: "set" }>, v: unknown): string[] {
    if (Array.isArray(v)) return v.filter((x): x is string => typeof x === "string" && ps.values.indexOf(x) >= 0);
    return ps.def ? ps.def.slice() : [];
  }

  // ---- editor.ts: the cards

  /** editor.ts numberControl: what a slider with its number field shows for a domain. */
  private numberFields(o: NumberDomain, unit: string, value: number): Json {
    const percent = unit.startsWith("share");
    return {
      value,
      min: o.min,
      max: o.max,
      step: stepFor(o),
      scale: SCALE[sliderScale(o)],
      whole: o.integer === true,
      // A share reads as a percentage; `unit` is then what follows the number ("" or " per second").
      unit: percent ? unit.slice(5) : unitLabel(unit),
      percent,
      readout: readout(value, unit),
    };
  }

  /** editor.ts paramRow: one setting with the control of its kind. */
  private paramOf(node: PlainNode, spec: BlockSpec, name: string, inert: Map<string, string>): Param {
    const ps: ParamSpec = spec.params[name];
    const label = paramLabel(spec.id, name);
    const doc = plainText(ps.doc, spec.id, this.blocks);
    const base = { param: name, label, hint: `${label}: ${doc}`, doc, inert: inert.get(name) ?? "", error: false };
    switch (ps.kind) {
      case "number": {
        const o: NumberDomain = { min: ps.min, max: ps.max, integer: ps.integer };
        const fallback = shownDefault(spec.id, name, ps) as number;
        const optional = ps.optional === true;
        const cur = typeof node[name] === "number" ? (node[name] as number) : undefined;
        // While the box is off the browser keeps showing the value it last held; here that is the fallback.
        const shown = cur ?? clampNumber(o, fallback);
        return { ...base, kind: "Number", optional, set: !optional || cur !== undefined, ...this.numberFields(o, ps.unit, shown) };
      }
      case "enum": {
        const cur = node[name];
        const valid = typeof cur === "string" && ps.values.indexOf(cur) >= 0;
        const selected = valid ? (cur as string) : cur === undefined && ps.def !== undefined ? ps.def : "";
        const options: Json[] = [];
        if (!valid && (cur !== undefined || ps.def === undefined)) options.push({ value: "", label: cur === undefined ? "Choose..." : `${String(cur).slice(0, 30)} (not allowed)`, tip: "", selected: selected === "", enabled: false });
        for (const v of ps.values) options.push({ value: v, label: valueLabel(v, name), tip: "", selected: v === selected, enabled: true });
        return { ...base, kind: "Enum", options, disabled: this.readOnly || this.enumDisabled(ps, cur) };
      }
      case "bool":
        return { ...base, kind: "Bool", on: typeof node[name] === "boolean" ? (node[name] as boolean) : ps.def };
      case "key":
        return { ...base, kind: "Key", text: typeof node[name] === "string" ? (node[name] as string) : (ps.def ?? "") };
      case "set": {
        const cur = this.setValues(ps, node[name]);
        return { ...base, kind: "Set", options: ps.values.map((v) => ({ value: v, label: valueLabel(v, name), tip: "", selected: cur.indexOf(v) >= 0, enabled: true })) };
      }
      case "amount": {
        // editor.ts amountControl: the flat part, the summary, and the parts that scale.
        const values = amountParts(own(node, name) ? node[name] : (ps.def ?? 0));
        const parts: Json[] = [];
        for (const p of AMOUNT_PARTS) {
          if (p.key === "flat") continue;
          const o = this.partDomain(p.key, p.ratio);
          const why = inert.get(`amount.${p.key}`) ?? "";
          parts.push({ part: p.key, label: p.ratio ? `+ ${p.label} ratio` : `+ ${p.label}`, value: values[p.key], min: o.min, max: o.max, step: stepFor(o), scale: SCALE[sliderScale(o)], percent: p.ratio, inert: why });
        }
        return { ...base, kind: "Amount", optional: false, set: true, ...this.numberFields({ min: 0, max: ps.max }, "", values.flat), amountSummary: amountSummary(values), parts };
      }
    }
  }

  /** editor.ts acceptedBlocks as the add control and the type select show them. */
  private choiceOf(b: BlockSpec): Json {
    return { block: b.id, label: blockName(b.id, this.blocks), category: categoryName(b.category), summary: plainText(b.summary, b.id, this.blocks), partial: b.status === "partial" };
  }

  /** editor.ts nodeCard with controls and slotSection: one card, then the cards below it, in display order. */
  private nodeCard(out: Card[], value: unknown, path: string, depth: number, place: Place | null): void {
    const card: Card = { path, depth, title: "", category: "", partial: false, partialTip: "", summary: "", cost: "", cheaper: false, dearest: false, errors: [], params: [], slots: [], changeTo: [], inList: false, canMoveUp: false, canMoveDown: false, canRemove: false, removeTip: "", unknown: "" };
    out.push(card);
    const spec = isNode(value) ? this.blocks[value.block] : undefined;
    // controls: change type, move up and down, remove. Not for the root, and absent while read-only.
    if (!this.readOnly && place) {
      if (spec) {
        const same = blocksOfCategory(spec.category, this.blocks);
        if (same.length > 1) card.changeTo = same.filter((b) => b.id !== spec.id).map((b) => this.choiceOf(b));
      }
      if (place.index !== null) {
        card.inList = true;
        card.canMoveUp = place.index !== 0;
        card.canMoveDown = place.index < place.count - 1;
      }
      const required = spec !== undefined && place.slotSpec.required === true && (!place.slotSpec.many || place.count <= 1);
      card.canRemove = !required;
      if (required) card.removeTip = place.slotSpec.many ? "This list needs at least one entry; change its type instead" : "Required; change its type instead";
    }
    if (!isNode(value) || !spec) {
      card.title = isNode(value) ? "Unknown block" : "Not a block";
      let text = "This entry is not a block. Remove it.";
      if (isNode(value)) {
        const id = value.block.length > 40 ? value.block.slice(0, 39) + "..." : value.block;
        text = place ? `"${id}" is not a block this server knows. Remove it.` : `"${id}" is not a block this server knows. Choose a kind above.`;
      } else if (!place) {
        text = "Choose a kind above to start.";
      }
      card.unknown = text;
      return;
    }
    const name = blockName(spec.id, this.blocks);
    card.title = place ? name : `Activation: ${name}`;
    card.category = categoryName(spec.category);
    if (spec.status === "partial") {
      card.partial = true;
      card.partialTip = spec.note ? plainText(spec.note, spec.id, this.blocks) : "Not finished: parts of it do not work yet.";
    }
    card.summary = plainText(spec.summary, spec.id, this.blocks);
    // Settings that do nothing in this combination are folded away, each with the reason; the fold is as the card
    // was last laid out (editor.ts `inertShown`).
    let inert = this.inertShown.get(path);
    if (!inert) {
      inert = inertParams(this.def, path, this.blocks);
      this.inertShown.set(path, inert);
    }
    const shownInert = inert;
    const params = Object.keys(spec.params);
    for (const p of params.filter((x) => !shownInert.has(x))) card.params.push(this.paramOf(value, spec, p, shownInert));
    for (const p of params.filter((x) => shownInert.has(x))) card.params.push(this.paramOf(value, spec, p, shownInert));
    for (const slot of orderedSlots(spec)) {
      const ss = spec.slots[slot];
      const kid = own(value, slot) ? value[slot] : undefined;
      const empty = kid === undefined || (Array.isArray(kid) && kid.length === 0);
      // While read-only an empty slot is not shown.
      if (this.readOnly && empty) continue;
      const title = slotTitle(spec.id, slot);
      const sec: Slot = {
        slot,
        title,
        doc: slotDoc(ss.doc, this.blocks),
        required: ss.required === true && empty,
        children: [] as string[],
        accepts: [] as Json[],
        addLabel: "",
        addTip: `Add to "${title}"`,
        // A filled single slot whose block has the slot's name needs no heading of its own.
        plain: !ss.many && isNode(kid) && blockName(kid.block, this.blocks) === title,
        error: "",
        broken: "",
      };
      card.slots.push(sec);
      const children = sec.children as string[];
      let addable = false;
      if (ss.many) {
        if (kid !== undefined && !Array.isArray(kid)) {
          sec.broken = "This should be a list of blocks.";
          continue;
        }
        const list = (kid ?? []) as unknown[];
        for (let n = 0; n < list.length; n++) {
          const at = childPath(path, slot, n);
          children.push(at);
          this.nodeCard(out, list[n], at, depth + 1, { slotSpec: ss, index: n, count: list.length });
        }
        addable = !this.readOnly;
      } else if (kid !== undefined) {
        const at = childPath(path, slot, null);
        children.push(at);
        this.nodeCard(out, kid, at, depth + 1, { slotSpec: ss, index: null, count: 1 });
      } else {
        addable = !this.readOnly;
      }
      if (addable) {
        // addControl: one block that fits is added by the button itself, several open the menu.
        const options = acceptedBlocks(ss, this.blocks);
        sec.accepts = options.map((b) => this.choiceOf(b));
        if (options.length > 0) sec.addLabel = options.length === 1 ? `+ Add ${lowerFirst(blockName(options[0].id, this.blocks))}` : "+ Add";
      }
    }
  }

  /** editor.ts applyCosts: what each card adds to the price, and which is the dearest. */
  private applyCosts(cards: Card[]): void {
    let best: Card | null = null;
    let bestValue = 0;
    let positive = 0;
    for (const card of cards) {
      const v = this.costs.get(card.path);
      if (v === undefined || !Number.isFinite(v)) continue;
      card.cost = credits(v);
      card.cheaper = v < 0;
      if (v > 0) positive++;
      if (v > bestValue) {
        bestValue = v;
        best = card;
      }
    }
    if (best && positive > 1) best.dearest = true;
  }

  /** editor.ts applyErrors: every message at the card and the field it names, the rest in the header or loose. */
  private applyErrors(cards: Card[]): { problems: string; loose: string[]; header: string[]; nameError: string; procError: string } {
    const out = { problems: "", loose: [] as string[], header: [] as string[], nameError: "", procError: "" };
    if (this.errors.length === 0) return out;
    const placed = placeErrors(this.def, this.errors, this.blocks);
    out.loose = placed.top.slice();
    let shown = 0;
    for (const p of placed.nodes) {
      const card = cards.find((c) => c.path === p.path);
      if (!card) {
        out.loose.push(p.text);
        continue;
      }
      card.errors.push(p.text);
      if (p.field) {
        const param = card.params.find((x) => x.param === p.field);
        if (param) param.error = true;
        const slot = card.slots.find((x) => x.slot === p.field);
        if (slot) slot.error = slot.error ? `${slot.error} ${p.text}` : p.text;
      }
      shown++;
    }
    for (const h of placed.header) {
      out.header.push(h.text);
      if (h.field === "name") out.nameError = out.nameError ? `${out.nameError} ${h.text}` : h.text;
      if (h.field === "proc") out.procError = out.procError ? `${out.procError} ${h.text}` : h.text;
      shown++;
    }
    if (shown > 0) out.problems = shown === 1 ? "1 problem is marked in red below. " : `${shown} problems are marked in red below. `;
    return out;
  }

  /** The part `editor` (view/editor.h Editor): the list, and the Program being edited as cards in display order. */
  frame(now: number): { editor: Json } {
    if (!this.open) return { editor: { view: "Sheet", programs: [], canAdd: false, draft: null } };
    const view = this.view;
    const error = this.rowError;
    if (!this.editing) {
      // advancedEditor.ts update: the Remove button of every row.
      const programs = this.removals.map((row) => {
        const price = this.quote(row.build, row.estimate);
        const lock = this.locks[row.id] ? `Locked for ${this.locks[row.id]}s after use` : view ? purchaseLock(view.self, price, this.busy) : null;
        return { id: row.id, name: row.name, icon: row.icon, remove: lock ?? (price ? `Remove · ${price} CR` : "Remove"), removable: !lock, error: error?.rowKey === `editor-remove:${row.id}` ? error.text : "" };
      });
      // The browser's "New Program" button is never disabled.
      return { editor: { view: "EditorList", programs, canAdd: true, draft: null } };
    }
    this.flush();
    // editor.ts changed, the timer: a card whose settings went in or out of effect is laid out again.
    const timer = this.inertTimer;
    if (timer && now >= timer.at) {
      this.inertTimer = null;
      const shownNow = this.inertShown.get(timer.path);
      const keys = [...inertParams(this.def, timer.path, this.blocks).keys()].join(",");
      if (shownNow && [...shownNow.keys()].join(",") !== keys) this.render(true, timer.key, now);
    }
    if (this.notice !== "" && now - this.noticeAt >= NOTICE_MS) this.notice = "";
    let cards = this.cards;
    if (!cards) {
      cards = [];
      this.nodeCard(cards, this.def.root, "root", 0, null);
      this.applyCosts(cards);
      this.cards = cards;
    }
    // Errors are laid onto fresh copies of what they mark, so that the kept cards stay as they were made.
    const marked: Card[] = cards.map((c) => ({ ...c, errors: [], params: c.params.map((p) => ({ ...p })), slots: c.slots.map((s) => ({ ...s })) }));
    const placed = this.applyErrors(marked);
    // editor.ts buildHeader.
    const current = isNode(this.def.root) ? this.def.root.block : "";
    const kinds = blocksOfCategory("root", this.blocks).map((k) => ({ value: k.id, label: blockName(k.id, this.blocks), tip: plainText(k.summary, k.id, this.blocks), selected: k.id === current, enabled: true }));
    const procInert = !hasDirectHits(this.def);
    const proc = typeof this.def.proc === "number" ? this.def.proc : clampNumber(PROC_DOMAIN, 0);
    // advancedEditor.ts update: the install button.
    let install = "Install";
    let installable = false;
    if (this.target && view) {
      const price = this.quote(this.target, this.estimate);
      const seconds = Math.max(0, ...this.restricted.map((id) => this.locks[id] ?? 0));
      const lock = seconds ? `Locked for ${seconds}s after use` : purchaseLock(view.self, price, this.busy);
      installable = !(!!lock || this.estimate < 0 || this.unchanged);
      install = this.unchanged ? "Installed" : this.estimate < 0 ? "Check marked blocks" : (lock ?? `Install · ${price} CR`);
    }
    const draft: Json = {
      id: this.openId,
      name: typeof this.def.name === "string" ? this.def.name : "",
      kinds,
      proc,
      procStep: stepFor(PROC_DOMAIN),
      procInert,
      procHint: procInert ? `Not in effect: this Program deals no direct hits (damage over time is not a hit). ${PROC_HINT}` : PROC_HINT,
      nameError: placed.nameError,
      procError: placed.procError,
      headerErrors: placed.header,
      canUndo: !this.readOnly && this.history.canUndo,
      canRedo: !this.readOnly && this.history.canRedo,
      notice: this.notice,
      noticeAt: this.noticeAt,
      problems: placed.problems,
      looseErrors: placed.loose,
      cards: marked,
      install,
      installable,
      installError: error?.rowKey === `editor-install:${this.openId}` ? error.text : "",
      flashPath: this.flashPath,
      flashNew: this.flashNew,
      flashAt: this.flashAt,
      readOnly: this.readOnly,
      focusPath: this.focusPath,
      focusField: this.focusField,
      focusAt: this.focusAt,
    };
    return { editor: { view: "EditorProgram", programs: [], canAdd: true, draft } };
  }
}
