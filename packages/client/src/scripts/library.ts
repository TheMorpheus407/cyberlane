// The player's script packages: the examples that ship with the game, the packages the player loaded from files
// or wrote in the browser, which one is chosen, and the lock while a match runs. Pure: the storage and the script
// host's checks are handed in, so the same code runs in the tests.
//
// Own packages live in the browser's storage under one key; examples are read-only and are copied before they
// are changed. The hash shown for a package is the script host's: SHA-256 over manifest, files, parameters, the
// API version and the helper library, the same number the league prints.
import type { ScriptClaim } from "@cyberlane/protocol";
import type { ScriptManifest, ScriptPackage } from "@cyberlane/script-host";
import type { PackageLevel } from "./levels.ts";
import { isPackageLevel } from "./levels.ts";

/** The part of @cyberlane/script-host the library needs (loaded on demand in the browser, directly in tests). */
export interface PackageChecks {
  checkPackage(pkg: ScriptPackage, params?: unknown): string[];
  lock(pkg: ScriptPackage, params?: unknown): { hash: string };
}

export interface KeyValueStore {
  getItem(key: string): string | null;
  setItem(key: string, value: string): void;
}

export interface LibraryPackage {
  /** "example:<name>" or "own:<name>". */
  id: string;
  origin: "example" | "own";
  manifest: ScriptManifest;
  /** Lua source by file name. */
  files: Record<string, string>;
  /** Parameters fixed with the package (`init.params`), or undefined for none. */
  params?: unknown;
}

/** What the interface shows about a package. */
export interface PackageReport {
  /** Everything wrong with it; empty if it can be locked. */
  problems: string[];
  /** The hash of the locked package, or null if it cannot be locked. */
  hash: string | null;
  level: PackageLevel | null;
}

/** The package a match is played with: a deep copy that nothing in the library can reach any more. */
export interface LockedSelection {
  id: string;
  package: ScriptPackage;
  params: unknown;
  hash: string;
  level: PackageLevel;
  name: string;
}

export type LibraryResult = { ok: true; id: string } | { ok: false; message: string };

export const STORAGE_KEY = "cyberlane.scripts.v1";
/** Own packages a browser keeps; the storage of a page is a few megabytes. */
export const MAX_OWN_PACKAGES = 24;
const LOCKED_MESSAGE = "A match is running: the script package is locked until it ends.";

interface Stored {
  v: 1;
  selected: string | null;
  packages: { manifest: ScriptManifest; files: Record<string, string>; params?: unknown }[];
}

function clone<T>(value: T): T {
  return JSON.parse(JSON.stringify(value)) as T;
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

/** The files a manifest declares, main first. */
export function declaredFiles(manifest: ScriptManifest): string[] {
  const main = typeof manifest.main === "string" ? manifest.main : "main.lua";
  const modules = Array.isArray(manifest.modules) ? manifest.modules.filter((m): m is string => typeof m === "string") : [];
  return [main, ...modules];
}

export class ScriptLibrary {
  private readonly store: KeyValueStore;
  private readonly checks: PackageChecks;
  private readonly examples: LibraryPackage[];
  private own: LibraryPackage[] = [];
  private selectedId: string | null = null;
  private lockedSelection: LockedSelection | null = null;
  private isLocked = false;
  private readonly listeners = new Set<() => void>();
  private readonly reports = new Map<string, PackageReport>();
  /** Set if the browser refused to store a change (private mode, full storage): the change lasts for this page. */
  storageProblem: string | null = null;

  constructor(store: KeyValueStore, checks: PackageChecks, examples: ScriptPackage[]) {
    this.store = store;
    this.checks = checks;
    this.examples = examples.map((p) => ({ id: `example:${p.manifest.name}`, origin: "example" as const, manifest: clone(p.manifest), files: { ...p.files } }));
    this.load();
  }

  private load(): void {
    try {
      const raw = this.store.getItem(STORAGE_KEY);
      if (!raw) return;
      const parsed = JSON.parse(raw) as Partial<Stored>;
      if (!isRecord(parsed) || !Array.isArray(parsed.packages)) return;
      for (const p of parsed.packages.slice(0, MAX_OWN_PACKAGES)) {
        if (!isRecord(p) || !isRecord(p.manifest) || !isRecord(p.files) || typeof p.manifest.name !== "string") continue;
        const files: Record<string, string> = {};
        for (const [name, text] of Object.entries(p.files)) if (typeof text === "string") files[name] = text;
        const pkg: LibraryPackage = { id: `own:${p.manifest.name}`, origin: "own", manifest: p.manifest as ScriptManifest, files };
        if (p.params !== undefined) pkg.params = p.params;
        if (!this.own.some((o) => o.id === pkg.id)) this.own.push(pkg);
      }
      if (typeof parsed.selected === "string" && this.get(parsed.selected)) this.selectedId = parsed.selected;
    } catch {
      // Unreadable storage: start with the examples only; nothing is overwritten until the player saves.
    }
  }

  private persist(): void {
    const data: Stored = { v: 1, selected: this.selectedId, packages: this.own.map((p) => ({ manifest: p.manifest, files: p.files, ...(p.params !== undefined ? { params: p.params } : {}) })) };
    try {
      this.store.setItem(STORAGE_KEY, JSON.stringify(data));
      this.storageProblem = null;
    } catch {
      this.storageProblem = "The browser did not store this change (private mode, or its storage is full). It lasts until the page is closed.";
    }
  }

  private changed(): void {
    for (const fn of this.listeners) fn();
  }

  onChange(fn: () => void): () => void {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  /** Examples first, then the player's own, each group by name. */
  list(): LibraryPackage[] {
    return [...this.examples, ...this.own.slice().sort((a, b) => a.manifest.name.localeCompare(b.manifest.name))];
  }

  get(id: string | null): LibraryPackage | null {
    if (id === null) return null;
    return this.examples.find((p) => p.id === id) ?? this.own.find((p) => p.id === id) ?? null;
  }

  get selected(): LibraryPackage | null {
    return this.get(this.selectedId);
  }

  /** True while a match runs: nothing can be chosen, saved or removed. */
  get locked(): boolean {
    return this.isLocked;
  }

  /** The package the running match is played with, or null (no match, or no script). */
  get lockedPackage(): LockedSelection | null {
    return this.lockedSelection;
  }

  /** Problems, hash and level of a package. Cached per content, so a list can ask for every row on every render. */
  report(pkg: { manifest: ScriptManifest; files: Record<string, string>; params?: unknown }): PackageReport {
    const key = JSON.stringify([pkg.manifest, pkg.files, pkg.params ?? null]);
    const cached = this.reports.get(key);
    if (cached) return cached;
    let report: PackageReport;
    const level = isPackageLevel(pkg.manifest?.automation) ? pkg.manifest.automation : null;
    try {
      const problems = this.checks.checkPackage({ manifest: pkg.manifest, files: pkg.files }, pkg.params);
      report = { problems, hash: problems.length === 0 ? this.checks.lock({ manifest: pkg.manifest, files: pkg.files }, pkg.params).hash : null, level };
    } catch (err) {
      report = { problems: [err instanceof Error ? err.message : String(err)], hash: null, level };
    }
    if (this.reports.size > 200) this.reports.clear();
    this.reports.set(key, report);
    return report;
  }

  /** What the client tells the room about the chosen package, or null (none chosen, or it cannot be locked). */
  claim(): ScriptClaim | null {
    const pkg = this.lockedSelection ? null : this.selected;
    if (this.lockedSelection) return { name: this.lockedSelection.name, level: this.lockedSelection.level, hash: this.lockedSelection.hash };
    if (!pkg) return null;
    const r = this.report(pkg);
    return r.hash && r.level ? { name: pkg.manifest.name, level: r.level, hash: r.hash } : null;
  }

  /** Chooses the package to play with (null: none). */
  select(id: string | null): LibraryResult {
    if (this.isLocked) return { ok: false, message: LOCKED_MESSAGE };
    if (id !== null && !this.get(id)) return { ok: false, message: "This package is not in the library." };
    this.selectedId = id;
    this.persist();
    this.changed();
    return { ok: true, id: id ?? "" };
  }

  /**
   * Stores an own package under its manifest's name (a package of that name is replaced). A package with problems
   * is stored too, so that work in progress survives a reload; it just cannot be chosen for a match until it is
   * whole. `replaces` is the id it was edited from: if the name changed, the old entry goes.
   */
  save(pkg: { manifest: ScriptManifest; files: Record<string, string>; params?: unknown }, replaces?: string): LibraryResult {
    if (this.isLocked) return { ok: false, message: LOCKED_MESSAGE };
    const name = pkg.manifest?.name;
    if (typeof name !== "string" || !/^[a-z0-9][a-z0-9-]{0,39}$/.test(name)) return { ok: false, message: "The package needs a name of 1 to 40 lower-case letters, digits or dashes." };
    const id = `own:${name}`;
    const existing = this.own.findIndex((p) => p.id === id);
    if (existing === -1 && !(replaces && replaces.startsWith("own:") && this.get(replaces)) && this.own.length >= MAX_OWN_PACKAGES) {
      return { ok: false, message: `The browser keeps at most ${MAX_OWN_PACKAGES} packages of your own. Remove one first.` };
    }
    const entry: LibraryPackage = { id, origin: "own", manifest: clone(pkg.manifest), files: { ...pkg.files } };
    if (pkg.params !== undefined) entry.params = clone(pkg.params);
    if (existing !== -1) this.own[existing] = entry;
    else this.own.push(entry);
    if (replaces && replaces !== id && replaces.startsWith("own:")) {
      this.own = this.own.filter((p) => p.id !== replaces);
      if (this.selectedId === replaces) this.selectedId = id;
    }
    this.persist();
    this.changed();
    return { ok: true, id };
  }

  /** A copy of any package under a free name of the player's own, ready to be edited. */
  duplicate(id: string): LibraryResult {
    if (this.isLocked) return { ok: false, message: LOCKED_MESSAGE };
    const src = this.get(id);
    if (!src) return { ok: false, message: "This package is not in the library." };
    const base = (src.origin === "example" ? `my-${src.manifest.name}` : `${src.manifest.name}-copy`).slice(0, 36);
    let name = base;
    for (let i = 2; this.get(`own:${name}`); i++) name = `${base}-${i}`;
    return this.save({ manifest: { ...clone(src.manifest), name }, files: { ...src.files }, ...(src.params !== undefined ? { params: src.params } : {}) });
  }

  remove(id: string): LibraryResult {
    if (this.isLocked) return { ok: false, message: LOCKED_MESSAGE };
    if (!id.startsWith("own:") || !this.own.some((p) => p.id === id)) return { ok: false, message: "Only packages of your own can be removed." };
    this.own = this.own.filter((p) => p.id !== id);
    if (this.selectedId === id) this.selectedId = null;
    this.persist();
    this.changed();
    return { ok: true, id };
  }

  /**
   * The match starts: the chosen package is copied, hashed and fixed, and the library takes no change until
   * `unlock`. Returns the fixed package, or null if none is chosen or the chosen one cannot be locked (the
   * match is then played by hand; `problem` says why).
   */
  lockForMatch(): { selection: LockedSelection | null; problem: string | null } {
    this.isLocked = true;
    this.lockedSelection = null;
    const pkg = this.selected;
    let problem: string | null = null;
    if (pkg) {
      const r = this.report(pkg);
      if (r.hash && r.level) {
        const copy: ScriptPackage = { manifest: clone(pkg.manifest), files: { ...pkg.files } };
        this.lockedSelection = { id: pkg.id, package: copy, params: pkg.params === undefined ? undefined : clone(pkg.params), hash: r.hash, level: r.level, name: pkg.manifest.name };
      } else {
        problem = `"${pkg.manifest.name}" cannot be loaded: ${r.problems.join("; ")}`;
      }
    }
    this.changed();
    return { selection: this.lockedSelection, problem };
  }

  /** The match is over (or was left): the library can be changed again. */
  unlock(): void {
    if (!this.isLocked) return;
    this.isLocked = false;
    this.lockedSelection = null;
    this.changed();
  }
}

// ---- packages from files -------------------------------------------------------------------------------------

export interface LoadedFile {
  /** Path as the browser gives it: "main.lua", or "my-bot/common/pilot.lua" for a chosen folder. */
  path: string;
  text: string;
}

/**
 * Builds a package from files the player picked: a manifest.json and the Lua files next to it (folders below it
 * are kept, a folder above it is dropped). Without a manifest one is made: the main file is main.lua, or the
 * only Lua file; the level is "Fully scripted" and can be changed in the editor. Returns the package and notes
 * for the player; problems of the package itself are the script host's to report.
 */
export function packageFromFiles(list: LoadedFile[]): { package: { manifest: ScriptManifest; files: Record<string, string> } | null; notes: string[] } {
  const notes: string[] = [];
  const files = list.map((f) => ({ path: f.path.replace(/\\/g, "/").replace(/^\.?\//, ""), text: f.text }));
  const manifestFile = files.filter((f) => /(^|\/)manifest\.json$/.test(f.path)).sort((a, b) => a.path.length - b.path.length)[0];
  const root = manifestFile ? manifestFile.path.slice(0, -"manifest.json".length) : commonFolder(files.filter((f) => f.path.endsWith(".lua")).map((f) => f.path));
  const lua: Record<string, string> = {};
  for (const f of files) {
    if (!f.path.endsWith(".lua")) {
      if (f !== manifestFile) notes.push(`"${f.path}" is neither manifest.json nor a .lua file and was left out.`);
      continue;
    }
    if (!f.path.startsWith(root)) {
      notes.push(`"${f.path}" lies outside the package folder and was left out.`);
      continue;
    }
    lua[f.path.slice(root.length)] = f.text;
  }
  const names = Object.keys(lua).sort();
  if (manifestFile) {
    let manifest: unknown;
    try {
      manifest = JSON.parse(manifestFile.text);
    } catch (err) {
      return { package: null, notes: [`manifest.json is not valid JSON: ${err instanceof Error ? err.message : String(err)}`] };
    }
    if (!isRecord(manifest)) return { package: null, notes: ["manifest.json must hold one JSON object."] };
    return { package: { manifest: manifest as unknown as ScriptManifest, files: lua }, notes };
  }
  if (names.length === 0) return { package: null, notes: ["No .lua file and no manifest.json among the chosen files."] };
  const main = names.includes("main.lua") ? "main.lua" : names.length === 1 ? names[0] : null;
  if (main === null) return { package: null, notes: ["Several .lua files and no manifest.json: add a manifest, or name the main file main.lua."] };
  const guess = main === "main.lua" ? (root.replace(/\/$/, "").split("/").pop() ?? "") : main.slice(0, -4);
  const name = guess.toLowerCase().replace(/[^a-z0-9-]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 40) || "my-script";
  notes.push(`No manifest.json among the files: one was made (name "${name}", level "Fully scripted"). Change it in the editor if the script should run in rooms with a lower level.`);
  const manifest: ScriptManifest = { name, version: "0.1.0", description: "", api: 1, automation: "full", main };
  const modules = names.filter((n) => n !== main);
  if (modules.length > 0) manifest.modules = modules;
  return { package: { manifest, files: lua }, notes };
}

function commonFolder(paths: string[]): string {
  if (paths.length === 0) return "";
  const parts = paths.map((p) => p.split("/").slice(0, -1));
  const first = parts[0];
  let n = first.length;
  for (const p of parts) {
    let i = 0;
    while (i < n && i < p.length && p[i] === first[i]) i++;
    n = i;
  }
  return n === 0 ? "" : first.slice(0, n).join("/") + "/";
}

// ---- errors with a place -------------------------------------------------------------------------------------

export interface ErrorPlace {
  /** File of the package ("main.lua", "common/pilot.lua"), or null if the error names none. */
  file: string | null;
  line: number | null;
  /** The error without its place and without the stack trace. */
  text: string;
}

/**
 * Where a Lua error happened. The host names chunks by module ("main:12: ...", "common.pilot:40: ..."); the
 * package's file list turns that back into a file name.
 */
export function errorPlace(detail: string, files: string[]): ErrorPlace {
  const first = detail.split("\n")[0] ?? "";
  const fileOf = (module: string): string | undefined => files.find((f) => f.slice(0, -4).split("/").join(".") === module);
  const m = /^([A-Za-z0-9_.-]+):(\d+): ?(.*)$/.exec(first);
  const file = m ? fileOf(m[1]) : undefined;
  if (m && file) return { file, line: Number(m[2]), text: m[3] };
  // A spent budget, or an error raised inside the host's own code on the script's behalf, names no place of the
  // package in its first line: the stack trace does, innermost frame first.
  for (const line of detail.split("\n").slice(1)) {
    const t = /^\s*([A-Za-z0-9_.-]+):(\d+):/.exec(line);
    const f = t ? fileOf(t[1]) : undefined;
    if (t && f) return { file: f, line: Number(t[2]), text: first };
  }
  return { file: null, line: null, text: first };
}
