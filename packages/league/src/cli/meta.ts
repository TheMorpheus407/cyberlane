// node packages/league/src/cli/meta.ts --out <directory> [--map backstreet --mode 1v1] [--passes 5] [--jobs 8]
//      [--seeds 1-20] [--confirm-seeds 1-5] [--join 0.55] [--candidates 5] [--add <builds.json>]
//      [--generations 6] [--population 40] [--search-seed 1] [--budget 4500] [--variant <words>] [--table-only]
//
// The yardstick of a balance round (from round 2 on): a population of ways to play, its table in
// script play, the stable mixture of that table (the equilibrium of the symmetric zero-sum game), and a search
// that tries to beat the mixture. What the search finds and the generic script confirms joins the population,
// and the mixture is computed again, until nothing beats it clearly or --passes is reached (meta/loop.ts).
//
// The population starts with the ten example scripts, each with its purchase order for the prices in force
// (`npm run orders`), and with the builds of --add (a search's top.json, a list of { name, build } or
// { name: build }), played by the generic script. --variant gives every example script that variant
// (handorder: the orders as written; olddodge: the dodger before it read classes).
//
// Writes into the output directory: report.txt (also printed), result.json (every pass: members, table,
// mixture, confirmations), finds.json (the builds that joined, for --add of a later run), and two journals;
// the same command again continues an interrupted run and, once done, prints the same report from the journals.
// At most twelve matches at once (--jobs, default eight). Exit code: 0 done, 2 a match did not end or a script was halted, 1 error.
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { BuildSpec } from "@cyberlane/botclient";
import { intOption, parseArgs, seedList } from "../args.ts";
import { loadContent } from "../content.ts";
import { codeFingerprint, scriptType } from "../scriptLeague.ts";
import { GENERIC_PREFIX } from "../scripts.ts";
import { createPool } from "../search/pool.ts";
import { previewFor } from "../search/setup.ts";
import type { Member } from "../meta/loop.ts";
import { familyAt, formatMeta, metaDefaults, runMeta } from "../meta/loop.ts";
import { createLuaPool } from "../meta/luaPool.ts";
import { HAND_ORDERS, PLAYSTYLES, loadKits, orderFor, readOrderFile, specOf } from "../meta/playstyles.ts";
import { mixtureSearchDefaults } from "../meta/search.ts";

/** Builds of a file: a search's top.json ({ strong }), a list of { name, build }, or { name: build }. */
function readBuilds(file: string): { name: string; build: BuildSpec }[] {
  const raw = JSON.parse(readFileSync(file, "utf8")) as unknown;
  if (Array.isArray(raw)) return raw as { name: string; build: BuildSpec }[];
  const o = raw as Record<string, unknown>;
  if (Array.isArray(o.strong)) return o.strong as { name: string; build: BuildSpec }[];
  return Object.keys(o).map((name) => ({ name, build: o[name] as BuildSpec }));
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const out = args.options.out;
  if (!out) throw new Error("--out <directory> is required: the journals there make the run resumable");
  mkdirSync(out, { recursive: true });
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const content = loadContent(mapId, modeId);
  const preview = previewFor(mapId, modeId);
  const jobs = Math.max(1, Math.min(12, intOption(args, "jobs", 8)));
  const search = mixtureSearchDefaults(mapId, modeId);
  search.generations = intOption(args, "generations", search.generations);
  search.population = intOption(args, "population", search.population);
  const o = metaDefaults(mapId, modeId, search);
  if (args.options.seeds) o.seeds = seedList(args.options.seeds);
  if (args.options["confirm-seeds"]) o.confirmSeeds = seedList(args.options["confirm-seeds"]);
  if (args.options["verify-seeds"]) o.verifySeeds = seedList(args.options["verify-seeds"]);
  o.passes = intOption(args, "passes", o.passes);
  o.candidates = intOption(args, "candidates", o.candidates);
  o.budget = intOption(args, "budget", o.budget);
  o.searchSeed = intOption(args, "search-seed", o.searchSeed);
  if (args.options.join) o.join = Number(args.options.join);
  if (args.options["table-only"] !== undefined) o.tableOnly = true;
  const variant = args.options.variant;
  const hand = variant !== undefined && variant.split("+").includes("handorder");

  const kits = await loadKits();
  const file = readOrderFile();
  const members: Member[] = PLAYSTYLES.map((name) => {
    // What the script buys: its order for this team size, or the order it was written with.
    const order = hand ? HAND_ORDERS[name] : orderFor(file, content.mode.teamSize, name);
    const build = specOf(name, order, kits[name]);
    return { name, type: scriptType(name) + (variant ? ":" + variant : ""), build, origin: "example script", family: familyAt(preview, build, o.budget) };
  });
  if (args.options.add) {
    for (const file of args.options.add.split(",")) {
      for (const t of readBuilds(file)) {
        if (!t.build || members.some((m) => m.name === t.name)) continue;
        const build: BuildSpec = { ...t.build, name: t.name };
        members.push({ name: t.name, type: GENERIC_PREFIX + t.name, build, origin: `added from ${file}`, family: familyAt(preview, build, o.budget) });
      }
    }
  }
  const lua = createLuaPool({ processes: jobs, journal: join(out, "lua.journal.jsonl"), maxMinutes: o.search.maxMinutes });
  const ts = createPool({ workers: jobs, journal: join(out, `ts-${codeFingerprint().slice(0, 10)}.journal.jsonl`) });
  const started = Number(process.hrtime.bigint()) / 1e9;
  const log = (line: string): void => {
    process.stderr.write(`[${(Number(process.hrtime.bigint()) / 1e9 - started).toFixed(0)} s] ${line}\n`);
  };
  const result = await runMeta(lua, ts, preview, members, o, log);
  await lua.close();
  await ts.close();
  const elapsed = Number(process.hrtime.bigint()) / 1e9 - started;
  const text =
    formatMeta(result) +
    `\n\n${lua.stats.played} matches in script play and ${ts.stats.played} with the TypeScript tactic in this run (${lua.stats.fromJournal} and ${ts.stats.fromJournal} from the journals); ${lua.stats.gameMinutes.toFixed(0)} and ${ts.stats.gameMinutes.toFixed(0)} game minutes; ${elapsed.toFixed(0)} s on ${jobs} workers.`;
  console.log(text);
  writeFileSync(join(out, "report.txt"), text + "\n");
  writeFileSync(join(out, "result.json"), JSON.stringify({ options: result.options, passes: result.passes.map((p) => ({ ...p, confirmations: p.confirmations.map((c) => ({ ...c, build: undefined })) })) }) + "\n");
  // The builds that joined, and every build that was confirmed, by name: for --add of a later run.
  const finds: Record<string, BuildSpec> = { ...result.book };
  const confirmed: Record<string, BuildSpec> = {};
  for (const p of result.passes) for (const c of p.confirmations) confirmed[c.id] = c.build;
  writeFileSync(join(out, "finds.json"), JSON.stringify(finds, null, 1) + "\n");
  writeFileSync(join(out, "confirmed.json"), JSON.stringify(confirmed, null, 1) + "\n");
  if (!existsSync(join(out, "report.txt"))) throw new Error("the report was not written");
  return result.passes.some((p) => p.problems.length > 0) ? 2 : 0;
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
