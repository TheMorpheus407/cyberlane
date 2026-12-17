// The sorting of the browser client for the port: every file of packages/client/src and packages/client/test is
// translated by rule, has logic lifted out of it, is written anew in native/client, is replaced by an Unreal module,
// or is dropped. The decisions are port/client/decisions.tsv; this script reads every file's imports and uses
// (lib/analyse.ts), checks each decision against them, finds the design of the Unreal modules that names each
// replaced file (lib/designs.ts), and writes the result.
//
//   node port/client/sort.ts [--ref <git ref>] [--out <dir>] [--check]
//
// --ref     sort the client as it is on a branch (default: the working tree). The designs are always read from the
//           working tree, because they live on this branch.
// --out     where sorting.json and sorting.md go (default: port/client/).
// --check   write nothing; exit 1 when a decision does not hold or a file has none.
//
// Exit code 0 when every file has a decision that holds; 1 otherwise, with the reasons.

import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { analyseFile, closure, REPO, sourceOf, TAINTS, type Decl, type FileInfo, type Taint } from "./lib/analyse.ts";
import { designMentions } from "./lib/designs.ts";

type Verdict = "rule" | "lift" | "new" | "unreal" | "dropped";
const MODULES = ["World", "Figures", "Fx", "UI", "Audio", "Settings", "Game"];

interface Row {
  line: number;
  pattern: string;
  verdict: Verdict;
  where: string;
  note: string;
}

export interface Sorted {
  source: string;
  lines: number;
  /** What the file reaches that has no place in native/ (empty: clean). */
  reaches: Partial<Record<Taint, string>>;
  /** The decision for the file as a whole: rule, unreal, dropped, or new (all of it written anew). */
  verdict: Exclude<Verdict, "lift">;
  /** rule: the target files. */
  target?: string[];
  /** lift: declarations translated by rule into another file (the names, and what they take along). */
  lifts?: { target: string[]; names: string[]; along: string[] }[];
  /** new: the native/client files its logic is written into. */
  into?: string[];
  /** unreal: the module, and the designs that name this file (or only its directory). */
  module?: string;
  designs?: string[];
  designsByDirectory?: string[];
  note: string;
  /** Tests: decided by their subject. */
  subject?: string;
  /** Exported names that collide with another translated file of the client: name -> the name it is written as. */
  renames?: Record<string, string>;
}

// ---- Decisions

function readRows(): Row[] {
  const text = sourceOf(null).read("port/client/decisions.tsv");
  const rows: Row[] = [];
  text.split("\n").forEach((raw, i) => {
    if (!raw.trim() || raw.startsWith("#")) return;
    const [pattern, verdict, where = "", note = ""] = raw.split("\t");
    if (!["rule", "lift", "new", "unreal", "dropped"].includes(verdict)) throw new Error(`decisions.tsv:${i + 1}: unknown verdict "${verdict}"`);
    rows.push({ line: i + 1, pattern: pattern.trim(), verdict: verdict as Verdict, where: where.trim(), note: note.trim() });
  });
  return rows;
}

function globToRegExp(glob: string): RegExp {
  let re = "";
  for (let i = 0; i < glob.length; i++) {
    const c = glob[i];
    if (c === "*" && glob[i + 1] === "*") {
      re += ".*";
      i++;
      if (glob[i + 1] === "/") i++;
    } else if (c === "*") re += "[^/]*";
    else re += c.replace(/[.+?^${}()|[\]\\]/g, "\\$&");
  }
  return new RegExp(`^${re}$`);
}

/** Exact paths first; then globs by their literal length, `*` before `**`. */
function specificity(pattern: string): number {
  if (!pattern.includes("*")) return 1e6;
  const literal = pattern.replace(/\*/g, "").length;
  return literal * 10 - (pattern.includes("**") ? 5 : 0);
}

function rowsFor(rel: string, rows: Row[]): Row[] {
  let best = -1;
  let chosen: Row[] = [];
  for (const r of rows) {
    if (!globToRegExp(r.pattern).test(rel)) continue;
    const s = specificity(r.pattern);
    if (s > best) {
      best = s;
      chosen = [r];
    } else if (s === best && chosen[0]?.pattern === r.pattern) chosen.push(r);
  }
  return chosen;
}

// ---- Targets

/** packages/client/src/game/world/x.ts -> native/client/world/x; packages/client/src/a/b.ts -> native/client/a/b. */
function mirrored(source: string): string {
  const rel = source.replace(/^packages\/client\/src\//, "").replace(/\.ts$/, "");
  if (rel.startsWith("game/world/")) return `native/client/world/${rel.slice("game/world/".length)}`;
  return `native/client/${rel}`;
}

function targetsOf(source: string, where: string): string[] {
  if (source.startsWith("packages/client/test/")) {
    const rel = source.replace(/^packages\/client\/test\//, "").replace(/\.ts$/, "");
    return rel.endsWith(".test") ? [`native/tests/client/${rel}.cpp`] : [`native/tests/client/${rel}.h`, `native/tests/client/${rel}.cpp`];
  }
  const stem = where ? `native/client/${where}` : mirrored(source);
  return [`${stem}.h`, `${stem}.cpp`];
}

// ---- The run

function main(): number {
  const args = process.argv.slice(2);
  const refAt = args.indexOf("--ref");
  const outAt = args.indexOf("--out");
  const ref = refAt >= 0 ? args[refAt + 1] : null;
  const check = args.includes("--check");
  const src = sourceOf(ref);
  const here = sourceOf(null);

  const all = [...src.list("packages/client/src/"), ...src.list("packages/client/test/")].filter((p) => !p.endsWith("/README.md"));
  const files = new Map<string, FileInfo>();
  for (const p of all) if (p.endsWith(".ts") && !p.endsWith(".d.ts")) files.set(p, analyseFile(src, p));
  const { taints } = closure(files);
  const mentions = designMentions(here, all);
  const rows = readRows();
  const errors: string[] = [];
  const used = new Set<Row>();

  const reachOf = (f: FileInfo, d: Decl): Partial<Record<Taint, string>> => taints.get(`${f.path}#${d.name}`) ?? {};
  const fileReach = (p: string): Partial<Record<Taint, string>> => {
    const f = files.get(p);
    if (!f) return {};
    const out: Partial<Record<Taint, string>> = {};
    for (const d of f.decls) for (const [t, why] of Object.entries(reachOf(f, d)) as [Taint, string][]) out[t] ??= `${d.name} -> ${why}`;
    return out;
  };

  const sorted = new Map<string, Sorted>();
  const tests: string[] = [];
  for (const p of all) {
    const rel = p.replace(/^packages\/client\//, "");
    const chosen = rowsFor(rel, rows);
    const f = files.get(p);
    const reaches = fileReach(p);
    if (chosen.length === 0) {
      if (rel.startsWith("test/")) {
        tests.push(p);
        continue;
      }
      errors.push(`${rel}: no decision`);
      continue;
    }
    for (const r of chosen) used.add(r);
    const lifts = chosen.filter((r) => r.verdict === "lift");
    const news = chosen.filter((r) => r.verdict === "new");
    const rest = chosen.filter((r) => r.verdict !== "lift" && r.verdict !== "new");
    if (rest.length > 1) errors.push(`${rel}: more than one of rule, unreal, dropped (decisions.tsv:${rest.map((r) => r.line).join(", ")})`);
    const head = rest[0];
    const s: Sorted = { source: p, lines: f?.lines ?? 0, reaches, verdict: head ? (head.verdict as Sorted["verdict"]) : news.length > 0 ? "new" : "dropped", note: (head ?? news[0] ?? lifts[0]).note };
    if (!head && news.length === 0) errors.push(`${rel}: lifted, but nothing says where the rest goes`);
    if (s.verdict === "rule") {
      const bad = Object.entries(reaches);
      if (bad.length > 0) errors.push(`${rel}: marked rule, but it reaches ${bad.map(([t, why]) => `${t} (${why})`).join("; ")}`);
      s.target = targetsOf(p, head.where);
    }
    if (s.verdict === "unreal") {
      if (!MODULES.includes(head.where)) errors.push(`${rel}: unknown module "${head.where}"`);
      s.module = head.where;
      s.designs = [...(mentions.named.get(p) ?? [])].sort();
      s.designsByDirectory = [...(mentions.inDir.get(p) ?? [])].sort();
    }
    if (s.verdict === "dropped" && !head.note) errors.push(`${rel}: dropped without a reason`);
    if (news.length > 0) {
      s.into = [];
      for (const r of news) for (const t of r.where.split(",").map((x) => x.trim()).filter(Boolean)) s.into.push(`native/client/${t}`);
      if (s.into.length === 0) errors.push(`${rel}: new without a target`);
    }
    if (lifts.length > 0) {
      if (!f) {
        errors.push(`${rel}: only a TypeScript file can be lifted from`);
        continue;
      }
      s.lifts = [];
      for (const r of lifts) {
        const at = r.where.indexOf(":");
        if (at < 0) {
          errors.push(`decisions.tsv:${r.line}: lift needs "<target>: name, name"`);
          continue;
        }
        const target = r.where.slice(0, at).trim();
        const names = r.where.slice(at + 1).split(",").map((x) => x.trim()).filter(Boolean);
        const along = new Set<string>();
        const byName = new Map(f.decls.map((d) => [d.name, d]));
        const visit = (name: string, top: boolean) => {
          const d = byName.get(name);
          if (!d) {
            errors.push(`${rel}: lift of "${name}", which the file does not declare`);
            return;
          }
          const reach = Object.entries(reachOf(f, d));
          if (reach.length > 0) {
            errors.push(`${rel}: lift of ${name}, which reaches ${reach.map(([t, why]) => `${t} (${why})`).join("; ")}`);
            return;
          }
          if (!top) {
            if (along.has(name) || names.includes(name)) return;
            along.add(name);
          }
          for (const l of d.local) visit(l, false);
        };
        for (const n of names) visit(n, true);
        s.lifts.push({ target: targetsOf(p, target), names, along: [...along] });
      }
    }
    sorted.set(p, s);
  }

  // A translated file may only include what is translated: a client file it imports is rule, or lifts the names.
  const liftedNames = (p: string): Set<string> => new Set((sorted.get(p)?.lifts ?? []).flatMap((l) => [...l.names, ...l.along]));
  const importsOk = (f: FileInfo, decls: Decl[]): string[] => {
    const wrong: string[] = [];
    for (const d of decls) {
      for (const ref of d.imported) {
        const at = ref.lastIndexOf("#");
        const file = ref.slice(0, at);
        const name = ref.slice(at + 1);
        if (!file.startsWith("packages/client/")) continue;
        const t = sorted.get(file);
        if (t?.verdict === "rule") continue;
        if (name !== "*" && liftedNames(file).has(name)) continue;
        wrong.push(`${d.name} uses ${name} of ${file.replace("packages/client/", "")} (${t ? t.verdict : "undecided"})`);
      }
    }
    return [...new Set(wrong)];
  };
  for (const s of sorted.values()) {
    const f = files.get(s.source);
    if (!f) continue;
    if (s.verdict === "rule") for (const w of importsOk(f, f.decls)) errors.push(`${s.source.replace("packages/client/", "")}: marked rule, but ${w}`);
    for (const l of s.lifts ?? []) {
      const decls = f.decls.filter((d) => l.names.includes(d.name) || l.along.includes(d.name));
      for (const w of importsOk(f, decls)) errors.push(`${s.source.replace("packages/client/", "")}: lifted, but ${w}`);
    }
  }

  // Tests without a row follow their subject.
  for (const p of tests) {
    const f = files.get(p)!;
    const subjects = f.imports.filter((i) => i.startsWith("packages/client/src/"));
    const reaches = fileReach(p);
    const wrong = importsOk(f, f.decls);
    const s: Sorted = { source: p, lines: f.lines, reaches, verdict: "rule", note: "", subject: subjects.map((x) => x.replace("packages/client/src/", "")).join(", ") };
    const outside = Object.entries(reaches).filter(([t]) => t !== "node" && t !== "net"); // tests read files of the repository (port/guide.md, Tests)
    if (wrong.length === 0 && outside.length === 0) {
      s.target = targetsOf(p, "");
      s.note = "tests translated files";
    } else {
      s.verdict = "dropped";
      const owners = subjects.map((x) => sorted.get(x)).filter((x): x is Sorted => !!x && x.verdict !== "rule");
      const mod = owners.find((o) => o.verdict === "unreal")?.module;
      s.note = mod ? `tests what the ${mod} module replaces (${owners.map((o) => o.source.replace("packages/client/src/", "")).join(", ")}); its numbers are in the module's design` : wrong.length > 0 ? `tests what is not translated: ${wrong[0]}` : `needs the browser: ${outside.map(([t, w]) => `${t} (${w})`).join("; ")}`;
    }
    sorted.set(p, s);
  }

  // A row that matches nothing is a note, not a failure: the table covers the client of `next` and of `port`.
  for (const r of rows) if (!used.has(r)) console.error(`note: decisions.tsv:${r.line}: "${r.pattern}" matches no file${ref ? ` on ${ref}` : " in the working tree"}`);

  // One namespace (cl::client): names two translated files export collide. The file deeper in the tree writes its
  // name with its directory in front, as the manifest does for league.
  const exporters = new Map<string, string[]>();
  const exportedOf = (s: Sorted): string[] => {
    const f = files.get(s.source);
    if (!f) return [];
    if (s.verdict === "rule") return f.decls.filter((d) => d.exported && d.kind !== "module").map((d) => d.name);
    return [];
  };
  for (const s of sorted.values()) {
    if (s.source.includes("/test/")) continue;
    for (const n of exportedOf(s)) (exporters.get(n) ?? exporters.set(n, []).get(n)!).push(s.source);
    for (const l of s.lifts ?? []) for (const n of [...l.names, ...l.along]) (exporters.get(n) ?? exporters.set(n, []).get(n)!).push(`${s.source}`);
  }
  for (const [name, owners] of exporters) {
    const unique = [...new Set(owners)];
    if (unique.length < 2) continue;
    unique.sort((a, b) => a.split("/").length - b.split("/").length || (a < b ? -1 : 1));
    for (const o of unique.slice(1)) {
      const dir = o.split("/").slice(-2, -1)[0];
      const sameDir = o.split("/").slice(0, -1).join("/") === unique[0].split("/").slice(0, -1).join("/");
      const where = sameDir ? o.split("/").pop()!.replace(/\.ts$/, "") : dir;
      const renamed = /^[a-z]/.test(name) ? where + name[0].toUpperCase() + name.slice(1) : where[0].toUpperCase() + where.slice(1) + name;
      const s = sorted.get(o)!;
      (s.renames ??= {})[name] = renamed;
    }
  }

  if (errors.length > 0) {
    for (const e of errors) console.error(e);
    console.error(`${errors.length} decisions do not hold`);
    if (check) return 1;
  }
  if (check) {
    console.log(`ok: ${sorted.size} files sorted`);
    return errors.length > 0 ? 1 : 0;
  }
  const out = outAt >= 0 ? args[outAt + 1] : join(REPO, "port", "client");
  mkdirSync(out, { recursive: true });
  const list = [...sorted.values()].sort((a, b) => (a.source < b.source ? -1 : 1));
  writeFileSync(join(out, "sorting.json"), JSON.stringify({ generated_by: "port/client/sort.ts", ref: ref ?? "working tree", files: list }, null, 1) + "\n");
  writeFileSync(join(out, "sorting.md"), report(list, ref, errors));
  console.log(`${list.length} files sorted into ${join(out, "sorting.json")} and sorting.md${errors.length ? `; ${errors.length} decisions do not hold` : ""}`);
  return errors.length > 0 ? 1 : 0;
}

function report(list: Sorted[], ref: string | null, errors: string[]): string {
  const short = (p: string) => p.replace("packages/client/", "");
  const count = (pred: (s: Sorted) => boolean) => list.filter(pred);
  const lines = (xs: Sorted[]) => xs.reduce((a, s) => a + s.lines, 0);
  const src = (s: Sorted) => s.source.startsWith("packages/client/src/");
  const out: string[] = [];
  out.push("# The browser client, sorted for the port");
  out.push("");
  out.push(`Written by \`node port/client/sort.ts${ref ? ` --ref ${ref}` : ""}\` from \`port/client/decisions.tsv\` and what every file imports; do not edit by hand.`);
  out.push(`Client as on ${ref ?? "the working tree"}; designs as on this branch.`);
  out.push("");
  out.push("| | files of src | lines | files of test | lines |");
  out.push("|---|---|---|---|---|");
  for (const v of ["rule", "new", "unreal", "dropped"] as const) {
    const a = count((s) => src(s) && s.verdict === v);
    const b = count((s) => !src(s) && s.verdict === v);
    out.push(`| ${v} | ${a.length} | ${lines(a)} | ${b.length} | ${lines(b)} |`);
  }
  const lifted = count((s) => (s.lifts ?? []).length > 0);
  out.push(`| of these with declarations lifted out | ${lifted.length} | | | |`);
  out.push("");
  out.push("`rule`: translated by the guide's rules (target below `native/client/`, tests below `native/tests/client/`). `new`: its logic is written anew in `native/client` (`port/design/port-client.md`). `unreal`: replaced by a module of `unreal/Cyberlane` (its design is named). `dropped`: only the browser needed it.");
  out.push("");
  if (errors.length > 0) {
    out.push("## Decisions that do not hold");
    out.push("");
    for (const e of errors) out.push(`- ${e}`);
    out.push("");
  }
  out.push("## Finding: replaced by an Unreal module, but no design names the file");
  out.push("");
  out.push("A module is written from its design and nothing else; what these files do is in no design yet. A file whose directory a design names is marked so.");
  out.push("");
  const uncovered = count((s) => s.verdict === "unreal" && (s.designs ?? []).length === 0 && !s.source.endsWith(".css"));
  const byModule = new Map<string, Sorted[]>();
  for (const s of uncovered) (byModule.get(s.module!) ?? byModule.set(s.module!, []).get(s.module!)!).push(s);
  for (const [mod, xs] of [...byModule].sort()) {
    out.push(`- **${mod}** (${xs.length} files, ${lines(xs)} lines): ` + xs.map((s) => `\`${short(s.source)}\`${(s.designsByDirectory ?? []).length ? " (dir)" : ""}`).join(", "));
  }
  const css = count((s) => s.verdict === "unreal" && (s.designs ?? []).length === 0 && s.source.endsWith(".css"));
  if (css.length) out.push(`- style sheets no design names: ${css.map((s) => `\`${short(s.source)}\``).join(", ")}`);
  out.push("");
  out.push("## Lifted out of files that draw");
  out.push("");
  for (const s of lifted) for (const l of s.lifts!) out.push(`- \`${short(s.source)}\` -> \`${l.target[0].replace(/\.h$/, "")}\`: ${l.names.join(", ")}${l.along.length ? ` (with ${l.along.join(", ")})` : ""}`);
  out.push("");
  out.push("## Written anew in native/client");
  out.push("");
  const into = new Map<string, string[]>();
  for (const s of list) for (const t of s.into ?? []) (into.get(t) ?? into.set(t, []).get(t)!).push(short(s.source));
  for (const [t, from] of [...into].sort()) out.push(`- \`${t}\` <- ${from.map((x) => `\`${x}\``).join(", ")}`);
  out.push("");
  out.push("## Names that collide in namespace cl::client");
  out.push("");
  const renamed = count((s) => s.renames !== undefined);
  if (renamed.length === 0) out.push("None.");
  for (const s of renamed) for (const [a, b] of Object.entries(s.renames!)) out.push(`- \`${a}\` of \`${short(s.source)}\` is written \`${b}\``);
  out.push("");
  out.push("## Every file");
  out.push("");
  out.push("| file | lines | verdict | where | reaches | why |");
  out.push("|---|---|---|---|---|---|");
  for (const s of list) {
    const where = s.verdict === "rule" ? s.target![0].replace(/\.(h|cpp)$/, "") : s.verdict === "unreal" ? `${s.module}${s.designs?.length ? `: ${s.designs.map((d) => d.replace("docs/unreal/modules/", "")).join(", ")}` : ""}` : "";
    const extra = [...(s.lifts ?? []).map((l) => `lift ${l.names.length} -> ${l.target[0].replace(/^native\/client\//, "").replace(/\.h$/, "")}`), ...(s.into ?? []).map((t) => `new -> ${t.replace(/^native\/client\//, "")}`)].join("; ");
    const reach = TAINTS.filter((t) => s.reaches[t] !== undefined).join(",") || "-";
    out.push(`| \`${short(s.source)}\` | ${s.lines} | ${s.verdict} | ${[where, extra].filter(Boolean).join("; ")} | ${reach} | ${s.note.replace(/\|/g, "/")} |`);
  }
  out.push("");
  return out.join("\n");
}

process.exit(main());
