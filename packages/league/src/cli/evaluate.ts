// node packages/league/src/cli/evaluate.ts --in runs/search-1/top.json [--which strong|weak] [--map district]
//      [--rounds 2] [--jobs 8] [--journal file.jsonl] [--set name=value,...] [--markdown] [--out file.json]
// Measures the builds of a search's top.json again against the reference group: on another map, with more
// rounds, or (run from a later commit) under a changed price function. Prints one row per build: win rate with
// its interval, the price in play, and the price at the budget. Exit code: 0 done, 1 error.
import { readFileSync, writeFileSync } from "node:fs";
import type { BuildSpec } from "@cyberlane/botclient";
import { intOption, parseArgs } from "../args.ts";
import { evaluateMany } from "../search/evaluate.ts";
import { buildAt, describeGenome, fromBuildSpec } from "../search/genome.ts";
import type { TeamSpec } from "../search/jobs.ts";
import { createPool } from "../search/pool.ts";
import { coefficientOverrides, evaluationDefaults, previewFor } from "../search/setup.ts";
import { wilson } from "../search/stats.ts";

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  if (!args.options.in) throw new Error("--in <top.json> is required");
  const file = JSON.parse(readFileSync(args.options.in, "utf8")) as { strong: TeamSpec[]; weak: TeamSpec[] };
  const teams = args.options.which === "weak" ? file.weak : file.strong;
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const d = evaluationDefaults(mapId, modeId);
  const coefficients = coefficientOverrides(args.options.set);
  const rounds = intOption(args, "rounds", mapId === "district" ? 1 : 3);
  const o = { ...d.evaluation, minRounds: rounds, maxRounds: rounds, coefficients };
  const preview = previewFor(mapId, modeId, coefficients);
  const pool = createPool({ workers: intOption(args, "jobs", 8), journal: args.options.journal });
  const started = process.hrtime.bigint();
  const evals = await evaluateMany(pool, teams, o);
  await pool.close();
  const elapsed = Number(process.hrtime.bigint() - started) / 1e9;
  const md = args.options.markdown !== undefined;
  console.log(`${mapId} ${modeId}: ${teams.length} builds against the reference group, ${rounds} round(s), ${evals[0]?.games ?? 0} matches each; ${pool.stats.played} matches played in ${elapsed.toFixed(0)} s (${pool.stats.cpuSeconds.toFixed(0)} s of simulation), ${pool.stats.fromJournal} from the journal`);
  console.log(md ? "| build | wins | rate | 90 % interval | P(E) in play | P(E) at the budget |\n|---|---|---|---|---|---|" : ["build".padEnd(10), "wins".padStart(9), "rate".padStart(6), "interval".padStart(13), "  P(E) in play".padEnd(30), "at budget"].join(" "));
  let over = 0;
  evals.forEach((e, i) => {
    const ci = wilson(e.wins, e.games, 1.64);
    const at = buildAt(fromBuildSpec(teams[i].build as BuildSpec), d.budget, preview);
    if (e.rate > 0.65) over++;
    const cells = [e.name, `${e.wins}/${e.games}`, `${(e.rate * 100).toFixed(0)} %`, `${(ci.low * 100).toFixed(0)} to ${(ci.high * 100).toFixed(0)} %`, e.priceAt.map((p) => p.toFixed(0)).join(" / "), String(at.price)];
    console.log(md ? `| ${cells.join(" | ")} |` : [cells[0].padEnd(10), cells[1].padStart(9), cells[2].padStart(6), cells[3].padStart(13), ("  " + cells[4]).padEnd(30), cells[5]].join(" "));
  });
  const mean = evals.reduce((s, e) => s + e.rate, 0) / Math.max(1, evals.length);
  console.log(`mean win rate ${(mean * 100).toFixed(0)} %; ${over} of ${evals.length} builds above 65 %`);
  if (args.options.verbose !== undefined) teams.forEach((t) => console.log(`${t.name}\n${describeGenome(fromBuildSpec(t.build as BuildSpec))}`));
  if (args.options.out) writeFileSync(args.options.out, JSON.stringify(evals.map((e) => ({ name: e.name, games: e.games, wins: e.wins, rate: e.rate, priceAt: e.priceAt, refPriceAt: e.refPriceAt, minutes: e.minutes })), null, 1) + "\n");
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
