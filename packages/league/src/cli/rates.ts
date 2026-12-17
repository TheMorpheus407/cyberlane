// node packages/league/src/cli/rates.ts --map backstreet --mode 1v1 --seeds 1-4 [--builds poke,burst]
//      [--field file.json] [--jobs 8] [--journal file.jsonl] [--out file.json]
// Plays the builds against each other with telemetry and prints what players reach per minute: attacks landed
// by class of target, Program hits, last hits, metres walked, Integrity lost. These are the numbers behind the
// availability coefficients of content/pricing.json.
import { readFileSync, writeFileSync } from "node:fs";
import { BUILD_NAMES } from "@cyberlane/botclient";
import { intOption, parseArgs, seedList } from "../args.ts";
import { formatRates, measureRates } from "../rates.ts";
import type { TeamSpec } from "../search/jobs.ts";
import { createPool } from "../search/pool.ts";
import { coefficientOverrides } from "../search/setup.ts";

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const names = args.options.builds !== undefined ? args.options.builds.split(",") : BUILD_NAMES;
  const teams: TeamSpec[] = names.filter((n) => n.length > 0).map((name) => ({ name }));
  if (args.options.field) for (const t of JSON.parse(readFileSync(args.options.field, "utf8")) as TeamSpec[]) teams.push(t);
  const pool = createPool({ workers: intOption(args, "jobs", 8), journal: args.options.journal });
  const result = await measureRates(pool, { map: mapId, mode: modeId, seeds: seedList(args.options.seeds ?? "1-4"), teams, maxMinutes: mapId === "district" ? 60 : 40, coefficients: coefficientOverrides(args.options.set) });
  await pool.close();
  console.log(formatRates(result));
  console.log(`${pool.workers} worker threads, ${pool.stats.played} matches played (${pool.stats.cpuSeconds.toFixed(0)} s of simulation), ${pool.stats.fromJournal} from the journal`);
  if (args.options.out) writeFileSync(args.options.out, JSON.stringify(result, null, 2) + "\n");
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
