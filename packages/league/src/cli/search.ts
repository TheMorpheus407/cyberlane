// node packages/league/src/cli/search.ts --out runs/search-1 [--seed 1] [--generations 6] [--population 40]
//      [--map backstreet --mode 1v1] [--jobs 8] [--rounds 2-5] [--elites 12] [--fresh 0.25] [--top 20]
//      [--budget 4500] [--set name=value,...] [--confirm-seeds 1-3] [--no-confirm]
// Searches the space of builds for configurations whose win rate does not fit their price, and writes into the
// output directory:
//   journal.jsonl   every match played; start the same command again to continue an interrupted run
//   entries.json    every build measured, with its matches
//   report.txt      ranking, price terms, blocks (also printed)
//   report.json     the same as data
//   top.json        the --top builds of each end as teams, for `evaluate.ts` and for `compare.ts --field`
//   confirm.txt     the --top strongest builds played by the generic script against the ten example scripts
//   confirm.json    the records of those matches (journal: confirm.journal.jsonl)
//
// The search plays with the fast TypeScript tactic against the registered builds: that finds candidates, and
// no more. What counts as a finding is what holds in the confirmation, where each candidate is played by the
// generic script package (content/scripts/bot-generic) against the reference group of the example scripts
// (`scripts.ts confirm`). The step runs after every search unless --no-confirm is given.
// At most twelve matches run at once. Exit code: 0 done, 1 error.
import { spawn } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { intOption, parseArgs } from "../args.ts";
import { createPool } from "../search/pool.ts";
import type { Entry } from "../search/report.ts";
import { analyseEntries, formatReport } from "../search/report.ts";
import { runSearch, teamOf } from "../search/search.ts";
import { coefficientOverrides, evaluationDefaults, previewFor } from "../search/setup.ts";

/** The confirmation: `scripts.ts confirm` on the search's strongest builds, in processes of its own. */
function confirm(out: string, mapId: string, modeId: string, top: number, seeds: string, jobs: number): Promise<{ code: number; text: string }> {
  return new Promise((resolve, reject) => {
    const script = join(dirname(fileURLToPath(import.meta.url)), "scripts.ts");
    const args = [script, "confirm", "--in", join(out, "top.json"), "--top", String(top), "--map", mapId, "--mode", modeId, "--seeds", seeds, "--jobs", String(jobs), "--journal", join(out, "confirm.journal.jsonl"), "--out", join(out, "confirm.json")];
    const child = spawn(process.argv[0], args, { stdio: ["ignore", "pipe", "pipe"] });
    let text = "";
    child.stdout.on("data", (chunk) => {
      text += chunk.toString();
    });
    child.stderr.on("data", (chunk) => process.stderr.write(chunk.toString()));
    child.on("error", reject);
    child.on("close", (code) => resolve({ code: code ?? 1, text }));
  });
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const out = args.options.out;
  if (!out) throw new Error("--out <directory> is required: the journal there makes the run resumable");
  mkdirSync(out, { recursive: true });
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const d = evaluationDefaults(mapId, modeId);
  const coefficients = coefficientOverrides(args.options.set);
  if (coefficients) d.evaluation.coefficients = coefficients;
  if (args.options.rounds) {
    const [lo, hi] = args.options.rounds.split("-").map(Number);
    d.evaluation.minRounds = lo;
    d.evaluation.maxRounds = hi ?? lo;
  }
  const budget = intOption(args, "budget", d.budget);
  const top = intOption(args, "top", 20);
  const preview = previewFor(mapId, modeId, coefficients);
  const pool = createPool({ workers: intOption(args, "jobs", 8), journal: join(out, "journal.jsonl") });
  const started = process.hrtime.bigint();
  const options = {
    seed: intOption(args, "seed", 1),
    generations: intOption(args, "generations", 6),
    population: intOption(args, "population", 40),
    elites: intOption(args, "elites", 12),
    fresh: args.options.fresh ? Number(args.options.fresh) : 0.25,
    evaluation: d.evaluation,
    focus: (args.options.focus ?? "none") as "none" | "credits" | "drawbacks",
    budget,
    margin: 0.1,
  };
  const save = (entries: Entry[]): void => {
    writeFileSync(join(out, "entries.json"), JSON.stringify({ options: { ...options, evaluation: { ...options.evaluation, refs: options.evaluation.refs.map((r) => r.name) } }, entries }) + "\n");
  };
  const entries = await runSearch(pool, preview, options, (p, all) => {
    const elapsed = Number(process.hrtime.bigint() - started) / 1e9;
    process.stderr.write(
      `generation ${p.generation}: ${p.evaluated} builds, ${pool.stats.played} matches played and ${pool.stats.fromJournal} from the journal, ${elapsed.toFixed(0)} s; best ${p.best.map((b) => `${b.id} ${(b.rate * 100).toFixed(0)} % (${b.excess >= 0 ? "+" : ""}${(b.excess * 100).toFixed(0)})`).join(", ")}\n`,
    );
    save(all);
  });
  await pool.close();
  const elapsed = Number(process.hrtime.bigint() - started) / 1e9;
  const report = analyseEntries(entries, preview, { budget, margin: 0.1, z: d.evaluation.z });
  const text =
    formatReport(report, top) +
    `\n\n${pool.workers} worker threads; ${pool.stats.played} matches played in this run (${pool.stats.cpuSeconds.toFixed(0)} s of simulation, ${pool.stats.gameMinutes.toFixed(0)} game minutes), ${pool.stats.fromJournal} taken from the journal; ${elapsed.toFixed(0)} s elapsed.`;
  console.log(text);
  writeFileSync(join(out, "report.txt"), text + "\n");
  writeFileSync(join(out, "report.json"), JSON.stringify(report) + "\n");
  const byId = new Map(entries.map((e) => [e.id, e]));
  const strong = report.findings.slice(0, top).map((f) => teamOf(f.id, (byId.get(f.id) as Entry).genome));
  const weak = report.findings
    .slice(-top)
    .reverse()
    .map((f) => teamOf(f.id, (byId.get(f.id) as Entry).genome));
  writeFileSync(join(out, "top.json"), JSON.stringify({ strong, weak }, null, 1) + "\n");
  save(entries);
  if (args.options["no-confirm"] === undefined) {
    const seeds = args.options["confirm-seeds"] ?? (mapId === "district" ? "1" : "1-3");
    process.stderr.write(`confirmation: the ${top} strongest builds, played by the generic script against the example scripts (seeds ${seeds})\n`);
    const result = await confirm(out, mapId, modeId, top, seeds, Math.min(12, intOption(args, "jobs", 8)));
    if (result.code === 1) throw new Error("the confirmation failed");
    const header = "Confirmation. The ranking above was played with the TypeScript tactic against the registered builds; this is the same builds played by the generic script against the example scripts. Only this table says what a build is worth.\n\n";
    console.log("\n" + header + result.text);
    writeFileSync(join(out, "confirm.txt"), header + result.text);
  }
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
