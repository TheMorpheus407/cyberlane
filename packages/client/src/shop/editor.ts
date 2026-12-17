// No-code editor for one Program: a form over the block tree, generated from the block specs so that it covers
// every block without code per block. The shop hosts it: it validates what onChange hands over with
// compileProgram, prices it, and calls showErrors and showCosts back.
//
// Every name and number goes into the DOM through textContent or value, never as markup: definitions can come from
// other players. Values are edited in place, so typing and dragging never re-render; the tree is rebuilt only on
// structural changes (add, remove, change type, move). The logic without DOM lives in editorModel.ts.
import "./editor.css";
import type { BlockSpec, ParamSpec, ProgramDef, SlotSpec } from "@cyberlane/sim";
import type { NumberDomain, PlainNode, TypeChange } from "./editorModel.ts";
import {
  AMOUNT_PARTS,
  acceptedBlocks,
  addChild,
  amountCap,
  amountParts,
  amountSummary,
  amountValue,
  blockName,
  blocksOfCategory,
  categoryName,
  changeType,
  changeTypeAt,
  childPath,
  clampNumber,
  clone,
  createNode,
  EditHistory,
  fromSlider,
  hasDirectHits,
  inertParams,
  isNode,
  isObject,
  moveAt,
  orderedSlots,
  paramLabel,
  placeContext,
  placeErrors,
  plainText,
  readout,
  removeAt,
  shownDefault,
  sliderMax,
  sliderScale,
  slotDoc,
  slotTitle,
  stepFor,
  tidy,
  toSlider,
  valueLabel,
} from "./editorModel.ts";

export interface EditorHost {
  /** After every edit: the current definition as a fresh plain JSON object (deep copy). */
  onChange(def: ProgramDef): void;
}

const NAME_MAX = 24;
const PROC_HINT = "How strongly this Program's hits trigger your on-hit Daemons: 1 counts like a basic attack, 0.5 every second hit, 0 never.";

import { el, button } from "./elements.ts";

function flash(e: HTMLElement): void {
  e.classList.remove("ed-flash");
  void e.offsetWidth;
  e.classList.add("ed-flash");
}

function credits(v: number): string {
  const r = Math.round(v);
  return `${r < 0 ? "-" : "+"}${Math.abs(r).toLocaleString("en-US")} CR`;
}

function own(o: Record<string, unknown>, key: string): boolean {
  return Object.prototype.hasOwnProperty.call(o, key);
}

function lowerFirst(s: string): string {
  return s.charAt(0).toLowerCase() + s.slice(1);
}

function plural(n: number, one: string): string {
  return n === 1 ? `1 ${one}` : `${n} ${one}s`;
}

/** A field that takes letters as text (the name, a stack name): undo and redo keys are left to it. */
function typingText(t: EventTarget | null): boolean {
  if (!(t instanceof HTMLElement)) return false;
  if (t.isContentEditable || t.tagName === "TEXTAREA") return true;
  return t.tagName === "INPUT" && (t as HTMLInputElement).type === "text";
}

/** What the editor keeps of one rendered card, by path. */
interface CardRefs {
  card: HTMLElement;
  errors: HTMLElement;
  cost: HTMLElement;
  costValue: HTMLElement;
  costTag: HTMLElement;
  /** Parameter rows and slot sections by name, for marking the field a message is about. */
  fields: Map<string, HTMLElement>;
}

/** Where a card sits in its parent. */
interface Place {
  parentPath: string;
  slot: string;
  slotSpec: SlotSpec;
  index: number | null;
  count: number;
}

interface NumAccess {
  get(): number | undefined;
  set(v: number | undefined): void;
}

interface NumberOptions extends NumberDomain {
  unit: string;
  /** Shown while the definition has no value (the compiler's default or a starting value). */
  fallback: number;
  /** With an on/off switch; off leaves the value out of the definition. */
  optional: boolean;
  /** Focus key, to give the focus back after a re-render. */
  fk: string;
  label: string;
}

export class ProgramEditor {
  private readonly blocks: Record<string, BlockSpec>;
  private readonly host: EditorHost;
  private readonly root: HTMLElement;
  private readonly banner: HTMLElement;
  private readonly notice: HTMLElement;
  private readonly header: HTMLElement;
  private readonly tree: HTMLElement;
  private def: ProgramDef = { id: "program", root: null };
  private readOnly = false;
  private frame = 0;
  private noticeTimer = 0;
  private disposed = false;
  private readonly cards = new Map<string, CardRefs>();
  private readonly headerFields = new Map<string, HTMLElement>();
  private headerErrors: HTMLElement | null = null;
  private readonly focusables = new Map<string, HTMLElement>();
  private marked: HTMLElement[] = [];
  private errors: string[] = [];
  private costs = new Map<string, number>();
  private menu: HTMLElement | null = null;
  /** Undo and redo; the buttons in the header. */
  private readonly history: EditHistory;
  private undoBtn: HTMLButtonElement | null = null;
  private redoBtn: HTMLButtonElement | null = null;
  /** Parameters shown as without effect, per node path (to re-render a card when that changes). */
  private readonly inertShown = new Map<string, string>();
  private inertTimer = 0;

  private readonly onKey = (e: KeyboardEvent): void => {
    // Undo and redo on Z and Y while the editor has the focus (the game binds neither with Ctrl, and Ctrl and Alt
    // belong to the browser): the letter as labelled, so QWERTZ and QWERTY both press "Z" to undo. Not while
    // typing into a text field, where the letters are text.
    if (!this.menu && !e.ctrlKey && !e.altKey && !e.metaKey && !this.readOnly && !typingText(e.target)) {
      const k = e.key.toLowerCase();
      if (k === "z" || k === "y") {
        e.preventDefault();
        e.stopPropagation();
        if (!e.repeat) {
          if (k === "z") this.undo();
          else this.redo();
        }
        return;
      }
    }
    const menu = this.menu;
    if (!menu) return;
    if (e.key === "Escape") {
      e.preventDefault();
      e.stopPropagation();
      this.closeMenu(true);
    } else if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      const items = [...menu.querySelectorAll<HTMLButtonElement>(".ed-menu-item")];
      if (items.length === 0) return;
      e.preventDefault();
      const i = items.indexOf(document.activeElement as HTMLButtonElement);
      const next = e.key === "ArrowDown" ? (i + 1) % items.length : (i - 1 + items.length) % items.length;
      items[next].focus();
    }
  };

  private readonly onPointer = (e: PointerEvent): void => {
    const wrap = this.menu?.parentElement;
    if (wrap && e.target instanceof Node && !wrap.contains(e.target)) this.closeMenu(false);
  };

  constructor(parent: HTMLElement, blocks: Record<string, BlockSpec>, host: EditorHost) {
    this.blocks = blocks;
    this.host = host;
    this.root = el("div", "ed", parent);
    this.notice = el("div", "ed-notice ed-hide", this.root);
    this.notice.setAttribute("role", "status");
    this.notice.title = "Click to close";
    this.notice.addEventListener("click", () => this.notice.classList.add("ed-hide"));
    this.banner = el("div", "ed-banner ed-hide", this.root);
    this.banner.setAttribute("role", "alert");
    this.header = el("div", "ed-header", this.root);
    this.tree = el("div", "ed-tree", this.root);
    this.history = new EditHistory(this.def);
    // The editor takes the focus when clicked anywhere inside, so that Z and Y reach it.
    this.root.tabIndex = -1;
    this.root.addEventListener("pointerdown", (e) => {
      const t = e.target as HTMLElement | null;
      if (t && !t.closest("input, select, button, textarea, a, [tabindex]:not(.ed)")) this.root.focus({ preventScroll: true });
    });
    this.root.addEventListener("keydown", this.onKey);
    document.addEventListener("pointerdown", this.onPointer, true);
    this.render(false);
  }

  /** Starts editing a deep copy of `def`. Does not call onChange. Undo starts over. */
  load(def: ProgramDef): void {
    this.cancelFrame();
    clearTimeout(this.noticeTimer);
    this.notice.classList.add("ed-hide");
    this.def = isObject(def) ? clone(def) : { id: "program", root: null };
    this.history.reset(this.def);
    this.render(false);
  }

  /** Steps back through the edits (the Undo button, or Z while the editor has the focus). */
  undo(): void {
    this.restore(this.history.undo(), "Undone");
  }

  redo(): void {
    this.restore(this.history.redo(), "Redone");
  }

  get canUndo(): boolean {
    return this.history.canUndo;
  }

  get canRedo(): boolean {
    return this.history.canRedo;
  }

  private restore(def: ProgramDef | null, what: string): void {
    if (!def || this.readOnly) return;
    this.def = def;
    const focusRoot = this.root.contains(document.activeElement);
    this.render(false);
    if (focusRoot && !this.root.contains(document.activeElement)) this.root.focus({ preventScroll: true });
    this.showNotice(`${what}.`);
    this.changed(null, false);
  }

  private paintHistory(): void {
    if (this.undoBtn) this.undoBtn.disabled = this.readOnly || !this.history.canUndo;
    if (this.redoBtn) this.redoBtn.disabled = this.readOnly || !this.history.canRedo;
  }

  /** The current definition (deep copy). */
  get value(): ProgramDef {
    return clone(this.def);
  }

  /** Messages from compileProgram (or checkBuild): each is shown at the node its path names, the rest at the top. */
  showErrors(errors: string[]): void {
    this.errors = errors.filter((e) => typeof e === "string");
    this.applyErrors();
  }

  /** Credits per node path; a node shows what it adds to the price. Paths not given show nothing. */
  showCosts(costs: Map<string, number>): void {
    this.costs = new Map(costs);
    this.applyCosts();
  }

  /** Read-only mode for viewing a Program from the catalog or another player's build. */
  setReadOnly(on: boolean): void {
    if (this.readOnly === on) return;
    this.readOnly = on;
    this.render(true);
  }

  dispose(): void {
    if (this.disposed) return;
    this.disposed = true;
    this.cancelFrame();
    clearTimeout(this.noticeTimer);
    document.removeEventListener("pointerdown", this.onPointer, true);
    this.root.removeEventListener("keydown", this.onKey);
    this.root.remove();
    this.cards.clear();
    this.focusables.clear();
  }

  // ---- change notification --------------------------------------------------------------------------------------

  /**
   * After every edit. `key` names the field (edits of one field in quick succession are one undo step; null for
   * structural edits); `record` false for undo and redo themselves. At most one onChange per animation frame:
   * sliders stay live without flooding the host.
   */
  private changed(key: string | null = null, record = true): void {
    if (this.disposed) return;
    if (record) this.history.record(this.def, key, performance.now());
    this.paintHistory();
    // A parameter edit can switch others on or off (a share that is now set, a timer that now repeats): the card is
    // laid out again shortly after the edit, not in the middle of a slider drag.
    if (key !== null && key.includes("|p:")) {
      const path = key.slice(0, key.indexOf("|p:"));
      clearTimeout(this.inertTimer);
      this.inertTimer = window.setTimeout(() => {
        if (this.disposed) return;
        const now = [...inertParams(this.def, path, this.blocks).keys()].join(",");
        if (this.inertShown.has(path) && this.inertShown.get(path) !== now) this.render(true, key);
      }, 350);
    }
    if (this.frame !== 0) return;
    this.frame = requestAnimationFrame(() => {
      this.frame = 0;
      if (!this.disposed) this.host.onChange(this.value);
    });
  }

  private cancelFrame(): void {
    if (this.frame !== 0) cancelAnimationFrame(this.frame);
    this.frame = 0;
  }

  private structural(focusKey?: string, notice?: string | null): void {
    this.render(false, focusKey);
    if (notice) this.showNotice(notice);
    this.changed();
  }

  private showNotice(text: string): void {
    this.notice.textContent = text;
    this.notice.classList.remove("ed-hide");
    clearTimeout(this.noticeTimer);
    this.noticeTimer = window.setTimeout(() => this.notice.classList.add("ed-hide"), 7000);
  }

  // ---- rendering ------------------------------------------------------------------------------------------------

  /**
   * Rebuilds header and tree. Errors and costs stay only if the structure is unchanged (`keepMarks`); after a
   * structural edit their paths may name other nodes, and the host sends new ones after onChange.
   */
  private render(keepMarks: boolean, focusKey?: string): void {
    const scroll = this.root.scrollTop;
    this.menu = null;
    this.cards.clear();
    this.focusables.clear();
    this.headerFields.clear();
    this.marked = [];
    this.root.classList.toggle("ed-ro", this.readOnly);
    this.buildHeader();
    this.tree.replaceChildren(this.nodeCard(this.def.root, "root", null));
    if (!keepMarks) {
      this.errors = [];
      this.costs = new Map();
    }
    this.applyErrors();
    this.applyCosts();
    this.root.scrollTop = scroll;
    if (focusKey) {
      const f = this.focusables.get(focusKey);
      if (f && !(f as HTMLButtonElement).disabled) f.focus({ preventScroll: true });
    }
  }

  private buildHeader(): void {
    const h = this.header;
    h.replaceChildren();
    const row = el("div", "ed-head-row", h);

    const nameBox = el("label", "ed-head-field ed-head-name", row);
    el("span", "ed-head-label", nameBox, "Name");
    const name = el("input", "ed-name", nameBox);
    name.type = "text";
    name.maxLength = NAME_MAX;
    name.placeholder = "Name your Program";
    name.spellcheck = false;
    name.autocomplete = "off";
    name.value = typeof this.def.name === "string" ? this.def.name : "";
    name.disabled = this.readOnly;
    name.addEventListener("input", () => {
      const v = name.value.replace(/[\u0000-\u001f]/g, "").slice(0, NAME_MAX);
      if (v !== name.value) {
        name.value = v;
        flash(name);
      }
      if (v.length > 0) this.def.name = v;
      else delete this.def.name;
      this.changed("header|name");
    });
    this.headerFields.set("name", nameBox);
    this.focusables.set("header|name", name);

    const kindBox = el("label", "ed-head-field ed-head-kind", row);
    el("span", "ed-head-label", kindBox, "Kind");
    const kind = el("select", "ed-kind", kindBox);
    const current = isNode(this.def.root) ? this.def.root.block : "";
    const kinds = blocksOfCategory("root", this.blocks);
    const known = kinds.some((k) => k.id === current);
    if (!known) {
      const o = el("option", undefined, kind, "Choose a kind");
      o.value = "";
      o.disabled = true;
    }
    for (const k of kinds) {
      const o = el("option", undefined, kind, blockName(k.id, this.blocks));
      o.value = k.id;
      o.title = plainText(k.summary, k.id, this.blocks);
    }
    kind.value = known ? current : "";
    kind.title =
      "Active: you cast it. Passive: always on or fired by a trigger. Channel: you stand still while it runs. Toggle: on until you switch it off.";
    kind.disabled = this.readOnly;
    kind.addEventListener("change", () => this.changeKind(kind.value));
    this.focusables.set("header|kind", kind);

    if (!this.readOnly) {
      const hist = el("div", "ed-head-history", row);
      this.undoBtn = button("ed-hist-btn ed-undo", hist, "↶ Undo", "Undo the last change (Z while the editor has the focus)");
      this.redoBtn = button("ed-hist-btn ed-redo", hist, "Redo ↷", "Redo what was undone (Y while the editor has the focus)");
      this.undoBtn.addEventListener("click", () => this.undo());
      this.redoBtn.addEventListener("click", () => this.redo());
      this.focusables.set("header|undo", this.undoBtn);
      this.focusables.set("header|redo", this.redoBtn);
    } else {
      this.undoBtn = null;
      this.redoBtn = null;
    }
    this.paintHistory();

    const procRow = el("div", "ed-head-proc", h);
    // Without direct hits the proc coefficient has nothing to count.
    const procInert = !hasDirectHits(this.def);
    procRow.classList.toggle("ed-param-inert", procInert);
    const label = el("span", "ed-head-label", procRow, "On-hit strength (proc)");
    label.title = PROC_HINT;
    this.numberControl(
      procRow,
      { min: 0, max: 1, step: 0.05, unit: "", fallback: 0, optional: false, fk: "header|proc", label: "On-hit strength (proc)" },
      {
        get: () => (typeof this.def.proc === "number" ? this.def.proc : undefined),
        set: (v) => {
          if (v === undefined) delete this.def.proc;
          else this.def.proc = v;
        },
      },
    );
    el("div", "ed-hint ed-head-hint", h, procInert ? `Not in effect: this Program deals no direct hits (damage over time is not a hit). ${PROC_HINT}` : PROC_HINT);
    this.headerFields.set("proc", procRow);
    this.headerErrors = el("ul", "ed-errors ed-hide", h);
  }

  private nodeCard(value: unknown, path: string, place: Place | null): HTMLElement {
    const card = el("div", "ed-card");
    card.dataset.path = path;
    const head = el("div", "ed-card-head", card);
    const titles = el("div", "ed-card-titles", head);
    const cost = el("span", "ed-cost ed-hide");
    const refs: CardRefs = {
      card,
      errors: el("ul", "ed-errors ed-hide"),
      cost,
      costValue: el("span", "ed-cost-value", cost),
      costTag: el("span", "ed-cost-tag ed-hide", cost, "most expensive part"),
      fields: new Map(),
    };
    this.cards.set(path, refs);

    const spec = isNode(value) ? this.blocks[value.block] : undefined;
    if (!isNode(value) || !spec) {
      card.classList.add("ed-card-bad");
      el("span", "ed-card-title", titles, isNode(value) ? "Unknown block" : "Not a block");
      titles.appendChild(cost);
      this.controls(head, path, place, null);
      let text = "This entry is not a block. Remove it.";
      if (isNode(value)) {
        const id = value.block.length > 40 ? value.block.slice(0, 39) + "..." : value.block;
        text = place ? `"${id}" is not a block this server knows. Remove it.` : `"${id}" is not a block this server knows. Choose a kind above.`;
      } else if (!place) {
        text = "Choose a kind above to start.";
      }
      el("div", "ed-card-sub", card, text);
      card.appendChild(refs.errors);
      return card;
    }

    card.dataset.cat = spec.category;
    const name = blockName(spec.id, this.blocks);
    el("span", "ed-card-title", titles, place ? name : `Activation: ${name}`);
    if (spec.status === "partial") {
      const p = el("span", "ed-partial", titles, "partial");
      p.title = spec.note ? plainText(spec.note, spec.id, this.blocks) : "Not finished: parts of it do not work yet.";
    }
    if (place) el("span", "ed-cat", titles, categoryName(spec.category));
    titles.appendChild(cost);
    this.controls(head, path, place, spec);
    el("div", "ed-card-sub", card, plainText(spec.summary, spec.id, this.blocks));
    card.appendChild(refs.errors);

    const params = Object.keys(spec.params);
    // Parameters that do nothing in this combination are folded away, each with the reason.
    const inert = inertParams(this.def, path, this.blocks);
    this.inertShown.set(path, [...inert.keys()].join(","));
    if (params.length > 0) {
      const grid = el("div", "ed-params", card);
      const live = params.filter((p) => !inert.has(p));
      const dead = params.filter((p) => inert.has(p));
      let deadGrid: HTMLElement | null = null;
      if (dead.length > 0) {
        const box = el("details", "ed-inert", card);
        box.dataset.count = String(dead.length);
        el("summary", "ed-inert-sum", box, `Not in effect here (${dead.length})`).title = "Settings that do nothing in this combination; open to see why";
        deadGrid = el("div", "ed-params", box);
      }
      const hint = el("div", "ed-hint ed-param-hint", card);
      for (const p of live) refs.fields.set(p, this.paramRow(grid, hint, value, spec, p, path, inert));
      for (const p of dead) {
        const row = this.paramRow(deadGrid as HTMLElement, hint, value, spec, p, path, inert);
        row.classList.add("ed-param-inert");
        el("div", "ed-inert-why", row, inert.get(p) as string);
        refs.fields.set(p, row);
      }
    }
    for (const slot of orderedSlots(spec)) {
      const sec = this.slotSection(card, value, path, spec, slot);
      if (sec) refs.fields.set(slot, sec);
    }
    return card;
  }

  /** Change type, move up and down, remove. Not for the root (its kind is chosen in the header). */
  private controls(head: HTMLElement, path: string, place: Place | null, spec: BlockSpec | null): void {
    if (this.readOnly || !place) return;
    const box = el("div", "ed-ctl", head);
    if (spec) {
      const same = blocksOfCategory(spec.category, this.blocks);
      if (same.length > 1) {
        const sel = el("select", "ed-type", box);
        sel.title = "Turn this block into another of the same kind; settings and contents with the same name are kept";
        sel.setAttribute("aria-label", "Change type");
        const first = el("option", undefined, sel, "Change type");
        first.value = "";
        first.disabled = true;
        for (const b of same) {
          if (b.id === spec.id) continue;
          const o = el("option", undefined, sel, blockName(b.id, this.blocks) + (b.status === "partial" ? " (partial)" : ""));
          o.value = b.id;
          o.title = plainText(b.summary, b.id, this.blocks);
        }
        sel.value = "";
        sel.addEventListener("change", () => {
          if (sel.value) this.changeTypeOf(path, spec.id, sel.value);
        });
        this.focusables.set(`${path}|type`, sel);
      }
    }
    if (place.index !== null) {
      const up = button("ed-icon", box, "↑", "Move up");
      up.disabled = place.index === 0;
      up.addEventListener("click", () => this.move(path, -1));
      const down = button("ed-icon", box, "↓", "Move down");
      down.disabled = place.index >= place.count - 1;
      down.addEventListener("click", () => this.move(path, 1));
      this.focusables.set(`${path}|up`, up);
      this.focusables.set(`${path}|down`, down);
    }
    const required = spec !== null && place.slotSpec.required === true && (!place.slotSpec.many || place.count <= 1);
    let title = "Remove";
    if (required) title = place.slotSpec.many ? "This list needs at least one entry; change its type instead" : "Required; change its type instead";
    const rm = button("ed-icon ed-remove", box, "✕", title);
    rm.setAttribute("aria-label", title);
    rm.disabled = required;
    rm.addEventListener("click", () => this.remove(path));
  }

  private slotSection(card: HTMLElement, node: PlainNode, path: string, spec: BlockSpec, slot: string): HTMLElement | null {
    const ss = spec.slots[slot];
    const value = own(node, slot) ? node[slot] : undefined;
    const empty = value === undefined || (Array.isArray(value) && value.length === 0);
    if (this.readOnly && empty) return null;
    const sec = el("div", "ed-slot", card);
    sec.dataset.slot = slot;
    sec.classList.toggle("ed-slot-empty", empty);
    const title = slotTitle(spec.id, slot);
    // A filled single slot whose block has the slot's name ("Charges" in "Charges") needs no heading of its own.
    if (!ss.many && isNode(value) && blockName(value.block, this.blocks) === title) sec.classList.add("ed-slot-plain");
    const head = el("div", "ed-slot-head", sec);
    el("span", "ed-slot-title", head, title);
    const doc = slotDoc(ss.doc, this.blocks);
    el("span", "ed-slot-doc", head, doc).title = doc;
    if (ss.required && empty) el("span", "ed-req", head, "required");
    const body = el("div", "ed-slot-body", sec);
    if (ss.many) {
      if (value !== undefined && !Array.isArray(value)) {
        const bad = el("div", "ed-card ed-card-bad", body);
        el("div", "ed-card-sub", bad, "This should be a list of blocks.");
        if (!this.readOnly) {
          const clear = button("ed-add-btn", bad, "Clear", "Remove what is there");
          clear.addEventListener("click", () => {
            delete node[slot];
            this.structural();
          });
        }
        return sec;
      }
      const list = (value ?? []) as unknown[];
      list.forEach((kid, i) => {
        body.appendChild(this.nodeCard(kid, childPath(path, slot, i), { parentPath: path, slot, slotSpec: ss, index: i, count: list.length }));
      });
      if (!this.readOnly) this.addControl(body, path, spec.id, slot, ss);
    } else if (value !== undefined) {
      body.appendChild(this.nodeCard(value, childPath(path, slot, null), { parentPath: path, slot, slotSpec: ss, index: null, count: 1 }));
    } else if (!this.readOnly) {
      this.addControl(body, path, spec.id, slot, ss);
    }
    return sec;
  }

  private addControl(parent: HTMLElement, path: string, blockId: string, slot: string, ss: SlotSpec): void {
    const options = acceptedBlocks(ss, this.blocks);
    if (options.length === 0) return;
    const wrap = el("div", "ed-add", parent);
    const single = options.length === 1;
    const title = slotTitle(blockId, slot);
    const btn = button("ed-add-btn", wrap, single ? `+ Add ${lowerFirst(blockName(options[0].id, this.blocks))}` : "+ Add", `Add to "${title}"`);
    if (!single) {
      btn.setAttribute("aria-haspopup", "menu");
      btn.setAttribute("aria-expanded", "false");
    }
    btn.addEventListener("click", () => {
      if (single) this.add(path, slot, options[0].id);
      else this.toggleMenu(wrap, btn, path, slot, ss, options);
    });
    this.focusables.set(`${childPath(path, slot, null)}|add`, btn);
  }

  private toggleMenu(wrap: HTMLElement, btn: HTMLButtonElement, path: string, slot: string, ss: SlotSpec, options: BlockSpec[]): void {
    const open = this.menu !== null && this.menu.parentElement === wrap;
    this.closeMenu(false);
    if (open) return;
    const menu = el("div", "ed-menu", wrap);
    menu.setAttribute("role", "menu");
    for (const c of ss.accepts) {
      const group = options.filter((b) => b.category === c);
      if (group.length === 0) continue;
      el("div", "ed-menu-cat", menu, categoryName(c));
      for (const b of group) {
        const item = button("ed-menu-item", menu, "");
        item.setAttribute("role", "menuitem");
        el("span", "ed-menu-name", item, blockName(b.id, this.blocks));
        if (b.status === "partial") el("span", "ed-partial", item, "partial");
        const summary = plainText(b.summary, b.id, this.blocks);
        el("span", "ed-menu-sum", item, summary);
        item.title = summary;
        item.addEventListener("click", () => this.add(path, slot, b.id));
      }
    }
    btn.setAttribute("aria-expanded", "true");
    this.menu = menu;
    menu.querySelector<HTMLButtonElement>(".ed-menu-item")?.focus({ preventScroll: true });
    menu.scrollIntoView({ block: "nearest" });
  }

  closeMenu(refocus = false): void {
    const menu = this.menu;
    if (!menu) return;
    this.menu = null;
    const btn = menu.parentElement?.querySelector<HTMLButtonElement>(".ed-add-btn") ?? null;
    menu.remove();
    btn?.setAttribute("aria-expanded", "false");
    if (refocus) btn?.focus();
  }

  // ---- structural edits -----------------------------------------------------------------------------------------

  private add(path: string, slot: string, id: string): void {
    // A new block starts with values that fit where it goes (damage below a zone is per pulse, editorModel.ts).
    const node = createNode(id, this.blocks, 0, placeContext(this.def, path, slot, this.blocks));
    const p = addChild(this.def, path, slot, node, this.blocks);
    this.structural();
    if (!p) return;
    const refs = this.cards.get(p);
    if (!refs) return;
    refs.card.scrollIntoView({ block: "nearest" });
    refs.card.classList.add("ed-new");
    refs.card.querySelector<HTMLElement>(".ed-params input:not([disabled]), .ed-params select:not([disabled])")?.focus({ preventScroll: true });
  }

  private remove(path: string): void {
    if (removeAt(this.def, path)) this.structural();
  }

  private move(path: string, delta: number): void {
    const p = moveAt(this.def, path, delta);
    if (!p) return;
    this.structural(`${p}|${delta < 0 ? "up" : "down"}`);
    if (document.activeElement === document.body || !this.root.contains(document.activeElement)) {
      this.focusables.get(`${p}|${delta < 0 ? "down" : "up"}`)?.focus({ preventScroll: true });
    }
    const refs = this.cards.get(p);
    if (refs) {
      refs.card.scrollIntoView({ block: "nearest" });
      flash(refs.card);
    }
  }

  private changeTypeOf(path: string, oldId: string, newId: string): void {
    const r = changeTypeAt(this.def, path, newId, this.blocks);
    if (!r) return;
    this.structural(`${path}|type`, this.describeChange(r, oldId, newId));
    const refs = this.cards.get(path);
    if (refs) flash(refs.card);
  }

  private changeKind(id: string): void {
    if (!this.blocks[id]) return;
    const oldId = isNode(this.def.root) ? this.def.root.block : "";
    const r = changeType(this.def.root, id, this.blocks);
    this.def.root = r.node;
    this.structural("header|kind", this.describeChange(r, oldId, id));
  }

  private describeChange(r: TypeChange, oldId: string, newId: string): string | null {
    const parts: string[] = [];
    for (const m of r.moved) parts.push(`moved ${plural(m.count, "block")} from "${slotTitle(oldId, m.from)}" to "${slotTitle(newId, m.to)}"`);
    if (r.dropped > 0) parts.push(`removed ${plural(r.dropped, "block")} that ${blockName(newId, this.blocks)} has no place for`);
    if (parts.length === 0) return null;
    const text = parts.join("; ");
    return text.charAt(0).toUpperCase() + text.slice(1) + ".";
  }

  // ---- parameters -----------------------------------------------------------------------------------------------

  private paramRow(grid: HTMLElement, hint: HTMLElement, node: PlainNode, spec: BlockSpec, name: string, path: string, inert: Map<string, string> = new Map()): HTMLElement {
    const ps: ParamSpec = spec.params[name];
    const row = el("div", ps.kind === "amount" ? "ed-param ed-param-amount" : "ed-param", grid);
    row.dataset.param = name;
    const label = paramLabel(spec.id, name);
    const doc = plainText(ps.doc, spec.id, this.blocks);
    el("span", "ed-label", row, label).title = doc;
    const ctl = el("div", "ed-param-ctl", row);
    const show = (): void => {
      hint.textContent = `${label}: ${doc}`;
    };
    row.addEventListener("mouseenter", show);
    row.addEventListener("focusin", show);
    const fk = `${path}|p:${name}`;
    switch (ps.kind) {
      case "number": {
        const fallback = shownDefault(spec.id, name, ps) as number;
        this.numberControl(
          ctl,
          { min: ps.min, max: ps.max, integer: ps.integer, unit: ps.unit, fallback, optional: ps.optional === true, fk, label },
          {
            get: () => (typeof node[name] === "number" ? (node[name] as number) : undefined),
            set: (v) => {
              if (v === undefined) delete node[name];
              else node[name] = v;
            },
          },
        );
        break;
      }
      case "enum": {
        const sel = el("select", "ed-select", ctl);
        sel.setAttribute("aria-label", label);
        const cur = node[name];
        const valid = typeof cur === "string" && ps.values.indexOf(cur) >= 0;
        if (!valid && (cur !== undefined || ps.def === undefined)) {
          const o = el("option", undefined, sel, cur === undefined ? "Choose..." : `${String(cur).slice(0, 30)} (not allowed)`);
          o.value = "";
          o.disabled = true;
        }
        for (const v of ps.values) {
          const o = el("option", undefined, sel, valueLabel(v, name));
          o.value = v;
        }
        sel.value = valid ? (cur as string) : cur === undefined && ps.def !== undefined ? ps.def : "";
        sel.disabled = this.readOnly || (ps.values.length < 2 && (valid || cur === undefined));
        sel.addEventListener("change", () => {
          if (ps.values.indexOf(sel.value) < 0) return;
          node[name] = sel.value;
          this.changed(fk);
        });
        this.focusables.set(fk, sel);
        break;
      }
      case "bool": {
        const box = el("label", "ed-check", ctl);
        const cb = el("input", undefined, box);
        cb.type = "checkbox";
        cb.setAttribute("aria-label", label);
        const text = el("span", undefined, box);
        cb.checked = typeof node[name] === "boolean" ? (node[name] as boolean) : ps.def;
        text.textContent = cb.checked ? "On" : "Off";
        cb.disabled = this.readOnly;
        cb.addEventListener("change", () => {
          node[name] = cb.checked;
          text.textContent = cb.checked ? "On" : "Off";
          this.changed(fk);
        });
        this.focusables.set(fk, cb);
        break;
      }
      case "key": {
        const input = el("input", "ed-key", ctl);
        input.type = "text";
        input.maxLength = 24;
        input.spellcheck = false;
        input.autocomplete = "off";
        input.placeholder = "lower_case_name";
        input.setAttribute("aria-label", label);
        input.value = typeof node[name] === "string" ? (node[name] as string) : (ps.def ?? "");
        input.disabled = this.readOnly;
        input.addEventListener("input", () => {
          const clean = input.value.toLowerCase().replace(/[^a-z0-9_]/g, "_").slice(0, 24);
          if (clean !== input.value) {
            const pos = input.selectionStart ?? clean.length;
            input.value = clean;
            input.setSelectionRange(pos, pos);
            flash(input);
          }
          if (clean.length > 0) node[name] = clean;
          else delete node[name];
          this.changed(fk);
        });
        this.focusables.set(fk, input);
        break;
      }
      case "set":
        this.setControl(ctl, node, name, ps, label, fk);
        break;
      case "amount":
        this.amountControl(ctl, node, name, ps, label, fk, inert);
        break;
    }
    return row;
  }

  private setControl(ctl: HTMLElement, node: PlainNode, name: string, ps: Extract<ParamSpec, { kind: "set" }>, label: string, fk: string): void {
    const box = el("div", "ed-chips", ctl);
    box.setAttribute("role", "group");
    box.setAttribute("aria-label", label);
    const current = (): string[] => {
      const v = node[name];
      if (Array.isArray(v)) return v.filter((x): x is string => typeof x === "string" && ps.values.indexOf(x) >= 0);
      return ps.def ? ps.def.slice() : [];
    };
    const chips: HTMLButtonElement[] = [];
    const paint = (): void => {
      const cur = current();
      chips.forEach((chip, i) => {
        const on = cur.indexOf(ps.values[i]) >= 0;
        chip.classList.toggle("ed-on", on);
        chip.setAttribute("aria-pressed", String(on));
      });
    };
    for (const v of ps.values) {
      const chip = button("ed-chip", box, valueLabel(v, name));
      chip.disabled = this.readOnly;
      chip.addEventListener("click", () => {
        const cur = current();
        const on = cur.indexOf(v) >= 0;
        if (on && cur.length <= 1) {
          // A set needs at least one entry.
          flash(chip);
          return;
        }
        node[name] = ps.values.filter((x) => (x === v ? !on : cur.indexOf(x) >= 0));
        paint();
        this.changed(fk);
      });
      chips.push(chip);
    }
    paint();
    if (chips.length > 0) this.focusables.set(fk, chips[0]);
  }

  private amountControl(
    ctl: HTMLElement,
    node: PlainNode,
    name: string,
    ps: Extract<ParamSpec, { kind: "amount" }>,
    label: string,
    fk: string,
    inert: Map<string, string>,
  ): void {
    const parts = amountParts(own(node, name) ? node[name] : (ps.def ?? 0));
    const flatRow = el("div", "ed-subparam ed-amount-flat", ctl);
    el("span", "ed-sublabel", flatRow, "Flat");
    const moreRow = el("div", "ed-amount-more-row", ctl);
    const more = button("ed-more", moreRow, "", "Parts that grow with your stats, your stacks or the distance a shot flew");
    const summary = el("span", "ed-amount-sum", moreRow, amountSummary(parts));
    const box = el("div", "ed-amount-more", ctl);
    const write = (): void => {
      node[name] = amountValue(parts);
      summary.textContent = amountSummary(parts);
    };
    this.numberControl(flatRow, { min: 0, max: ps.max, unit: "", fallback: 0, optional: false, fk, label }, {
      get: () => parts.flat,
      set: (v) => {
        parts.flat = v ?? 0;
        write();
      },
    });
    const scaled = AMOUNT_PARTS.some((p) => p.key !== "flat" && parts[p.key] !== 0);
    const setOpen = (open: boolean): void => {
      box.classList.toggle("ed-hide", !open);
      more.textContent = open ? "Scaling ▾" : "Scaling ▸";
      more.setAttribute("aria-expanded", String(open));
    };
    setOpen(scaled);
    more.addEventListener("click", () => setOpen(box.classList.contains("ed-hide")));
    // Parts that do nothing at this place (per metre outside a skillshot, per stack outside a stack's payout) are
    // folded away with the reason, unless they hold a value.
    let deadBox: HTMLElement | null = null;
    for (const p of AMOUNT_PARTS) {
      if (p.key === "flat") continue;
      const why = inert.get(`amount.${p.key}`);
      let parent: HTMLElement = box;
      if (why && parts[p.key] === 0) {
        if (!deadBox) {
          const d = el("details", "ed-inert ed-inert-sub", box);
          el("summary", "ed-inert-sum", d, "Not in effect here");
          deadBox = el("div", undefined, d);
        }
        parent = deadBox;
      }
      const r = el("div", why ? "ed-subparam ed-param-inert" : "ed-subparam", parent);
      el("span", "ed-sublabel", r, p.ratio ? `+ ${p.label} ratio` : `+ ${p.label}`);
      if (why) r.title = why;
      const cap = amountCap(p.key);
      const step = p.key === "maxIntegrity" ? 0.01 : p.ratio ? 0.05 : undefined;
      const opts: NumberOptions = { min: 0, max: cap, step, unit: p.ratio ? "share" : "", fallback: 0, optional: false, fk: `${fk}.${p.key}`, label: p.label };
      this.numberControl(r, opts, {
        get: () => parts[p.key],
        set: (v) => {
          parts[p.key] = v ?? 0;
          write();
        },
      });
      if (why) el("div", "ed-inert-why", r, why);
    }
  }

  /** Slider plus number field, both bound to the domain; out-of-domain input is clamped and the field flashes. */
  private numberControl(parent: HTMLElement, o: NumberOptions, acc: NumAccess): void {
    const box = el("div", "ed-numctl", parent);
    const scale = sliderScale(o);
    const step = stepFor(o);
    let toggle: HTMLInputElement | null = null;
    if (o.optional) {
      toggle = el("input", "ed-toggle", box);
      toggle.type = "checkbox";
      toggle.title = `Use "${o.label}"`;
      toggle.setAttribute("aria-label", `Use ${o.label}`);
    }
    // Sliders run over whole positions (one per step, or a log or square-root scale for wide ranges).
    const slider = el("input", "ed-slider", box);
    slider.type = "range";
    slider.setAttribute("aria-label", o.label);
    slider.min = "0";
    slider.max = String(sliderMax(o));
    slider.step = "1";
    const num = el("input", "ed-num", box);
    num.type = "number";
    num.min = String(o.min);
    num.max = String(o.max);
    num.step = scale === "lin" ? String(step) : "any";
    num.setAttribute("aria-label", o.label);
    const unit = el("span", "ed-unit", box);

    const initial = acc.get();
    let on = !o.optional || initial !== undefined;
    let shown = initial ?? clampNumber(o, o.fallback);
    const paint = (v: number, skip?: "num" | "slider"): void => {
      if (skip !== "num") num.value = String(tidy(v));
      if (skip !== "slider") slider.value = String(toSlider(o, v));
      unit.textContent = readout(v, o.unit);
    };
    const enable = (): void => {
      const off = this.readOnly || !on;
      slider.disabled = off;
      num.disabled = off;
      box.classList.toggle("ed-off", !on);
    };
    paint(shown);
    enable();

    if (toggle) {
      const t = toggle;
      t.checked = on;
      t.disabled = this.readOnly;
      t.addEventListener("change", () => {
        on = t.checked;
        acc.set(on ? shown : undefined);
        enable();
        this.changed(o.fk);
      });
    }
    slider.addEventListener("input", () => {
      const v = fromSlider(o, Number(slider.value));
      shown = v;
      acc.set(v);
      paint(v, "slider");
      num.classList.remove("ed-bad");
      this.changed(o.fk);
    });
    num.addEventListener("input", () => {
      const n = Number(num.value);
      const ok = num.value.trim() !== "" && Number.isFinite(n) && n >= o.min && n <= o.max && (!o.integer || Number.isInteger(n));
      // While typing, only legal values are taken; the field is clamped when it is left or Enter is pressed.
      num.classList.toggle("ed-bad", !ok);
      if (!ok) return;
      shown = n;
      acc.set(n);
      paint(n, "num");
      this.changed(o.fk);
    });
    num.addEventListener("change", () => {
      const n = Number(num.value);
      const valid = num.value.trim() !== "" && Number.isFinite(n);
      const v = valid ? clampNumber(o, n) : shown;
      if (!valid || v !== n) flash(num);
      num.classList.remove("ed-bad");
      shown = v;
      acc.set(v);
      paint(v);
      this.changed(o.fk);
    });
    this.focusables.set(o.fk, num);
  }

  // ---- errors and costs -----------------------------------------------------------------------------------------

  private mark(e: HTMLElement): void {
    e.classList.add("ed-error");
    this.marked.push(e);
  }

  private applyErrors(): void {
    for (const e of this.marked) e.classList.remove("ed-error");
    this.marked = [];
    for (const refs of this.cards.values()) {
      refs.errors.replaceChildren();
      refs.errors.classList.add("ed-hide");
    }
    if (this.headerErrors) {
      this.headerErrors.replaceChildren();
      this.headerErrors.classList.add("ed-hide");
    }
    this.banner.replaceChildren();
    this.banner.classList.add("ed-hide");
    if (this.errors.length === 0) return;

    const placed = placeErrors(this.def, this.errors, this.blocks);
    const top = placed.top.slice();
    let first: HTMLElement | null = null;
    let shown = 0;
    for (const p of placed.nodes) {
      const refs = this.cards.get(p.path);
      if (!refs) {
        top.push(p.text);
        continue;
      }
      el("li", undefined, refs.errors, p.text);
      refs.errors.classList.remove("ed-hide");
      this.mark(refs.card);
      const field = p.field ? refs.fields.get(p.field) : undefined;
      if (field) this.mark(field);
      first ??= refs.card;
      shown++;
    }
    for (const h of placed.header) {
      if (this.headerErrors) {
        el("li", undefined, this.headerErrors, h.text);
        this.headerErrors.classList.remove("ed-hide");
      }
      const field = this.headerFields.get(h.field);
      if (field) this.mark(field);
      first ??= this.header;
      shown++;
    }

    this.banner.classList.remove("ed-hide");
    el("div", "ed-banner-head", this.banner, "This Program cannot be bought yet");
    if (shown > 0) {
      const text = shown === 1 ? "1 problem is marked in red below. " : `${shown} problems are marked in red below. `;
      const line = el("div", "ed-banner-line", this.banner, text);
      const target = first;
      const go = button("ed-link", line, "Show", "Scroll to the first problem");
      go.addEventListener("click", () => {
        if (!target) return;
        target.scrollIntoView({ block: "center" });
        flash(target);
      });
    }
    if (top.length > 0) {
      const ul = el("ul", "ed-banner-list", this.banner);
      for (const t of top) el("li", undefined, ul, t);
    }
  }

  private applyCosts(): void {
    let best: CardRefs | null = null;
    let bestValue = 0;
    let positive = 0;
    for (const [path, refs] of this.cards) {
      const v = this.costs.get(path);
      refs.costTag.classList.add("ed-hide");
      refs.cost.classList.remove("ed-cost-top", "ed-cost-neg");
      if (v === undefined || !Number.isFinite(v)) {
        refs.cost.classList.add("ed-hide");
        refs.cost.title = "";
        continue;
      }
      refs.cost.classList.remove("ed-hide");
      refs.costValue.textContent = credits(v);
      refs.cost.classList.toggle("ed-cost-neg", v < 0);
      refs.cost.title = v < 0 ? "Makes the Program cheaper by this much" : "What this part adds to the price";
      if (v > 0) positive++;
      if (v > bestValue) {
        bestValue = v;
        best = refs;
      }
    }
    if (best && positive > 1) {
      best.cost.classList.add("ed-cost-top");
      best.costTag.classList.remove("ed-hide");
      best.cost.title = "The most expensive part of this Program";
    }
  }
}
