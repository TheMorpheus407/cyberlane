// The script section of the lobby and of a room: choose one of the packages that ship with the game, load a
// package from files, or write one in the browser; see manifest, level and hash of the chosen package and whether
// the room permits it. While a match runs the section is locked and shows what was locked.
//
// The section lives in an element of its own that the lobby puts back in place on every render, so that the open
// editor and what was typed survive the lobby being rebuilt around it.
import "./scripts.css";
import type { AutomationLevelName } from "@cyberlane/protocol";
import type { ScriptManifest, ScriptPackage } from "@cyberlane/script-host";
import type { ScriptCenter } from "./center.ts";
import type { PackageLevel } from "./levels.ts";
import { ENFORCEMENT_NOTE, isPackageLevel, LEVEL_LABEL, LEVEL_TAKES_OVER, LEVEL_TEXT } from "./levels.ts";
import type { ErrorPlace, LibraryPackage, LoadedFile } from "./library.ts";
import { declaredFiles, errorPlace, packageFromFiles } from "./library.ts";

const FILE_NAME = /^[a-z0-9_][a-z0-9_-]*(\/[a-z0-9_][a-z0-9_-]*)*\.lua$/;

/** What "New script" starts with: ten lines that do something visible and stay inside "No movement". */
export const TEMPLATE = `-- Shoots the nearest enemy in reach. Walking stays with your hand.
local cl = require("cyberlane")
local targeting = require("cyberlane.targeting")

function on_window(view)
  local me = view.self
  if not me.alive then return end
  local target = targeting.nearest(cl.enemies(), me.x, me.y)
  if target and me.attackReadyIn <= 3 then cl.attack(target) end
end
`;

interface Draft {
  /** The library entry this was opened from (replaced on save if it is the player's own), or null for a new one. */
  from: string | null;
  readOnly: boolean;
  name: string;
  version: string;
  description: string;
  level: PackageLevel;
  params: string;
  main: string;
  files: Record<string, string>;
  current: string;
  error: ErrorPlace | null;
}

function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls?: string, parent?: HTMLElement, text?: string): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  if (parent) parent.appendChild(e);
  return e;
}

function levelBadge(parent: HTMLElement, level: AutomationLevelName | null): HTMLSpanElement {
  const b = el("span", "script-level", parent, level ? LEVEL_LABEL[level] : "no level");
  b.dataset.level = level ?? "none";
  if (level) b.title = LEVEL_TEXT[level];
  return b;
}

export class ScriptSection {
  readonly element: HTMLDivElement;
  private readonly center: ScriptCenter;
  private readonly body: HTMLDivElement;
  private readonly summary: HTMLElement;
  private open = false;
  private aboutOpen = false;
  private draft: Draft | null = null;
  private editor: HTMLDivElement | null = null;
  private note: { text: string; bad: boolean } | null = null;
  private text: HTMLTextAreaElement | null = null;
  private gutter: HTMLPreElement | null = null;
  private status: HTMLDivElement | null = null;
  private openFile: ((file: string) => void) | null = null;
  private lines = 0;

  constructor(center: ScriptCenter) {
    this.center = center;
    this.element = el("div", "scripts");
    const box = el("details", "scripts-box ui-panel ui-fold", this.element);
    this.summary = el("summary", "scripts-summary", box);
    this.body = el("div", "scripts-body", box);
    box.addEventListener("toggle", () => {
      this.open = box.open;
      if (box.open) void this.center.load().catch(() => undefined);
      this.render();
    });
    // A package chosen earlier is worth seeing without a click.
    if (center.requested) {
      box.open = true;
      this.open = true;
    }
    center.onChange(() => this.render());
    this.render();
  }

  /** Rebuilds the list and the summary; the open editor stays as it is. */
  render(): void {
    const lib = this.center.library;
    const locked = lib?.locked ?? false;
    const chosen = lib?.lockedPackage ? { name: lib.lockedPackage.name, level: lib.lockedPackage.level } : lib?.selected ? { name: lib.selected.manifest.name, level: lib.report(lib.selected).level } : null;
    this.summary.replaceChildren();
    el("span", "scripts-summary-title", this.summary, "Scripts");
    el("span", "scripts-summary-choice", this.summary, !lib ? (this.center.requested ? "loading..." : "Choose, load or write") : chosen ? `${locked ? "locked: " : ""}${chosen.name}` : "Manual control");
    if (chosen) levelBadge(this.summary, chosen.level);
    if (!this.open) return;
    const body = this.body;
    const keepEditor = this.editor;
    body.replaceChildren();
    if (this.center.loadError) el("div", "script-note bad", body, this.center.loadError);
    if (!lib) {
      if (!this.center.loadError) el("div", "script-note", body, "Loading the script host...");
      return;
    }

    // What the level means here: one line in a room. What a level is worth is said once, folded, under the list.
    const level = this.center.roomLevel;
    if (level) {
      const where = el("div", "script-room", body);
      el("span", "ui-label", where, "This room");
      levelBadge(where, level);
      el("span", "script-room-text", where, LEVEL_TEXT[level]);
    }
    const about = (): void => {
      const fold = el("details", "script-about ui-fold", body);
      fold.open = this.aboutOpen;
      fold.addEventListener("toggle", () => {
        this.aboutOpen = fold.open;
      });
      el("span", "ui-label", el("summary", "script-about-summary", fold), "Levels and what they are worth");
      if (!level) el("div", "script-room-text", fold, "A free room has the level its host sets (it starts with the mode's: every scripted mode permits all scripts). A queue takes its level from the server's mode.");
      el("div", "script-honest", fold, ENFORCEMENT_NOTE);
    };

    if (locked) {
      const l = lib.lockedPackage;
      const box = el("div", "script-locked", body);
      el("div", "script-locked-title", box, "Locked for the running match");
      if (l) {
        const row = el("div", "script-chosen-row", box);
        el("span", "script-name", row, l.name);
        levelBadge(row, l.level);
        el("div", "script-hash", box, l.hash).title = "SHA-256 of the locked package";
        el("div", "script-dim", box, "Nothing can be loaded, changed or chosen until the match is over.");
      } else {
        el("div", "script-dim", box, "No script: this match is played by hand. Packages can be changed again when it is over.");
      }
      about();
      return;
    }

    this.renderChosen(body);
    if (this.note) el("div", `script-note${this.note.bad ? " bad" : ""}`, body, this.note.text);
    if (lib.storageProblem) el("div", "script-note bad", body, lib.storageProblem);

    // The list: play by hand, the examples, the player's own.
    const list = el("div", "script-list", body);
    const none = el("div", `script-row${lib.selected ? "" : " chosen"}`, list);
    const useNone = el("button", "script-use small", none, lib.selected ? "Use" : "In use");
    useNone.dataset.scriptUse = "none";
    useNone.disabled = !lib.selected;
    useNone.addEventListener("click", () => this.choose(null));
    const noneText = el("div", "script-row-text", none);
    el("span", "script-name", noneText, "No script");
    el("span", "script-desc", noneText, "Every command comes from your hand.");
    let group = "";
    for (const p of lib.list()) {
      if (p.origin !== group) {
        group = p.origin;
        el("div", "script-group", list, p.origin === "example" ? "Ships with the game (read-only; copy one to change it)" : "Your packages (kept in this browser)");
      }
      this.renderRow(list, p);
    }
    if (!lib.list().some((p) => p.origin === "own")) el("div", "script-group", list, "Your packages (kept in this browser): none yet");

    const actions = el("div", "script-actions", body);
    const fresh = el("button", "script-new", actions, "New script");
    fresh.addEventListener("click", () => this.newDraft());
    const files = el("input", "script-files hidden", actions);
    files.type = "file";
    files.multiple = true;
    files.accept = ".lua,.json";
    files.addEventListener("change", () => void this.loadFiles(files));
    const pick = el("button", "script-load", actions, "Load files...");
    pick.title = "manifest.json and its .lua files, or a single .lua file";
    pick.addEventListener("click", () => files.click());
    const folder = el("input", "script-folder hidden", actions);
    folder.type = "file";
    folder.setAttribute("webkitdirectory", "");
    folder.addEventListener("change", () => void this.loadFiles(folder));
    const pickFolder = el("button", "script-load-folder", actions, "Load a folder...");
    pickFolder.addEventListener("click", () => folder.click());

    if (keepEditor && this.draft) body.appendChild(keepEditor);
    about();
  }

  private choose(id: string | null): void {
    const lib = this.center.library;
    if (!lib) return;
    const r = lib.select(id);
    this.note = r.ok ? null : { text: r.message, bad: true };
    this.render();
  }

  /** The chosen package in full: manifest, level, hash, and whether this room lets it run. */
  private renderChosen(body: HTMLElement): void {
    const lib = this.center.library;
    const pkg = lib?.selected;
    if (!lib || !pkg) return;
    const report = lib.report(pkg);
    const box = el("div", "script-chosen", body);
    const row = el("div", "script-chosen-row", box);
    el("span", "script-chosen-label", row, "Chosen:");
    el("span", "script-name", row, pkg.manifest.name);
    if (pkg.manifest.version) el("span", "script-dim", row, `v${pkg.manifest.version}`);
    levelBadge(row, report.level);
    if (pkg.manifest.description) el("div", "script-desc", box, pkg.manifest.description);
    const facts = el("div", "script-manifest", box);
    const files = declaredFiles(pkg.manifest);
    const fact = (k: string, v: string): void => {
      el("span", "script-fact-key", facts, k);
      el("span", "script-fact-value", facts, v);
    };
    fact("Level", report.level ? `${LEVEL_LABEL[report.level]}: it takes over ${LEVEL_TAKES_OVER[report.level]}` : "none named");
    fact("Manifest", `api ${String(pkg.manifest.api)}, main ${files[0]}${files.length > 1 ? `, ${files.length - 1} module${files.length > 2 ? "s" : ""}: ${files.slice(1).join(", ")}` : ", no modules"}`);
    if (pkg.params !== undefined) fact("Parameters", JSON.stringify(pkg.params));
    fact("Hash", report.hash ?? "none: the package cannot be locked");
    (facts.lastElementChild as HTMLElement).classList.add("script-hash");
    (facts.lastElementChild as HTMLElement).title = "SHA-256 over manifest, files, parameters, API version and the helper library";
    if (report.problems.length > 0) for (const p of report.problems) el("div", "script-note bad", box, p);
    const refusal = this.center.refusal();
    if (refusal) el("div", "script-refusal", box, refusal);
    else if (this.center.roomLevel) el("div", "script-fits", box, `Fits this room. It is locked when the match starts: no reloading, no changes until the match is over. The room shows name, level and hash to everybody, as stated by your client.`);
    else el("div", "script-dim", box, "It is locked when a match starts: no reloading, no changes until the match is over.");
  }

  private renderRow(list: HTMLElement, p: LibraryPackage): void {
    const lib = this.center.library;
    if (!lib) return;
    const report = lib.report(p);
    const chosen = lib.selected?.id === p.id;
    const row = el("div", `script-row${chosen ? " chosen" : ""}`, list);
    row.dataset.script = p.id;
    const use = el("button", "script-use small", row, chosen ? "In use" : "Use");
    use.dataset.scriptUse = p.id;
    use.disabled = chosen || report.hash === null;
    if (report.hash === null) use.title = report.problems.join("; ");
    use.addEventListener("click", () => this.choose(p.id));
    const text = el("div", "script-row-text", row);
    const head = el("div", "script-row-head", text);
    el("span", "script-name", head, p.manifest.name);
    levelBadge(head, report.level);
    if (report.level) el("span", "script-takes", head, `takes over ${LEVEL_TAKES_OVER[report.level]}`);
    const desc = el("div", "script-desc", text, p.manifest.description || (report.problems.length > 0 ? `Not loadable: ${report.problems[0]}` : "No description."));
    desc.title = desc.textContent ?? "";
    el("div", "script-hash short", text, report.hash ? report.hash.slice(0, 16) : "no hash").title = report.hash ?? report.problems.join("; ");
    const buttons = el("div", "script-row-buttons", row);
    if (p.origin === "example") {
      const view = el("button", "script-view ghost small", buttons, "View");
      view.addEventListener("click", () => this.openDraft(p, true));
      const copy = el("button", "script-copy ghost small", buttons, "Copy to edit");
      copy.addEventListener("click", () => {
        const r = lib.duplicate(p.id);
        if (r.ok) {
          const made = lib.get(r.id);
          if (made) this.openDraft(made, false);
        } else this.note = { text: r.message, bad: true };
        this.render();
      });
    } else {
      const edit = el("button", "script-edit ghost small", buttons, "Edit");
      edit.dataset.scriptEdit = p.id;
      edit.addEventListener("click", () => this.openDraft(p, false));
      const remove = el("button", "script-remove danger small", buttons, "Remove");
      remove.addEventListener("click", () => {
        if (this.draft?.from === p.id) this.closeEditor();
        const r = lib.remove(p.id);
        this.note = r.ok ? { text: `Removed "${p.manifest.name}".`, bad: false } : { text: r.message, bad: true };
        this.render();
      });
    }
  }

  // ---- loading from files ---------------------------------------------------------------------------------------

  private async loadFiles(input: HTMLInputElement): Promise<void> {
    const lib = this.center.library;
    const picked = Array.from(input.files ?? []);
    input.value = "";
    if (!lib || picked.length === 0) return;
    const loaded: LoadedFile[] = [];
    for (const f of picked) {
      // Text only, and nothing larger than a package may be.
      if (f.size > 1024 * 1024) continue;
      const path = (f as File & { webkitRelativePath?: string }).webkitRelativePath || f.name;
      if (!/\.(lua|json)$/.test(path)) continue;
      loaded.push({ path, text: await f.text() });
    }
    const built = packageFromFiles(loaded);
    if (!built.package) {
      this.note = { text: built.notes.join(" ") || "Nothing to load among these files.", bad: true };
      this.render();
      return;
    }
    const report = lib.report(built.package);
    const saved = lib.save(built.package);
    if (!saved.ok) {
      // A name the library cannot store under: into the editor with it, where the name can be set.
      this.note = { text: `${saved.message} ${built.notes.join(" ")}`.trim(), bad: true };
      this.openDraft({ id: "", origin: "own", manifest: built.package.manifest, files: built.package.files }, false, null);
      return;
    }
    const made = lib.get(saved.id);
    this.note = {
      text: report.problems.length > 0 ? `Loaded "${built.package.manifest.name}", but it cannot run yet: ${report.problems.join("; ")} ${built.notes.join(" ")}` : `Loaded "${built.package.manifest.name}" (${report.level ? LEVEL_LABEL[report.level] : "no level"}, hash ${report.hash?.slice(0, 16)}). ${built.notes.join(" ")}`,
      bad: report.problems.length > 0,
    };
    if (made && report.problems.length > 0) this.openDraft(made, false);
    this.render();
  }

  // ---- the editor -----------------------------------------------------------------------------------------------

  private newDraft(): void {
    const lib = this.center.library;
    if (!lib) return;
    let name = "my-script";
    for (let i = 2; lib.get(`own:${name}`); i++) name = `my-script-${i}`;
    this.draft = { from: null, readOnly: false, name, version: "0.1.0", description: "", level: "noMovement", params: "", main: "main.lua", files: { "main.lua": TEMPLATE }, current: "main.lua", error: null };
    this.buildEditor();
    this.render();
  }

  private openDraft(p: LibraryPackage, readOnly: boolean, from: string | null = p.id): void {
    const files = declaredFiles(p.manifest);
    const main = files[0];
    const sources: Record<string, string> = {};
    for (const f of new Set([...files, ...Object.keys(p.files)])) sources[f] = p.files[f] ?? "";
    this.draft = {
      from: readOnly ? null : from,
      readOnly,
      name: String(p.manifest.name ?? ""),
      version: typeof p.manifest.version === "string" ? p.manifest.version : "",
      description: typeof p.manifest.description === "string" ? p.manifest.description : "",
      level: isPackageLevel(p.manifest.automation) ? p.manifest.automation : "full",
      params: p.params !== undefined ? JSON.stringify(p.params) : "",
      main,
      files: sources,
      current: main,
      error: null,
    };
    this.buildEditor();
    this.render();
  }

  private closeEditor(): void {
    this.draft = null;
    this.editor?.remove();
    this.editor = null;
    this.text = null;
    this.gutter = null;
    this.status = null;
  }

  /** The package the draft describes, and what is wrong with its parameters text. */
  private draftPackage(): { package: ScriptPackage; params: unknown; paramsError: string | null } {
    const d = this.draft as Draft;
    const modules = Object.keys(d.files).filter((f) => f !== d.main).sort();
    const manifest: ScriptManifest = { name: d.name.trim(), api: 1, automation: d.level, main: d.main };
    if (d.version.trim()) manifest.version = d.version.trim();
    if (d.description.trim()) manifest.description = d.description.trim();
    if (modules.length > 0) manifest.modules = modules;
    let params: unknown;
    let paramsError: string | null = null;
    if (d.params.trim()) {
      try {
        params = JSON.parse(d.params);
      } catch (err) {
        paramsError = `Parameters are not valid JSON: ${err instanceof Error ? err.message : String(err)}`;
      }
    }
    return { package: { manifest, files: { ...d.files } }, params, paramsError };
  }

  private setStatus(text: string, kind: "ok" | "bad" | "plain"): void {
    if (!this.status) return;
    this.status.textContent = text;
    this.status.dataset.kind = kind;
  }

  /** Problems the host's check finds right now, shown under the editor as the player types. */
  private liveCheck(): void {
    const lib = this.center.library;
    const d = this.draft;
    if (!lib || !d) return;
    const { package: pkg, params, paramsError } = this.draftPackage();
    const report = lib.report(params !== undefined ? { ...pkg, params } : pkg);
    const problems = paramsError ? [paramsError, ...report.problems] : report.problems;
    if (d.error && d.error.line !== null) this.setStatus(`${d.error.file ?? "script"}, line ${d.error.line}: ${d.error.text}`, "bad");
    else if (problems.length > 0) this.setStatus(problems.join(" · "), "bad");
    else this.setStatus(`Ready. ${LEVEL_LABEL[d.level]}, ${Object.keys(d.files).length} file${Object.keys(d.files).length > 1 ? "s" : ""}, hash ${report.hash?.slice(0, 16) ?? "?"}${d.readOnly ? " (read-only example)" : ""}`, "plain");
  }

  private updateGutter(): void {
    const d = this.draft;
    if (!this.text || !this.gutter || !d) return;
    const count = this.text.value.split("\n").length;
    const errorLine = d.error && d.error.file === d.current ? d.error.line : null;
    if (count === this.lines && this.gutter.dataset.error === String(errorLine)) return;
    this.lines = count;
    this.gutter.dataset.error = String(errorLine);
    this.gutter.replaceChildren();
    for (let i = 1; i <= count; i++) {
      const n = el("span", i === errorLine ? "script-line-no error" : "script-line-no", this.gutter, String(i));
      if (i === errorLine) n.title = d.error?.text ?? "";
      this.gutter.append("\n");
    }
    this.gutter.scrollTop = this.text.scrollTop;
  }

  /** Puts the cursor on a line of the open file and scrolls it into view. */
  private goToLine(line: number): void {
    const t = this.text;
    if (!t) return;
    const lines = t.value.split("\n");
    let start = 0;
    for (let i = 0; i < Math.min(line - 1, lines.length); i++) start += lines[i].length + 1;
    t.focus();
    t.setSelectionRange(start, start + (lines[line - 1]?.length ?? 0));
    const lineHeight = parseFloat(getComputedStyle(t).lineHeight) || 18;
    t.scrollTop = Math.max(0, (line - 4) * lineHeight);
  }

  private buildEditor(): void {
    const d = this.draft;
    if (!d) return;
    this.editor?.remove();
    const ed = el("div", "script-editor");
    this.editor = ed;
    const head = el("div", "script-editor-head", ed);
    el("div", "script-editor-title", head, d.readOnly ? `${d.name} (example, read-only)` : d.from ? `Editing ${d.name}` : "New script");
    const close = el("button", "script-editor-close", head, "Close");
    close.addEventListener("click", () => {
      this.closeEditor();
      this.render();
    });

    const fields = el("div", "script-editor-fields", ed);
    const field = (label: string, cls: string, value: string, set: (v: string) => void, title?: string): HTMLInputElement => {
      const wrap = el("label", "script-field", fields);
      el("span", "", wrap, label);
      const input = el("input", cls, wrap);
      input.value = value;
      input.disabled = d.readOnly;
      input.spellcheck = false;
      if (title) input.title = title;
      input.addEventListener("input", () => {
        set(input.value);
        d.error = null;
        this.liveCheck();
      });
      return input;
    };
    field("Name", "script-editor-name", d.name, (v) => (d.name = v), "1 to 40 lower-case letters, digits or dashes").maxLength = 40;
    const levelWrap = el("label", "script-field", fields);
    el("span", "", levelWrap, "Level");
    const level = el("select", "script-editor-level", levelWrap);
    for (const l of ["base", "noMovement", "full"] as const) {
      const o = el("option", "", level, `${LEVEL_LABEL[l]}: takes over ${LEVEL_TAKES_OVER[l]}`);
      o.value = l;
      o.selected = l === d.level;
    }
    level.disabled = d.readOnly;
    level.addEventListener("change", () => {
      d.level = level.value as PackageLevel;
      this.liveCheck();
    });
    field("Description", "script-editor-desc", d.description, (v) => (d.description = v)).maxLength = 400;
    field("Parameters (JSON, optional)", "script-editor-params", d.params, (v) => (d.params = v), 'Fixed with the package and read by the script as init.params, for example {"lane":"mid"}');

    // Files: the main file and the modules, one open at a time.
    const tabs = el("div", "script-tabs", ed);
    const drawTabs = (): void => {
      tabs.replaceChildren();
      for (const f of [d.main, ...Object.keys(d.files).filter((x) => x !== d.main).sort()]) {
        const tab = el("button", `script-tab${f === d.current ? " current" : ""}${d.error?.file === f ? " error" : ""}`, tabs, f === d.main ? `${f} (main)` : f);
        tab.dataset.file = f;
        tab.addEventListener("click", () => openFile(f));
      }
      if (d.readOnly) return;
      const name = el("input", "script-module-name", tabs);
      name.placeholder = "new-module.lua";
      name.spellcheck = false;
      const add = el("button", "script-module-add", tabs, "Add module");
      const doAdd = (): void => {
        const f = name.value.trim();
        if (!FILE_NAME.test(f)) return this.setStatus('A module is named like "helpers.lua" or "lib/aim.lua": lower-case letters, digits, "_" and "-", ending in .lua', "bad");
        if (f in d.files) return this.setStatus(`"${f}" is already in the package`, "bad");
        d.files[f] = `-- ${f}: require("${f.slice(0, -4).split("/").join(".")}") loads this module.\nlocal M = {}\n\nreturn M\n`;
        openFile(f);
      };
      add.addEventListener("click", doAdd);
      name.addEventListener("keydown", (e) => {
        if (e.key === "Enter") doAdd();
      });
      if (d.current !== d.main) {
        const drop = el("button", "script-module-remove", tabs, `Remove ${d.current}`);
        drop.addEventListener("click", () => {
          delete d.files[d.current];
          openFile(d.main);
        });
      }
    };

    const area = el("div", "script-editor-area", ed);
    const gutter = el("pre", "script-gutter", area);
    const text = el("textarea", "script-editor-text", area);
    text.spellcheck = false;
    text.wrap = "off";
    text.readOnly = d.readOnly;
    this.text = text;
    this.gutter = gutter;
    this.lines = 0;
    const openFile = (f: string): void => {
      d.current = f;
      text.value = d.files[f] ?? "";
      this.lines = 0;
      drawTabs();
      this.updateGutter();
      this.liveCheck();
    };
    text.addEventListener("input", () => {
      d.files[d.current] = text.value;
      if (d.error?.file === d.current) d.error = null;
      this.updateGutter();
      this.liveCheck();
    });
    text.addEventListener("scroll", () => {
      gutter.scrollTop = text.scrollTop;
    });
    text.addEventListener("keydown", (e) => {
      // Tab indents; it does not leave the editor.
      if (e.key !== "Tab" || e.ctrlKey || e.altKey || e.metaKey || d.readOnly) return;
      e.preventDefault();
      text.setRangeText("  ", text.selectionStart, text.selectionEnd, "end");
      text.dispatchEvent(new Event("input"));
    });

    this.openFile = openFile;
    this.status = el("div", "script-status", ed);
    const actions = el("div", "script-editor-actions", ed);
    const check = el("button", "script-check", actions, "Check");
    check.title = "Loads the package in a script host and runs its on_start, as a match start would";
    check.addEventListener("click", () => void this.check());
    if (!d.readOnly) {
      const save = el("button", "script-save", actions, "Save");
      save.addEventListener("click", () => this.save(false));
      const saveUse = el("button", "script-save-use primary", actions, "Save and use");
      saveUse.addEventListener("click", () => this.save(true));
    }
    openFile(d.current);
  }

  private save(use: boolean): void {
    const lib = this.center.library;
    const d = this.draft;
    if (!lib || !d || d.readOnly) return;
    const { package: pkg, params, paramsError } = this.draftPackage();
    if (paramsError) return this.setStatus(paramsError, "bad");
    const r = lib.save(params !== undefined ? { ...pkg, params } : pkg, d.from ?? undefined);
    if (!r.ok) return this.setStatus(r.message, "bad");
    d.from = r.id;
    const report = lib.report(params !== undefined ? { ...pkg, params } : pkg);
    if (use) {
      if (report.hash === null) return this.setStatus(`Saved, but it cannot be used yet: ${report.problems.join(" · ")}`, "bad");
      const chosen = lib.select(r.id);
      if (!chosen.ok) return this.setStatus(chosen.message, "bad");
    }
    this.note = null;
    this.render();
    this.setStatus(report.problems.length > 0 ? `Saved. Not loadable yet: ${report.problems.join(" · ")}` : `Saved${use ? " and chosen" : ""}. Hash ${report.hash?.slice(0, 16)}`, report.problems.length > 0 ? "bad" : "ok");
  }

  /** Loads the draft in a script host of its own, as a match start would, and reports what the host says. */
  private async check(): Promise<void> {
    const d = this.draft;
    if (!d) return;
    const { package: pkg, params, paramsError } = this.draftPackage();
    if (paramsError) return this.setStatus(paramsError, "bad");
    this.setStatus("Loading the package in a script host...", "plain");
    d.error = null;
    try {
      const api = await this.center.load();
      const handle = api.spawnWorker();
      const worker = new api.ScriptWorker(handle.port, { timeoutMs: 5000, terminate: () => handle.terminate() });
      try {
        const started = await worker.start({ package: pkg, ...(params !== undefined ? { params } : {}), init: api.trialInit(), wasmUri: api.wasmUri });
        if (this.draft !== d) return;
        if (started.halt) {
          d.error = errorPlace(started.halt.detail, Object.keys(d.files));
          // The file with the error comes to the front, its line marked in the gutter.
          this.openFile?.(d.error.file && d.error.file in d.files ? d.error.file : d.current);
          this.setStatus(d.error.line !== null ? `${d.error.file ?? "script"}, line ${d.error.line}: ${d.error.text}` : `${started.halt.message} ${d.error.text}`, "bad");
          if (d.error.line !== null) this.goToLine(d.error.line);
        } else {
          this.updateGutter();
          const said = started.log.length > 0 ? ` It printed: ${started.log.slice(0, 3).join(" | ")}` : "";
          this.setStatus(`Loads and starts (on a 1v1 on Backstreet): ${LEVEL_LABEL[started.level]}, hash ${started.hash.slice(0, 16)}.${said}`, "ok");
        }
      } finally {
        worker.stop();
      }
    } catch (err) {
      // The host refused the package before running it: the list of problems.
      this.setStatus(err instanceof Error ? err.message : String(err), "bad");
    }
  }
}
