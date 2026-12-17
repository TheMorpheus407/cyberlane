// node packages/league/src/cli/yardstick.ts --out <directory> [--jobs 8] [--seeds-backstreet 1-20] [--seeds-district 1-4]
//      [--in <builds.json> [--top 20] [--confirm-backstreet 1-3] [--confirm-district 1]]
//
// The yardstick of a balance round, as one command: the table of the ten example scripts on both maps, every
// pair with swapped sides, with the 95 % interval of every rate. With --in it also confirms builds (a search's
// top.json, a family file) with the generic script against the ten. Every balance round runs it before and
// after its changes, with the same seeds, and compares.
//
// Written into the directory: table-<map>.txt and .json (the records), confirm-<map>.txt and .json, and the
// journals that make the run resumable: start the same command again to continue. A journal answers only
// matches played with the same content files, the same scripts and the same code (scriptLeague.ts), so the
// directory of one round is never mixed up with the next.
//
// Seeds: 20 on Backstreet are 360 matches per script (interval about 5 points to either side), 4 on District
// are 72 per script (about 11 points). District costs about five seconds of computing per game minute and
// process; four seeds are about half an hour on eight processes.
// Exit code: 0 done, 2 a match did not end or a script was halted, 1 error.
import { spawn } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "../args.ts";

function run(args: string[]): Promise<{ code: number; text: string }> {
  return new Promise((resolve, reject) => {
    const child = spawn(process.argv[0], [join(dirname(fileURLToPath(import.meta.url)), "scripts.ts"), ...args], { stdio: ["ignore", "pipe", "pipe"] });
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
  if (!out) throw new Error("--out <directory> is required: tables, records and journals are written there");
  mkdirSync(out, { recursive: true });
  const jobs = args.options.jobs ?? "8";
  const steps: { name: string; args: string[] }[] = [];
  const maps: [string, string, string][] = [
    ["backstreet", args.options["seeds-backstreet"] ?? "1-20", args.options["confirm-backstreet"] ?? "1-3"],
    ["district", args.options["seeds-district"] ?? "1-4", args.options["confirm-district"] ?? "1"],
  ];
  for (const [map, seeds] of maps) {
    if (seeds === "none") continue;
    steps.push({ name: `table-${map}`, args: ["table", "--map", map, "--seeds", seeds] });
  }
  if (args.options.in) {
    for (const [map, , seeds] of maps) {
      if (seeds === "none") continue;
      const step = ["confirm", "--map", map, "--seeds", seeds, "--in", args.options.in, "--top", args.options.top ?? "20"];
      if (args.options.which) step.push("--which", args.options.which);
      steps.push({ name: `confirm-${map}`, args: step });
    }
  }
  let worst = 0;
  for (const step of steps) {
    process.stderr.write(`${step.name}\n`);
    const { code, text } = await run([...step.args, "--jobs", jobs, "--journal", join(out, `${step.name}.journal.jsonl`), "--out", join(out, `${step.name}.json`)]);
    if (code === 1) throw new Error(`${step.name} failed`);
    writeFileSync(join(out, `${step.name}.txt`), text);
    console.log(text);
    worst = Math.max(worst, code);
  }
  return worst;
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
