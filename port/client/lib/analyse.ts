// The reading half of the client's sorting: every file of packages/client/src and packages/client/test parsed with
// the TypeScript parser (no type checker, nothing is compiled), and for every top-level declaration what it reaches
// that has no place in native/: three.js, the DOM and the other browser interfaces, timers, sockets, asynchronous
// code. A declaration is clean when nothing it uses, in its own file or through what it imports, reaches any of these.
// sort.ts lays the decisions (decisions.tsv) over this.

import { spawnSync } from "node:child_process";
import { readFileSync, readdirSync, statSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join, normalize, relative } from "node:path";
import { fileURLToPath } from "node:url";

const require = createRequire(import.meta.url);
const ts = require("typescript") as typeof import("typescript");

export const REPO = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

/** What a name or a module stands for, when it has no place in native/. */
export type Taint =
  | "three" // three.js and its examples
  | "dom" // the document, elements, events, canvas, CSS
  | "webaudio" // the Web Audio interfaces
  | "storage" // localStorage, sessionStorage, IndexedDB
  | "net" // fetch, WebSocket, URLs of the page
  | "timer" // setTimeout, setInterval
  | "frame" // requestAnimationFrame
  | "worker" // Web Workers and their messages
  | "platform" // navigator, location, crypto, clipboard, files, history
  | "async" // async, await, Promise
  | "asset" // a file the bundler serves (`?url`, `.css`, `import.meta`)
  | "wasm" // wasmoon, WebAssembly
  | "node"; // node: modules other than the test runner's

export const TAINTS: Taint[] = ["three", "dom", "webaudio", "storage", "net", "timer", "frame", "worker", "platform", "async", "asset", "wasm", "node"];

/** One top-level declaration (or the module's own statements, named `<module>`). */
export interface Decl {
  name: string;
  kind: "function" | "const" | "class" | "interface" | "type" | "enum" | "module";
  exported: boolean;
  line: number;
  lines: number;
  /** What it reaches by itself: taint -> the names that carry it. */
  own: Partial<Record<Taint, string[]>>;
  /** Other top-level declarations of the same file it names. */
  local: string[];
  /** Declarations of other files it names: "path#name". A namespace import or a whole module: "path#*". */
  imported: string[];
}

export interface FileInfo {
  path: string; // repository-relative
  lines: number;
  test: boolean;
  /** Repository-relative files this one imports (resolved), and external module specifiers. */
  imports: string[];
  external: string[];
  decls: Decl[];
  /** export { a } from "./x.ts", export * from "./x.ts": name (or "*") -> "path#name". */
  reexports: Record<string, string>;
}

/** Where to read: the working tree, or a git ref. */
export interface Source {
  ref: string | null;
  list(prefix: string): string[];
  read(path: string): string;
}

export function sourceOf(ref: string | null): Source {
  if (ref === null) {
    return {
      ref,
      list(prefix) {
        const out: string[] = [];
        const walk = (dir: string) => {
          let entries: string[];
          try {
            entries = readdirSync(join(REPO, dir));
          } catch {
            return;
          }
          for (const e of entries) {
            const p = `${dir}/${e}`;
            if (statSync(join(REPO, p)).isDirectory()) walk(p);
            else out.push(p);
          }
        };
        walk(prefix.replace(/\/$/, ""));
        return out.sort();
      },
      read(path) {
        return readFileSync(join(REPO, path), "utf8");
      },
    };
  }
  const tree = spawnSync("git", ["ls-tree", "-r", "--full-tree", "--format=%(objectname) %(path)", ref, "--", "packages/client", "docs/unreal", "native/client/view"], { cwd: REPO, encoding: "utf8", maxBuffer: 1 << 26 });
  if (tree.status !== 0) throw new Error(`git ls-tree ${ref}: ${tree.stderr}`);
  const ids = new Map<string, string>();
  for (const line of tree.stdout.split("\n")) {
    if (!line) continue;
    const at = line.indexOf(" ");
    ids.set(line.slice(at + 1), line.slice(0, at));
  }
  const cache = new Map<string, string>();
  return {
    ref,
    list(prefix) {
      return [...ids.keys()].filter((p) => p.startsWith(prefix)).sort();
    },
    read(path) {
      const hit = cache.get(path);
      if (hit !== undefined) return hit;
      const id = ids.get(path);
      if (id === undefined) throw new Error(`${path} is not in ${ref}`);
      const out = spawnSync("git", ["cat-file", "blob", id], { cwd: REPO, encoding: "utf8", maxBuffer: 1 << 26 });
      if (out.status !== 0) throw new Error(`git cat-file ${path}: ${out.stderr}`);
      cache.set(path, out.stdout);
      return out.stdout;
    },
  };
}

// ---- The browser's global names, read from TypeScript's own declaration of the DOM.

const OWN_TAINT: Record<string, Taint | "allowed"> = {
  console: "allowed",
  performance: "allowed",
  structuredClone: "allowed",
  TextEncoder: "allowed",
  TextDecoder: "allowed",
  setTimeout: "timer",
  setInterval: "timer",
  clearTimeout: "timer",
  clearInterval: "timer",
  queueMicrotask: "async",
  requestAnimationFrame: "frame",
  cancelAnimationFrame: "frame",
  requestIdleCallback: "frame",
  fetch: "net",
  WebSocket: "net",
  XMLHttpRequest: "net",
  Request: "net",
  Response: "net",
  Headers: "net",
  AbortController: "net",
  AbortSignal: "net",
  EventSource: "net",
  URL: "net",
  URLSearchParams: "net",
  localStorage: "storage",
  sessionStorage: "storage",
  indexedDB: "storage",
  Storage: "storage",
  StorageEvent: "storage",
  Worker: "worker",
  MessageEvent: "worker",
  MessageChannel: "worker",
  MessagePort: "worker",
  postMessage: "worker",
  self: "worker",
  navigator: "platform",
  location: "platform",
  history: "platform",
  crypto: "platform",
  atob: "platform",
  btoa: "platform",
  Blob: "platform",
  File: "platform",
  FileReader: "platform",
  FileList: "platform",
  DataTransfer: "platform",
  ClipboardEvent: "platform",
  PublicKeyCredential: "platform",
  AuthenticatorAttestationResponse: "platform",
  AuthenticatorAssertionResponse: "platform",
  CredentialCreationOptions: "platform",
  CredentialRequestOptions: "platform",
  Audio: "webaudio",
};
const WEBAUDIO = /^(Audio|BaseAudio|OfflineAudio|Biquad|Gain|Panner|StereoPanner|Convolver|Delay|DynamicsCompressor|Oscillator|Analyser|ChannelMerger|ChannelSplitter|ConstantSource|MediaElementAudioSource|MediaStreamAudio|WaveShaper|IIRFilter|PeriodicWave|AudioWorklet|AudioScheduledSource|AudioBufferSource|AudioDestination|AudioListener|AudioParam)/;

let domNames: Map<string, Taint | "allowed"> | null = null;

function browserGlobals(): Map<string, Taint | "allowed"> {
  if (domNames) return domNames;
  domNames = new Map();
  const lib = join(dirname(require.resolve("typescript")), "lib.dom.d.ts");
  const sf = ts.createSourceFile(lib, readFileSync(lib, "utf8"), ts.ScriptTarget.Latest, false);
  const add = (name: string) => {
    if (domNames!.has(name)) return;
    domNames!.set(name, OWN_TAINT[name] ?? (WEBAUDIO.test(name) ? "webaudio" : "dom"));
  };
  for (const st of sf.statements) {
    if (ts.isVariableStatement(st)) for (const d of st.declarationList.declarations) if (ts.isIdentifier(d.name)) add(d.name.text);
    if ((ts.isFunctionDeclaration(st) || ts.isInterfaceDeclaration(st) || ts.isTypeAliasDeclaration(st) || ts.isModuleDeclaration(st)) && st.name && ts.isIdentifier(st.name)) add(st.name.text);
  }
  for (const [k, v] of Object.entries(OWN_TAINT)) domNames.set(k, v);
  // Names TypeScript keeps in its ES libraries are not the browser's, even where lib.dom repeats them.
  for (const es of ["Array", "Map", "Set", "Math", "JSON", "Number", "String", "Object", "Error", "Date", "Symbol", "Promise", "RegExp", "Uint8Array", "Float32Array", "Float64Array", "Int32Array", "Uint16Array", "Int16Array", "Uint32Array", "Int8Array", "ArrayBuffer", "DataView", "WeakMap", "WeakSet", "Reflect", "Proxy", "globalThis", "Intl", "BigInt", "Infinity", "NaN", "undefined", "isNaN", "isFinite", "parseInt", "parseFloat", "Boolean", "Function", "Iterable", "Iterator", "Record", "Partial", "Readonly", "Pick", "Omit", "ReturnType", "Parameters", "Exclude", "Extract", "NonNullable", "Required", "InstanceType", "Awaited", "ReadonlyArray", "ReadonlyMap", "ReadonlySet", "PropertyKey", "ArrayLike", "PromiseLike", "TemplateStringsArray", "encodeURIComponent", "decodeURIComponent", "encodeURI", "decodeURI", "escape", "unescape", "eval", "Uint8ClampedArray"]) domNames.delete(es);
  domNames.set("Promise", "async");
  domNames.set("globalThis", "platform");
  return domNames;
}

function moduleTaint(spec: string): Taint | null {
  if (spec === "three" || spec.startsWith("three/")) return "three";
  if (spec.includes("?url") || spec.includes("?raw") || spec.endsWith(".css") || spec.endsWith(".webp") || spec.endsWith(".png")) return "asset";
  if (spec === "ws") return "net";
  if (spec.startsWith("wasmoon")) return "wasm";
  if (spec === "node:test" || spec === "node:assert" || spec === "node:assert/strict") return null;
  if (spec.startsWith("node:")) return "node";
  return null;
}

/** `@cyberlane/x` and its subpaths: the package's file, by its package.json exports where it has them. */
function resolveSpec(src: Source, from: string, spec: string): string | null {
  if (spec.startsWith("@cyberlane/")) {
    const [, pkg, ...rest] = spec.split("/");
    if (rest.length === 0) return `packages/${pkg}/src/index.ts`;
    return `packages/${pkg}/src/${rest.join("/")}.ts`;
  }
  if (!spec.startsWith(".")) return null;
  const p = normalize(join(dirname(from), spec)).replaceAll("\\", "/");
  return p.split("?")[0];
}

// ---- One file.

function declName(st: import("typescript").Statement): { names: string[]; kind: Decl["kind"] } | null {
  if (ts.isFunctionDeclaration(st) && st.name) return { names: [st.name.text], kind: "function" };
  if (ts.isClassDeclaration(st) && st.name) return { names: [st.name.text], kind: "class" };
  if (ts.isInterfaceDeclaration(st)) return { names: [st.name.text], kind: "interface" };
  if (ts.isTypeAliasDeclaration(st)) return { names: [st.name.text], kind: "type" };
  if (ts.isEnumDeclaration(st)) return { names: [st.name.text], kind: "enum" };
  if (ts.isVariableStatement(st)) {
    const names: string[] = [];
    const collect = (n: import("typescript").BindingName) => {
      if (ts.isIdentifier(n)) names.push(n.text);
      else for (const el of n.elements) if (!ts.isOmittedExpression(el)) collect(el.name);
    };
    for (const d of st.declarationList.declarations) collect(d.name);
    return { names, kind: "const" };
  }
  return null;
}

function isExported(st: import("typescript").Statement): boolean {
  const mods = ts.canHaveModifiers(st) ? ts.getModifiers(st) : undefined;
  return !!mods?.some((m) => m.kind === ts.SyntaxKind.ExportKeyword);
}

/** True where an identifier is a reference to something, not a name being declared or a member being named. */
function isReference(id: import("typescript").Identifier): boolean {
  const p = id.parent;
  if (!p) return false;
  if (ts.isPropertyAccessExpression(p) && p.name === id) return false;
  if (ts.isQualifiedName(p) && p.right === id) return false;
  if ((ts.isPropertyAssignment(p) || ts.isPropertyDeclaration(p) || ts.isPropertySignature(p) || ts.isMethodDeclaration(p) || ts.isMethodSignature(p) || ts.isGetAccessorDeclaration(p) || ts.isSetAccessorDeclaration(p) || ts.isEnumMember(p)) && p.name === id) return false;
  if (ts.isBindingElement(p) && (p.propertyName === id || p.name === id)) return false;
  if ((ts.isVariableDeclaration(p) || ts.isParameter(p) || ts.isFunctionDeclaration(p) || ts.isFunctionExpression(p) || ts.isClassDeclaration(p) || ts.isClassExpression(p) || ts.isInterfaceDeclaration(p) || ts.isTypeAliasDeclaration(p) || ts.isTypeParameterDeclaration(p) || ts.isEnumDeclaration(p)) && p.name === id) return false;
  if (ts.isImportSpecifier(p) || ts.isImportClause(p) || ts.isNamespaceImport(p) || ts.isExportSpecifier(p)) return false;
  if (ts.isLabeledStatement(p) || ts.isBreakOrContinueStatement(p)) return false;
  if (ts.isJsxAttribute(p)) return false;
  return true;
}

export function analyseFile(src: Source, path: string): FileInfo {
  const text = src.read(path);
  const sf = ts.createSourceFile(path, text, ts.ScriptTarget.Latest, true, ts.ScriptKind.TS);
  const globals = browserGlobals();
  const info: FileInfo = { path, lines: text.split("\n").length - (text.endsWith("\n") ? 1 : 0), test: path.includes("/test/"), imports: [], external: [], decls: [], reexports: {} };

  // Names the file binds anywhere: they shadow the browser's globals of the same name.
  const bound = new Set<string>();
  const visitBound = (n: import("typescript").Node) => {
    if ((ts.isVariableDeclaration(n) || ts.isParameter(n) || ts.isBindingElement(n) || ts.isFunctionDeclaration(n) || ts.isClassDeclaration(n) || ts.isInterfaceDeclaration(n) || ts.isTypeAliasDeclaration(n) || ts.isEnumDeclaration(n) || ts.isTypeParameterDeclaration(n) || ts.isImportSpecifier(n) || ts.isNamespaceImport(n) || ts.isImportClause(n)) && (n as { name?: import("typescript").Node }).name && ts.isIdentifier((n as { name: import("typescript").Node }).name)) bound.add(((n as { name: import("typescript").Identifier }).name).text);
    ts.forEachChild(n, visitBound);
  };
  visitBound(sf);

  // Imports: local name -> "path#name", or a taint for an external module.
  const importedAs = new Map<string, string>();
  const importTaint = new Map<string, Taint>();
  const moduleDecl: Decl = { name: "<module>", kind: "module", exported: false, line: 1, lines: 0, own: {}, local: [], imported: [] };
  const addOwn = (d: Decl, t: Taint, what: string) => {
    const list = (d.own[t] ??= []);
    if (!list.includes(what)) list.push(what);
  };
  for (const st of sf.statements) {
    if (ts.isImportDeclaration(st) && ts.isStringLiteral(st.moduleSpecifier)) {
      const spec = st.moduleSpecifier.text;
      const taint = moduleTaint(spec);
      const target = resolveSpec(src, path, spec);
      if (target) info.imports.push(target);
      else info.external.push(spec);
      const clause = st.importClause;
      if (!clause) {
        // A bare import runs the module for its effect (a stylesheet, a registration): the file's own statements carry it.
        if (taint) addOwn(moduleDecl, taint, spec);
        if (target) moduleDecl.imported.push(`${target}#*`);
        continue;
      }
      const bind = (local: string, name: string) => {
        if (taint) importTaint.set(local, taint);
        else if (target) importedAs.set(local, `${target}#${name}`);
      };
      if (clause.name) bind(clause.name.text, "default");
      const nb = clause.namedBindings;
      if (nb && ts.isNamespaceImport(nb)) bind(nb.name.text, "*");
      if (nb && ts.isNamedImports(nb)) for (const el of nb.elements) bind(el.name.text, (el.propertyName ?? el.name).text);
    }
    if (ts.isExportDeclaration(st) && st.moduleSpecifier && ts.isStringLiteral(st.moduleSpecifier)) {
      const target = resolveSpec(src, path, st.moduleSpecifier.text);
      if (!target) continue;
      info.imports.push(target);
      if (!st.exportClause) info.reexports["*"] = `${target}#*`;
      else if (ts.isNamedExports(st.exportClause)) for (const el of st.exportClause.elements) info.reexports[el.name.text] = `${target}#${(el.propertyName ?? el.name).text}`;
    }
  }

  const topNames = new Set<string>();
  const nameToDecl = new Map<string, Decl>();
  for (const st of sf.statements) {
    const dn = declName(st);
    if (dn) for (const n of dn.names) topNames.add(n);
  }

  const scan = (node: import("typescript").Node, d: Decl) => {
    const visit = (n: import("typescript").Node) => {
      if (n.kind === ts.SyntaxKind.AsyncKeyword) addOwn(d, "async", "async");
      if (ts.isAwaitExpression(n)) addOwn(d, "async", "await");
      if (ts.isMetaProperty(n) && n.keywordToken === ts.SyntaxKind.ImportKeyword) {
        const pa = n.parent;
        if (pa && ts.isPropertyAccessExpression(pa) && (pa.name.text === "url" || pa.name.text === "dirname" || pa.name.text === "filename")) addOwn(d, "node", `import.meta.${pa.name.text}`);
        else addOwn(d, "asset", "import.meta");
      }
      if (ts.isCallExpression(n) && n.expression.kind === ts.SyntaxKind.ImportKeyword) addOwn(d, "async", "import()");
      if (ts.isIdentifier(n) && isReference(n)) {
        const name = n.text;
        const t = importTaint.get(name);
        if (t) addOwn(d, t, name);
        else if (importedAs.has(name)) {
          const ref = importedAs.get(name)!;
          if (!d.imported.includes(ref)) d.imported.push(ref);
        } else if (topNames.has(name) && name !== d.name) {
          if (!d.local.includes(name)) d.local.push(name);
        } else if (!bound.has(name)) {
          const g = globals.get(name);
          if (g && g !== "allowed") addOwn(d, g, name);
        }
      }
      // `x.document`, `globalThis.window`: a member named like a browser global on globalThis or window.
      ts.forEachChild(n, visit);
    };
    visit(node);
  };

  for (const st of sf.statements) {
    if (ts.isImportDeclaration(st) || ts.isExportDeclaration(st)) continue;
    const dn = declName(st);
    const start = sf.getLineAndCharacterOfPosition(st.getStart(sf)).line + 1;
    const end = sf.getLineAndCharacterOfPosition(st.getEnd()).line + 1;
    if (!dn || dn.names.length === 0) {
      scan(st, moduleDecl);
      moduleDecl.lines += end - start + 1;
      continue;
    }
    // A statement that declares several names (const a = 1, b = 2) is one declaration under its first name; the
    // others are aliases of it.
    const d: Decl = { name: dn.names[0], kind: dn.kind, exported: isExported(st), line: start, lines: end - start + 1, own: {}, local: [], imported: [] };
    const prev = nameToDecl.get(d.name);
    if (prev && (prev.kind === "function" || prev.kind === "interface")) {
      // Overloads and merged interfaces: one declaration.
      scan(st, prev);
      prev.lines += d.lines;
      prev.exported ||= d.exported;
      continue;
    }
    scan(st, d);
    info.decls.push(d);
    for (const n of dn.names) nameToDecl.set(n, d);
  }
  // Exports by list: export { a, b as c }.
  for (const st of sf.statements) {
    if (ts.isExportDeclaration(st) && !st.moduleSpecifier && st.exportClause && ts.isNamedExports(st.exportClause)) {
      for (const el of st.exportClause.elements) {
        const d = nameToDecl.get((el.propertyName ?? el.name).text);
        if (d) d.exported = true;
      }
    }
    if (ts.isExportAssignment(st)) moduleDecl.exported = true;
  }
  // Aliases point at their declaration.
  for (const d of info.decls) d.local = [...new Set(d.local.map((n) => nameToDecl.get(n)?.name ?? n))].filter((n) => n !== d.name);
  moduleDecl.local = [...new Set(moduleDecl.local.map((n) => nameToDecl.get(n)?.name ?? n))];
  if (moduleDecl.lines > 0 || Object.keys(moduleDecl.own).length > 0 || moduleDecl.imported.length > 0) info.decls.push(moduleDecl);
  info.imports = [...new Set(info.imports)];
  info.external = [...new Set(info.external)];
  return info;
}

// ---- The closure over the whole client.

export interface Closure {
  /** "path#name" -> taint -> one chain that shows how it is reached ("a -> b.ts#c -> document"). */
  taints: Map<string, Partial<Record<Taint, string>>>;
}

/**
 * The taints every declaration reaches. A declaration of a package outside the client (@cyberlane/sim and the others)
 * is taken as clean: those packages are translated on their own, and what of them is not (the server's sockets, the
 * script host's worker) the client does not import.
 */
export function closure(files: Map<string, FileInfo>): Closure {
  const byKey = new Map<string, { file: FileInfo; decl: Decl }>();
  for (const f of files.values()) for (const d of f.decls) byKey.set(`${f.path}#${d.name}`, { file: f, decl: d });
  const out = new Map<string, Partial<Record<Taint, string>>>();
  const state = new Map<string, number>(); // 1 = in progress, 2 = done

  /** The declarations a key stands for: a name re-exported elsewhere is followed; "#*" is every declaration of the file. */
  const resolveKey = (key: string, seen = new Set<string>()): string[] => {
    if (seen.has(key)) return [];
    seen.add(key);
    const at = key.lastIndexOf("#");
    const path = key.slice(0, at);
    const name = key.slice(at + 1);
    const f = files.get(path);
    if (!f) return [];
    if (name === "*") return f.decls.map((d) => `${path}#${d.name}`);
    if (byKey.has(key)) {
      // A file's own statements run when it is imported: they come along with any name of it.
      const mod = `${path}#<module>`;
      return byKey.has(mod) ? [key, mod] : [key];
    }
    const re = f.reexports[name];
    if (re) return resolveKey(re, seen);
    if (f.reexports["*"]) return resolveKey(`${f.reexports["*"].replace(/#\*$/, "")}#${name}`, seen);
    if (name === "default") return byKey.has(`${path}#<module>`) ? [`${path}#<module>`] : [];
    return [];
  };

  // Iterative fixpoint: cycles between declarations are common (mutually recursive functions).
  const keys = [...byKey.keys()];
  for (const k of keys) {
    const { decl } = byKey.get(k)!;
    const own: Partial<Record<Taint, string>> = {};
    for (const [t, names] of Object.entries(decl.own) as [Taint, string[]][]) own[t] = names[0];
    out.set(k, own);
  }
  const edges = new Map<string, string[]>();
  for (const k of keys) {
    const { file, decl } = byKey.get(k)!;
    const to: string[] = [];
    for (const l of decl.local) to.push(`${file.path}#${l}`);
    for (const i of decl.imported) to.push(...resolveKey(i));
    edges.set(k, to.filter((x) => byKey.has(x)));
  }
  let changed = true;
  while (changed) {
    changed = false;
    for (const k of keys) {
      const mine = out.get(k)!;
      for (const to of edges.get(k)!) {
        const theirs = out.get(to)!;
        for (const [t, chain] of Object.entries(theirs) as [Taint, string][]) {
          if (mine[t] === undefined) {
            const short = to.replace(/^packages\/client\//, "");
            mine[t] = `${short} -> ${chain}`.split(" -> ").slice(0, 6).join(" -> ");
            changed = true;
          }
        }
      }
    }
  }
  void state;
  return { taints: out };
}

export function relativeToRepo(p: string): string {
  return relative(REPO, p).replaceAll("\\", "/");
}
