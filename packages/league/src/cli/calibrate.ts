// node packages/league/src/cli/calibrate.ts --coef structureValue --values 1,2,3,4 --family control
//      [--map backstreet --mode 1v1] [--rounds 3] [--set other=value,...] [--jobs 8] [--journal file.jsonl]
// Sets one coefficient of the price function from data: for each value, a family of builds whose price hangs
// on that coefficient plays the reference group (every build priced with the same value), and the table shows
// the family's win rate. The value at which the family wins half of its matches is the one at which its price
// fits its strength. Families: `control` (Augments only), or registered builds by name (`burst,zone`), or
// `file:<top.json of a search>` (its strong builds).
import { readFileSync } from "node:fs";
import { BUILDS } from "@cyberlane/botclient";
import { intOption, parseArgs } from "../args.ts";
import { evaluateMany } from "../search/evaluate.ts";
import { augmentGenome, fromBuildSpec } from "../search/genome.ts";
import type { TeamSpec } from "../search/jobs.ts";
import { createPool } from "../search/pool.ts";
import { CONTROL_PLANS, teamOf } from "../search/search.ts";
import { coefficientOverrides, evaluationDefaults } from "../search/setup.ts";
import { wilson } from "../search/stats.ts";

function family(spec: string): TeamSpec[] {
  if (spec === "control") return CONTROL_PLANS.map((plan, i) => teamOf(`control-${i + 1}`, augmentGenome(plan)));
  if (spec.startsWith("file:")) return (JSON.parse(readFileSync(spec.slice(5), "utf8")) as { strong: TeamSpec[] }).strong;
  return spec.split(",").map((name) => {
    if (!BUILDS[name]) throw new Error(`unknown build "${name}"`);
    return teamOf(name, fromBuildSpec(BUILDS[name]));
  });
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const coef = args.options.coef;
  if (!coef || !args.options.values) throw new Error("--coef <name> and --values a,b,c are required");
  const values = args.options.values.split(",").map(Number);
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const teams = family(args.options.family ?? "control");
  const fixed = coefficientOverrides(args.options.set) ?? {};
  const rounds = intOption(args, "rounds", 3);
  const pool = createPool({ workers: intOption(args, "jobs", 8), journal: args.options.journal });
  console.log(`${coef} on ${mapId} ${modeId}: ${teams.length} builds against the reference group, ${rounds} rounds each`);
  console.log([coef.padEnd(18), ...teams.map((t) => t.name.slice(0, 10).padStart(11)), "family".padStart(9), "interval".padStart(14)].join(" "));
  for (const value of values) {
    const d = evaluationDefaults(mapId, modeId);
    // No early stopping: every value gets the same matches, so the rows can be compared.
    const o = { ...d.evaluation, minRounds: rounds, maxRounds: rounds, coefficients: { ...fixed, [coef]: value } };
    const evals = await evaluateMany(pool, teams, o);
    let wins = 0;
    let games = 0;
    for (const e of evals) {
      wins += e.wins;
      games += e.games;
    }
    const ci = wilson(wins, games);
    console.log([String(value).padEnd(18), ...evals.map((e) => `${(e.rate * 100).toFixed(0)} %`.padStart(11)), `${((wins / games) * 100).toFixed(0)} %`.padStart(9), `${(ci.low * 100).toFixed(0)} to ${(ci.high * 100).toFixed(0)} %`.padStart(14)].join(" "));
  }
  await pool.close();
  console.log(`${pool.stats.played} matches played (${pool.stats.cpuSeconds.toFixed(0)} s of simulation), ${pool.stats.fromJournal} from the journal`);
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
