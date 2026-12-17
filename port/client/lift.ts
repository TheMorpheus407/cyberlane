// Writes the lifted sources: for every file of the browser client that draws and also holds plain logic
// (decisions.tsv, `lift`), a TypeScript file with exactly the lifted declarations, their comments and the imports
// they need, under packages/client/lifted/<target path>.ts. Such a file is translated like any other source,
// so the manifest and the completeness check need no notion of "part of a file". The files are generated, never
// edited, and nothing of the TypeScript game imports them.
//
//   node port/client/lift.ts          # after node port/client/sort.ts
import { mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join, relative } from "node:path";
import { REPO } from "./lib/analyse.ts";

const require = createRequire(import.meta.url);
const ts = require("typescript") as typeof import("typescript");

interface Sorted {
  source: string;
  lifts?: { target: string[]; names: string[]; along: string[] }[];
}

const sorting = JSON.parse(readFileSync(join(REPO, "port", "client", "sorting.json"), "utf8")) as { files: Sorted[] };
const OUT = "packages/client/lifted";

/** native/client/game/holoShape.h -> packages/client/lifted/game/holoShape.ts */
export function liftedPath(target: string): string {
  return `${OUT}/${target.replace(/^native\/client\//, "").replace(/\.(h|cpp)$/, "")}.ts`;
}

/** original source -> name -> the lifted file that holds it */
const home = new Map<string, Map<string, string>>();
for (const s of sorting.files) {
  for (const l of s.lifts ?? []) {
    const m = home.get(s.source) ?? home.set(s.source, new Map()).get(s.source)!;
    for (const n of [...l.names, ...l.along]) m.set(n, liftedPath(l.target[0]));
  }
}

rmSync(join(REPO, OUT), { recursive: true, force: true });
let written = 0;
for (const s of sorting.files) {
  for (const l of s.lifts ?? []) {
    const out = liftedPath(l.target[0]);
    const text = readFileSync(join(REPO, s.source), "utf8");
    const sf = ts.createSourceFile(s.source, text, ts.ScriptTarget.Latest, true, ts.ScriptKind.TS);
    const wanted = new Set([...l.names, ...l.along]);
    const parts: string[] = [];
    for (const st of sf.statements) {
      let names: string[] = [];
      if ((ts.isFunctionDeclaration(st) || ts.isClassDeclaration(st) || ts.isInterfaceDeclaration(st) || ts.isTypeAliasDeclaration(st) || ts.isEnumDeclaration(st)) && st.name) names = [st.name.text];
      if (ts.isVariableStatement(st)) names = st.declarationList.declarations.flatMap((d) => (ts.isIdentifier(d.name) ? [d.name.text] : []));
      if (names.some((n) => wanted.has(n))) parts.push(text.slice(st.getFullStart(), st.getEnd()).replace(/^\s*\n/, ""));
    }
    const body = parts.join("\n\n");
    const uses = (name: string) => new RegExp(`(?<![\\w$.])${name.replace(/\$/g, "\\$")}(?![\\w$])`).test(body);
    const imports: string[] = [];
    for (const st of sf.statements) {
      if (!ts.isImportDeclaration(st) || !st.importClause || !ts.isStringLiteral(st.moduleSpecifier)) continue;
      const clause = st.importClause;
      const spec = st.moduleSpecifier.text;
      const named = clause.namedBindings && ts.isNamedImports(clause.namedBindings) ? clause.namedBindings.elements.filter((el) => uses(el.name.text)) : [];
      const star = clause.namedBindings && ts.isNamespaceImport(clause.namedBindings) && uses(clause.namedBindings.name.text) ? clause.namedBindings.name.text : null;
      const def = clause.name && uses(clause.name.text) ? clause.name.text : null;
      if (named.length === 0 && !star && !def) continue;
      // Where the name lives now: a lifted file, if the imported file is one that is lifted from; else where it was.
      const groups = new Map<string, string[]>();
      const add = (to: string, piece: string) => (groups.get(to) ?? groups.set(to, []).get(to)!).push(piece);
      const original = spec.startsWith(".") ? join(dirname(s.source), spec).replaceAll("\\", "/") : null;
      const rel = (to: string) => {
        const r = relative(dirname(out), to).replaceAll("\\", "/");
        return r.startsWith(".") ? r : `./${r}`;
      };
      for (const el of named) {
        const theirs = (el.propertyName ?? el.name).text;
        const typeOnly = clause.isTypeOnly || el.isTypeOnly;
        const piece = `${typeOnly ? "type " : ""}${el.propertyName ? `${theirs} as ${el.name.text}` : theirs}`;
        const lifted = original ? home.get(original)?.get(theirs) : undefined;
        add(original ? rel(lifted ?? original) : spec, piece);
      }
      for (const [to, pieces] of groups) if (to !== rel(out)) imports.push(`import { ${pieces.join(", ")} } from "${to}";`);
      if (star) imports.push(`import * as ${star} from "${original ? rel(original) : spec}";`);
      if (def) imports.push(`import ${def} from "${original ? rel(original) : spec}"${/\.json$/.test(spec) ? ' with { type: "json" }' : ""};`);
    }
    const head = `// ${l.names.join(", ")}${l.along.length ? ` (with ${l.along.join(", ")})` : ""} of ${s.source}: the part of that file that is plain logic,\n// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.\n`;
    mkdirSync(dirname(join(REPO, out)), { recursive: true });
    writeFileSync(join(REPO, out), `${head}${imports.length ? imports.join("\n") + "\n\n" : "\n"}${body}\n`);
    written++;
  }
}
console.log(`${written} lifted sources below ${OUT}`);
