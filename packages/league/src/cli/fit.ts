// node packages/league/src/cli/fit.ts --out <directory> --coef burstIntegrity,regenPerPoint,... [--panel a.json,b.json]
//      [--map backstreet --mode 1v1] [--seeds 1-2] [--sweeps 3] [--step 2] [--span 4] [--anchor 0.001] [--jobs 8]
//      [--scan name=v1,v2,v3] [--set name=value,...]
//
// Sets several coefficients of the price function together (meta/fit.ts): the panel plays a round robin with
// the TypeScript tactic under a vector of coefficients, and a coordinate search moves the vector until no
// member wins or loses much against the rest. The panel is the ten example scripts with their purchase orders
// for the prices in force, plus the builds of --panel (a search's top.json, the finds.json of `npm run meta`, a
// list of { name, build } or { name: build }); builds of one family share the weight of one member.
//
// --scan plays the panel at each of the given values of one coefficient, everything else as it is (or as --set
// says), and prints every member's rate: the dose-response curve of that coefficient on this panel.
//
// Nothing is written into content/: the output is fit.txt and fit.json in --out, and a line to paste into
// CYBERLANE_PRICING. A fitted vector is a proposal; see the note at the end of the report.
// At most twelve matches at once. Exit code: 0 done, 1 error.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { BuildSpec } from "@cyberlane/botclient";
import { intOption, parseArgs, seedList } from "../args.ts";
import { loadContent } from "../content.ts";
import { codeFingerprint, scriptType } from "../scriptLeague.ts";
import { createPool } from "../search/pool.ts";
import { coefficientOverrides, previewFor } from "../search/setup.ts";
import type { Evaluation, FitOptions, PanelMember, ScriptMember } from "../meta/fit.ts";
import { evaluatePanel, evaluatePanelInScriptPlay, fitCoefficients, formatFit } from "../meta/fit.ts";
import { createLuaPool } from "../meta/luaPool.ts";
import type { BuildBook } from "../scripts.ts";
import { GENERIC_PREFIX } from "../scripts.ts";
import { familyAt } from "../meta/loop.ts";
import { PLAYSTYLES, loadKits, orderFor, readOrderFile, specOf } from "../meta/playstyles.ts";

function readBuilds(file: string): { name: string; build: BuildSpec }[] {
  const raw = JSON.parse(readFileSync(file, "utf8")) as unknown;
  if (Array.isArray(raw)) return raw as { name: string; build: BuildSpec }[];
  const o = raw as Record<string, unknown>;
  if (Array.isArray(o.strong)) return o.strong as { name: string; build: BuildSpec }[];
  return Object.keys(o)
    .filter((name) => name !== "note" && typeof o[name] === "object")
    .map((name) => ({ name, build: o[name] as BuildSpec }));
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const out = args.options.out;
  if (!out) throw new Error("--out <directory> is required");
  mkdirSync(out, { recursive: true });
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const content = loadContent(mapId, modeId);
  const preview = previewFor(mapId, modeId);
  const budget = intOption(args, "budget", mapId === "district" ? 2500 : 4500);
  const kits = await loadKits();
  const file = readOrderFile();
  const panel: PanelMember[] = PLAYSTYLES.map((name) => ({ name, build: { ...specOf(name, orderFor(file, content.mode.teamSize, name), kits[name]), dodge: true }, weight: 1 }));
  const added: { name: string; build: BuildSpec; family: string }[] = [];
  for (const path of (args.options.panel ?? "").split(",").filter((p) => p.length > 0)) {
    for (const t of readBuilds(path)) {
      if (!t.build || panel.some((m) => m.name === t.name) || added.some((m) => m.name === t.name)) continue;
      const build: BuildSpec = { ...t.build, name: t.name, dodge: true };
      added.push({ name: t.name, build, family: familyAt(preview, build, budget).key });
    }
  }
  // Builds of one family share one member's weight.
  for (const a of added) panel.push({ name: a.name, build: a.build, weight: 1 / added.filter((x) => x.family === a.family).length });
  const fixed = coefficientOverrides(args.options.set) ?? {};
  const o: FitOptions = {
    map: mapId,
    mode: modeId,
    seeds: seedList(args.options.seeds ?? (mapId === "district" ? "1" : "1-2")),
    maxMinutes: mapId === "district" ? 60 : 40,
    start: {},
    span: args.options.span ? Number(args.options.span) : 4,
    step: args.options.step ? Number(args.options.step) : 2,
    sweeps: intOption(args, "sweeps", 3),
    anchor: args.options.anchor ? Number(args.options.anchor) : 0.001,
  };
  // --script-play: the round robin is played by the scripts themselves (the example scripts with their orders
  // from content/scripts/common/orders.lua, the builds of --panel by the generic script). Slower by a factor of
  // about fifteen, and the real yardstick: the TypeScript tactic plays some builds worse than their scripts do.
  const scriptPlay = args.options["script-play"] !== undefined;
  const jobs = Math.max(1, Math.min(12, intOption(args, "jobs", 8)));
  const pool = scriptPlay ? null : createPool({ workers: jobs, journal: join(out, `fit-${mapId}.ts-${codeFingerprint().slice(0, 10)}.journal.jsonl`) });
  const members: ScriptMember[] = panel.map((m) => ({ name: m.name, type: PLAYSTYLES.includes(m.name) ? scriptType(m.name) : GENERIC_PREFIX + m.name, weight: m.weight }));
  const book: BuildBook = {};
  for (const a of added) book[a.name] = a.build;
  const luaJournal = join(out, `fit-${mapId}.lua.journal.jsonl`);
  const evaluate = (values: Record<string, number>, options: FitOptions): Promise<Evaluation> =>
    pool ? evaluatePanel(pool, panel, values, options) : evaluatePanelInScriptPlay(() => createLuaPool({ processes: jobs, journal: luaJournal, maxMinutes: options.maxMinutes }), members, book, values, options);
  const how = scriptPlay ? "script play" : "TypeScript tactic";
  const started = Number(process.hrtime.bigint()) / 1e9;
  const pct = (x: number): string => (x * 100).toFixed(0).padStart(3) + " %";
  if (args.options.scan) {
    const eq = args.options.scan.indexOf("=");
    const name = args.options.scan.slice(0, eq);
    const values = args.options.scan.slice(eq + 1).split(",").map(Number);
    const now = preview.coefficient(name);
    const rows: { value: number; rates: number[]; spread: number }[] = [];
    for (const v of values) {
      const e = await evaluate({ ...fixed, [name]: v }, { ...o, start: { ...fixed, [name]: v } });
      rows.push({ value: v, rates: e.rates, spread: e.spread });
      process.stderr.write(`${name} = ${v}: distance from one half ${(Math.sqrt(e.spread) * 100).toFixed(1)} points\n`);
    }
    if (pool) await pool.close();
    const lines = [`${mapId} ${modeId}: the panel's rates by ${name} (in content: ${now}); ${how}, seeds ${o.seeds.join(", ")} with swapped sides${Object.keys(fixed).length > 0 ? `; set: ${JSON.stringify(fixed)}` : ""}`];
    lines.push(["member".padEnd(22)].concat(values.map((v) => String(v).padStart(8))).join(" "));
    panel.forEach((m, i) => lines.push([m.name.padEnd(22)].concat(rows.map((r) => pct(r.rates[i]).padStart(8))).join(" ")));
    lines.push(["distance (points)".padEnd(22)].concat(rows.map((r) => (Math.sqrt(r.spread) * 100).toFixed(1).padStart(8))).join(" "));
    const text = lines.join("\n");
    console.log(text);
    writeFileSync(join(out, `scan-${name}-${mapId}.txt`), text + "\n");
    return 0;
  }
  const names = (args.options.coef ?? "").split(",").filter((n) => n.length > 0);
  if (names.length === 0) throw new Error("--coef name[,name...] is required (or --scan name=v1,v2)");
  for (const name of names) o.start[name] = fixed[name] ?? preview.coefficient(name);
  const result = await fitCoefficients(
    pool,
    panel,
    o,
    (t, best) => {
      process.stderr.write(`[${(Number(process.hrtime.bigint()) / 1e9 - started).toFixed(0)} s] sweep ${t.sweep + 1} ${t.coefficient}: ${t.tried.map((x) => `${x.value} -> ${(Math.sqrt(x.spread) * 100).toFixed(1)}`).join(", ")}; kept ${t.kept}; distance now ${(Math.sqrt(best.spread) * 100).toFixed(1)}\n`);
    },
    scriptPlay ? (values) => evaluate(values, o) : undefined,
  );
  if (pool) await pool.close();
  const elapsed = Number(process.hrtime.bigint()) / 1e9 - started;
  const changed: Record<string, number> = {};
  for (const name of names) if (result.best.values[name] !== o.start[name]) changed[name] = result.best.values[name];
  const text = formatFit(result, panel).replace("round robin with the TypeScript tactic", `round robin, ${how}`) + `\n\nCYBERLANE_PRICING='${JSON.stringify(changed)}'\n${result.evaluations} vectors of ${result.start.matches} matches, ${elapsed.toFixed(0)} s.`;
  console.log(text);
  writeFileSync(join(out, `fit-${mapId}.txt`), text + "\n");
  writeFileSync(join(out, `fit-${mapId}.json`), JSON.stringify(result, null, 1) + "\n");
  return 0;
}

main().then(
  (code) => {
    process.exitCode = code;
  },
  (err: unknown) => {
    console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
    process.exitCode = 1;
  },
);
