// A script package: a manifest, a main file and modules. Before a match it is checked, hashed and locked; after
// that nothing in it changes and nothing else can be loaded (spec v2, section 44).
//
// The hash says which package the official client runs for a player. It is not proof of anything to a server:
// a modified client can run other code, which is why every command is validated by the rules core and why a
// client never receives what its team cannot see.
import { utf8Encoder } from "./env.ts";
import { sha256Hex } from "./sha256.ts";

/** Version of the scripting API this host implements. A manifest names the version it was written for. */
export const API_VERSION = 1;

/**
 * What a script is permitted to do (spec v3, section 5). The fourth level, "human", is the absence of a script.
 * - base: buy and rebuild Programs, only where a human could (in the own base or while dead).
 * - noMovement: everything except movement commands.
 * - full: everything.
 */
export type AutomationLevel = "base" | "noMovement" | "full";

export const AUTOMATION_LEVELS: AutomationLevel[] = ["base", "noMovement", "full"];

export interface ScriptManifest {
  /** Name of the package: lower-case letters, digits and dashes. */
  name: string;
  version?: string;
  author?: string;
  description?: string;
  /** Scripting API version the package was written for. */
  api: number;
  /** The automation level the package asks for. The host refuses commands outside it. */
  automation: AutomationLevel;
  /** File that is run first. Default "main.lua". */
  main?: string;
  /** Every other file of the package. `require("a.b")` loads "a/b.lua" if it is listed here, and nothing else. */
  modules?: string[];
  /** Named actions the player triggers by key; the client offers them in its key list and can rebind them. */
  keys?: KeyAction[];
}

export interface KeyAction {
  /** What the script receives as `event.action`: lower-case letters, digits and dashes. */
  id: string;
  /** The default key, as `KeyboardEvent.code` names it: "Space", "KeyV", "Digit7", "F2". */
  key: string;
  /** What the key list of the settings calls the action. */
  title?: string;
}

export const MAX_KEY_ACTIONS = 8;
const KEY_ACTION_ID = /^[a-z][a-z0-9-]{0,23}$/;
const KEY_CODE = /^[A-Za-z][A-Za-z0-9]{0,19}$/;

function keyProblems(keys: unknown): string[] {
  if (keys === undefined) return [];
  if (!Array.isArray(keys) || keys.length > MAX_KEY_ACTIONS) return [`manifest "keys" must be a list of at most ${MAX_KEY_ACTIONS} actions`];
  const problems: string[] = [];
  const seen = new Set<string>();
  for (const k of keys as Partial<KeyAction>[]) {
    if (typeof k?.id !== "string" || !KEY_ACTION_ID.test(k.id)) problems.push(`a key action's "id" must be 1 to 24 lower-case letters, digits or dashes, got ${JSON.stringify(k?.id)}`);
    else if (seen.has(k.id)) problems.push(`the key action "${k.id}" is listed twice`);
    else seen.add(k.id);
    if (typeof k?.key !== "string" || !KEY_CODE.test(k.key)) problems.push(`the key action ${JSON.stringify(k?.id)} needs a "key" named like KeyboardEvent.code ("Space", "KeyV"), got ${JSON.stringify(k?.key)}`);
    if (k?.title !== undefined && (typeof k.title !== "string" || k.title.length > 60)) problems.push(`the title of the key action ${JSON.stringify(k?.id)} must be a text of at most 60 characters`);
  }
  return problems;
}

export interface ScriptPackage {
  manifest: ScriptManifest;
  /** Lua source by file name, with "/" as the separator. */
  files: Record<string, string>;
}

export interface LockedPackage {
  readonly manifest: Readonly<ScriptManifest>;
  readonly main: string;
  /** Module name ("a.b") to source, for every declared module. */
  readonly modules: Readonly<Record<string, string>>;
  readonly mainSource: string;
  /** Parameters fixed with the package (the role to play, for example). Plain data. */
  readonly params: unknown;
  /** SHA-256 over manifest, files, parameters and the helper library that ships with the host. */
  readonly hash: string;
}

export const PACKAGE_LIMITS = {
  /** Bytes of one file. */
  fileBytes: 256 * 1024,
  /** Bytes of all files together. */
  totalBytes: 1024 * 1024,
  files: 64,
  paramsBytes: 16 * 1024,
};

const FILE_NAME = /^[a-z0-9_][a-z0-9_-]*(\/[a-z0-9_][a-z0-9_-]*)*\.lua$/;
const PACKAGE_NAME = /^[a-z0-9][a-z0-9-]{0,39}$/;
/** Module names the host keeps for itself: the API and the helper library. */
export const RESERVED_ROOT = "cyberlane";

export class PackageError extends Error {
  problems: string[];
  constructor(problems: string[]) {
    super("script package refused: " + problems.join("; "));
    this.problems = problems;
  }
}

/** "a/b.lua" to "a.b". */
export function moduleNameOf(file: string): string {
  return file.slice(0, -4).split("/").join(".");
}

/** Canonical JSON: object keys sorted, no whitespace. The same data gives the same text everywhere. */
export function canonicalJson(value: unknown): string {
  if (value === null || typeof value !== "object") return JSON.stringify(value) ?? "null";
  if (Array.isArray(value)) return "[" + value.map(canonicalJson).join(",") + "]";
  const obj = value as Record<string, unknown>;
  const keys = Object.keys(obj)
    .filter((k) => obj[k] !== undefined)
    .sort();
  return "{" + keys.map((k) => JSON.stringify(k) + ":" + canonicalJson(obj[k])).join(",") + "}";
}

function isPlainData(value: unknown, depth: number): boolean {
  if (value === null) return true;
  const t = typeof value;
  if (t === "string" || t === "boolean") return true;
  if (t === "number") return Number.isFinite(value as number);
  if (t !== "object" || depth > 16) return false;
  if (Array.isArray(value)) return value.every((v) => isPlainData(v, depth + 1));
  const proto = Object.getPrototypeOf(value) as unknown;
  if (proto !== Object.prototype && proto !== null) return false;
  return Object.values(value as Record<string, unknown>).every((v) => isPlainData(v, depth + 1));
}

/** Everything that is wrong with a package, as sentences. An empty list means it can be locked. */
export function checkPackage(pkg: ScriptPackage, params?: unknown): string[] {
  const problems: string[] = [];
  const m = pkg.manifest as Partial<ScriptManifest> | null | undefined;
  if (typeof m !== "object" || m === null) return ["the manifest is missing"];
  if (typeof m.name !== "string" || !PACKAGE_NAME.test(m.name)) problems.push('manifest "name" must be 1 to 40 lower-case letters, digits or dashes');
  if (m.api !== API_VERSION) problems.push(`manifest "api" must be ${API_VERSION} (the scripting API version of this host), got ${JSON.stringify(m.api)}`);
  if (typeof m.automation !== "string" || !AUTOMATION_LEVELS.includes(m.automation)) {
    problems.push(`manifest "automation" must be one of ${AUTOMATION_LEVELS.join(", ")}, got ${JSON.stringify(m.automation)}`);
  }
  for (const key of ["version", "author", "description"] as const) {
    const v = m[key];
    if (v !== undefined && (typeof v !== "string" || v.length > 400)) problems.push(`manifest "${key}" must be a text of at most 400 characters`);
  }
  problems.push(...keyProblems(m.keys));
  const main = m.main ?? "main.lua";
  const modules = m.modules ?? [];
  if (typeof main !== "string" || !FILE_NAME.test(main)) problems.push(`manifest "main" is not a valid file name: ${JSON.stringify(main)}`);
  if (!Array.isArray(modules) || modules.some((f) => typeof f !== "string")) {
    problems.push('manifest "modules" must be a list of file names');
    return problems;
  }
  const declared = new Set<string>();
  for (const file of [main, ...modules]) {
    if (typeof file !== "string") continue;
    if (!FILE_NAME.test(file)) {
      problems.push(`"${file}" is not a valid file name (lower-case letters, digits, "_" and "-", folders with "/", ending in .lua)`);
      continue;
    }
    if (declared.has(file)) problems.push(`"${file}" is listed twice`);
    declared.add(file);
    const root = moduleNameOf(file).split(".")[0];
    if (root === RESERVED_ROOT) problems.push(`"${file}": the module name "${RESERVED_ROOT}" belongs to the host's helper library`);
    if (typeof pkg.files?.[file] !== "string") problems.push(`"${file}" is declared in the manifest but is not in the package`);
  }
  let total = 0;
  for (const file of Object.keys(pkg.files ?? {})) {
    if (!declared.has(file)) problems.push(`"${file}" is in the package but not declared in the manifest`);
    const source = pkg.files[file];
    if (typeof source !== "string") continue;
    const bytes = utf8Encoder.encode(source).length;
    total += bytes;
    if (bytes > PACKAGE_LIMITS.fileBytes) problems.push(`"${file}" is larger than ${PACKAGE_LIMITS.fileBytes} bytes`);
    // Text only: precompiled chunks start with the escape character.
    if (source.charCodeAt(0) === 27) problems.push(`"${file}" is a precompiled chunk; only Lua source text can be loaded`);
  }
  if (declared.size > PACKAGE_LIMITS.files) problems.push(`more than ${PACKAGE_LIMITS.files} files`);
  if (total > PACKAGE_LIMITS.totalBytes) problems.push(`the package is larger than ${PACKAGE_LIMITS.totalBytes} bytes`);
  if (params !== undefined) {
    if (!isPlainData(params, 0)) problems.push("parameters must be plain data (numbers, texts, booleans, lists, tables)");
    else if (canonicalJson(params).length > PACKAGE_LIMITS.paramsBytes) problems.push(`parameters are larger than ${PACKAGE_LIMITS.paramsBytes} bytes`);
  }
  return problems;
}

function deepFreeze<T>(value: T): T {
  if (typeof value === "object" && value !== null && !Object.isFrozen(value)) {
    Object.freeze(value);
    for (const v of Object.values(value as Record<string, unknown>)) deepFreeze(v);
  }
  return value;
}

/**
 * Checks a package, copies it, freezes the copy and hashes it. `libraryHash` is the hash of the helper library
 * that ships with the host: it is code the script runs, so it is part of what the lock describes.
 * Throws a PackageError that lists every problem.
 */
export function lockPackage(pkg: ScriptPackage, params: unknown, libraryHash: string): LockedPackage {
  const problems = checkPackage(pkg, params);
  if (problems.length > 0) throw new PackageError(problems);
  const manifest = JSON.parse(JSON.stringify(pkg.manifest)) as ScriptManifest;
  const main = manifest.main ?? "main.lua";
  const files = [main, ...(manifest.modules ?? [])].sort();
  const parts: string[] = ["cyberlane-script-package", String(API_VERSION), libraryHash, canonicalJson(manifest), canonicalJson(params ?? null)];
  const modules: Record<string, string> = {};
  for (const file of files) {
    const source = pkg.files[file];
    parts.push(file, String(source.length), source);
    if (file !== main) modules[moduleNameOf(file)] = source;
  }
  // Length-prefixed parts, so that no two different packages give the same byte stream.
  const text = parts.map((p) => p.length + ":" + p).join("\n");
  return deepFreeze({
    manifest,
    main,
    modules,
    mainSource: pkg.files[main],
    params: params === undefined ? null : (JSON.parse(JSON.stringify(params)) as unknown),
    hash: sha256Hex(utf8Encoder.encode(text)),
  });
}
