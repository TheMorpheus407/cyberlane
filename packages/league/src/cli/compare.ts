// node packages/league/src/cli/compare.ts --map backstreet --mode 1v1 --seeds 1-10 [--builds poke,burst]
//      [--samples 3,6,9,12] [--jobs 8] [--journal file.jsonl] [--out file.json] [--markdown]
//      [--set stunPerSecond=140,droneValue=0.1] [--field file.json]
// Plays every build against every other over the seeds, with the sides swapped, and prints the table of win
// rates and build prices. Matches run on up to eight worker threads; with --journal the run can be interrupted
// and continued. --set replaces coefficients of content/pricing.json for this run. --field adds the builds of a
// file written by the search (a list of { name, build }). Exit code: 0 every match ended, 2 some match hit the
// safety limit, 1 error.
import { readFileSync, writeFileSync } from "node:fs";
import { BUILD_NAMES } from "@cyberlane/botclient";
import { intOption, parseArgs, seedList } from "../args.ts";
import { formatComparison, outliers } from "../compare.ts";
import { compareWithPool, markdownComparison } from "../compare-pool.ts";
import type { TeamSpec } from "../search/jobs.ts";
import { createPool } from "../search/pool.ts";
import { referenceGroup } from "../search/search.ts";
import { coefficientOverrides } from "../search/setup.ts";

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const seeds = seedList(args.options.seeds ?? "1-10");
  const names = args.options.builds ? args.options.builds.split(",") : BUILD_NAMES;
  const samples = args.options.samples ? args.options.samples.split(",").map(Number) : mapId === "district" ? [5, 10, 15, 20] : [3, 6, 9, 12];
  // --dodging: every build steps out of what it can (the search's reference group), as prices assume.
  const picked = names.filter((n) => n.length > 0);
  const teams: TeamSpec[] = args.options.dodging !== undefined ? referenceGroup(picked) : picked.map((name) => ({ name }));
  if (args.options.field) for (const t of JSON.parse(readFileSync(args.options.field, "utf8")) as TeamSpec[]) teams.push(t);
  const pool = createPool({ workers: intOption(args, "jobs", 8), journal: args.options.journal });
  let last = 0;
  const result = await compareWithPool(pool, {
    map: mapId,
    mode: modeId,
    seeds,
    teams,
    sampleMinutes: samples,
    coefficients: coefficientOverrides(args.options.set),
    onProgress: (done, total) => {
      // A line of progress every tenth of the way, on stderr so that the table on stdout stays clean.
      const tenth = Math.floor((done * 10) / total);
      if (tenth > last) {
        last = tenth;
        process.stderr.write(`  ${done} of ${total} matches\n`);
      }
    },
  });
  await pool.close();
  console.log(formatComparison(result));
  console.log(`${pool.workers} worker threads, ${pool.stats.played} matches played (${pool.stats.cpuSeconds.toFixed(0)} s of simulation), ${pool.stats.fromJournal} from the journal`);
  console.log("");
  if (args.options.markdown !== undefined) console.log(markdownComparison(result) + "\n");
  const out = outliers(result);
  if (out.length === 0) console.log("no build is more than 15 points away from a win rate of one half");
  for (const o of out) console.log(`outlier: ${o.name} at ${(o.winRate * 100).toFixed(0)} %: ${o.verdict}`);
  if (args.options.out) writeFileSync(args.options.out, JSON.stringify(result, null, 2) + "\n");
  return result.unfinished === 0 ? 0 : 2;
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
