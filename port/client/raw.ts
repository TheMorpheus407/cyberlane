// The reading half alone, for looking at it: one line per file with the taints it reaches, and per file that is
// not clean its declarations that are. Usage: node port/client/raw.ts [--ref <git ref>] [--decls]
import { analyseFile, closure, sourceOf, type FileInfo } from "./lib/analyse.ts";

const args = process.argv.slice(2);
const refAt = args.indexOf("--ref");
const src = sourceOf(refAt >= 0 ? args[refAt + 1] : null);
const files = new Map<string, FileInfo>();
for (const p of [...src.list("packages/client/src/"), ...src.list("packages/client/test/")]) if (p.endsWith(".ts") && !p.endsWith(".d.ts")) files.set(p, analyseFile(src, p));
const { taints } = closure(files);
for (const f of files.values()) {
  const all = new Set<string>();
  for (const d of f.decls) for (const t of Object.keys(taints.get(`${f.path}#${d.name}`) ?? {})) all.add(t);
  const clean = f.decls.filter((d) => Object.keys(taints.get(`${f.path}#${d.name}`) ?? {}).length === 0 && d.kind !== "module");
  console.log(`${f.path.replace("packages/client/", "")}\t${f.lines}\t${[...all].sort().join(",") || "-"}\t${clean.length}/${f.decls.length}`);
  if (args.includes("--decls") && all.size > 0) for (const d of clean) console.log(`    ${d.exported ? "export " : ""}${d.kind} ${d.name} (${d.lines})`);
}
const whyAt = args.indexOf("--why");
if (whyAt >= 0) {
  for (const p of args.slice(whyAt + 1)) {
    const f = files.get(p.startsWith("packages/") ? p : `packages/client/${p}`);
    if (!f) continue;
    console.log(`== ${f.path}`);
    for (const d of f.decls) console.log(`  ${d.name}: own ${JSON.stringify(d.own)} reach ${JSON.stringify(taints.get(`${f.path}#${d.name}`))}`);
  }
}
