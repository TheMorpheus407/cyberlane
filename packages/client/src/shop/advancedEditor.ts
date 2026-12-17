import type { BuildRequest, PlayerView, ProgramDef } from "@cyberlane/protocol";
import { BLOCKS, type Preview } from "@cyberlane/sim";
import { ProgramEditor } from "./editor.ts";
import { button, el } from "./elements.ts";
import { clone } from "./editorModel.ts";
import { freeId, starterProgram } from "./programIds.ts";
import type { RowError } from "./purchase.ts";
import { restrictedEdits } from "./sellLock.ts";
import { purchaseLock } from "./characterModel.ts";
import { iconElement, type ProgramVisuals } from "../programs/visuals.ts";

export class AdvancedEditor {
  private readonly root: HTMLElement;
  private readonly preview: Preview;
  private readonly visuals: ProgramVisuals;
  private readonly reserved: string[];
  private readonly buy: (build: BuildRequest, name: string, price: number, rowKey: string) => void;
  private editor: ProgramEditor | null = null;
  private sketch: ProgramDef | null = null;
  private revision = -1;
  private view: PlayerView | null = null;
  private install: HTMLButtonElement | null = null;
  private target: BuildRequest | null = null;
  private estimate = -1;
  private unchanged = false;
  private installError: HTMLElement | null = null;
  private restricted: string[] = [];
  private locks: Record<string, number> = {};
  private removals: { id: string; control: HTMLButtonElement; error: HTMLElement; build: BuildRequest; estimate: number }[] = [];

  constructor(root: HTMLElement, preview: Preview, visuals: ProgramVisuals, reserved: string[], buy: AdvancedEditor["buy"]) {
    this.root = root;
    this.preview = preview;
    this.visuals = visuals;
    this.reserved = reserved;
    this.buy = buy;
  }

  update(view: PlayerView, busy: boolean, serverPrice: (b: BuildRequest, estimate: number) => number, locks: Record<string, number>, error: RowError | null): void {
    this.locks = locks;
    this.view = view;
    if (this.revision !== view.self.revision) {
      this.revision = view.self.revision;
      this.list();
    }
    this.editor?.setReadOnly(busy);
    for (const row of this.removals) {
      const price = serverPrice(row.build, row.estimate);
      const lock = locks[row.id] ? `Locked for ${locks[row.id]}s after use` : purchaseLock(view.self, price, busy);
      this.showError(row.error, error, `editor-remove:${row.id}`);
      row.control.disabled = !!lock;
      row.control.textContent = lock ?? (price ? `Remove · ${price} CR` : "Remove");
    }
    if (!this.target || !this.install) return;
    const price = serverPrice(this.target, this.estimate);
    const seconds = Math.max(0, ...this.restricted.map(id => locks[id] ?? 0));
    const lock = seconds ? `Locked for ${seconds}s after use` : purchaseLock(view.self, price, busy);
    if (this.installError && this.sketch) this.showError(this.installError, error, `editor-install:${this.sketch.id}`);
    this.install.disabled = !!lock || this.estimate < 0 || this.unchanged;
    this.install.textContent = this.unchanged ? "Installed" : this.estimate < 0 ? "Check marked blocks" : lock ?? `Install · ${price} CR`;
  }

  private showError(node: HTMLElement, error: RowError | null, key: string): void {
    const message = error?.rowKey === key ? error.text : "";
    if (node.textContent !== message) node.textContent = message;
    node.hidden = !message;
  }

  private list(): void {
    this.editor?.dispose();
    this.editor = null;
    this.sketch = null;
    this.install = null;
    this.installError = null;
    this.target = null;
    this.removals = [];
    this.root.replaceChildren();
    const bar = el("div", "editor-toolbar", this.root);
    el("h2", "", bar, "Advanced editor");
    const programs = this.view?.self.build.programs ?? [];
    const fresh = (base: string) => freeId(base, programs.map(p => p.id), this.reserved);
    const create = button("shop-new", bar, "New Program");
    create.onclick = () => this.edit(starterProgram(fresh("custom")));
    create.focus({ preventScroll: true });
    for (const def of programs) {
      const row = el("div", "editor-program", this.root);
      row.append(iconElement(this.visuals.of(def)));
      el("strong", "", row, def.name ?? def.id);
      button("", row, "Edit").onclick = () => this.edit(def);
      button("", row, "Duplicate").onclick = () => this.edit({ ...def, id: fresh(def.id), name: ((def.name ?? def.id) + " copy").slice(0, 24) });
      const owned = this.view?.self.build;
      if (!owned) continue;
      const build = { ...owned, programs: owned.programs.filter(p => p.id !== def.id) };
      const estimate = Math.max(0, this.preview.price(build) - this.preview.price(owned));
      const control = button("", row, "Remove");
      const error = el("span", "row-error", row);
      error.setAttribute("role", "alert");
      error.hidden = true;
      this.removals.push({ id: def.id, control, error, build, estimate });
      control.onclick = () => {
        if (!this.locks[def.id]) this.buy(build, "Remove " + (def.name ?? def.id), estimate, `editor-remove:${def.id}`);
      };
    }
  }

  private edit(def: ProgramDef): void {
    this.root.replaceChildren();
    this.removals = [];
    this.sketch = clone(def);
    const bar = el("div", "editor-toolbar", this.root);
    const back = button("shop-back", bar, "‹ Programs");
    back.onclick = () => this.list();
    back.focus({ preventScroll: true });
    this.install = button("shop-buy", bar, "Install");
    this.installError = el("span", "row-error", bar);
    this.installError.setAttribute("role", "alert");
    this.installError.hidden = true;
    this.install.onclick = () => {
      if (this.target && this.sketch && !this.restricted.some(id => this.locks[id])) this.buy(this.target, this.sketch.name ?? def.id, this.estimate, `editor-install:${def.id}`);
    };
    const host = el("div", "shop-editor", this.root);
    this.editor = new ProgramEditor(host, BLOCKS, { onChange: next => { this.sketch = { ...next, id: def.id }; this.check(); } });
    this.editor.load(def);
    this.check();
  }

  closeMenu(): void {
    this.editor?.closeMenu();
  }

  /** Jump straight into editing one equipped Program from the character sheet. */
  openProgram(def: ProgramDef): void {
    this.edit(def);
  }

  private check(): void {
    if (!this.view || !this.sketch || !this.editor) return;
    const build = this.view.self.build;
    const def = this.sketch;
    const found = build.programs.some(p => p.id === def.id);
    this.target = { augments: build.augments, programs: found ? build.programs.map(p => p.id === def.id ? def : p) : [...build.programs, def] };
    this.unchanged = JSON.stringify(build.programs) === JSON.stringify(this.target.programs);
    const check = this.preview.explain(this.target);
    this.estimate = "errors" in check ? -1 : Math.max(0, check.total - this.preview.price(build));
    this.restricted = this.estimate >= 0 ? restrictedEdits(build, this.target, this.preview) : [];
    this.editor.showErrors("errors" in check ? check.errors : []);
    const costs = new Map<string, number>();
    if ("programs" in check) for (const l of check.programs.find(p => p.id === def.id)?.lines ?? []) costs.set(l.path, (costs.get(l.path) ?? 0) + l.credits);
    this.editor.showCosts(costs);
  }

  dispose(): void { this.editor?.dispose(); }
}
