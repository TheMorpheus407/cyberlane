// npm run match -- --map district --mode 4v4 --seed 1 [--out <dir>] [--max-minutes 90] [--no-log]
// Writes <map>-<mode>-seed<n>.log.jsonl and .summary.json to packages/league/out/matches unless --out is given.
// Exit code: 0 a Core was destroyed, 2 stopped by the safety limit (failed run) or a script was halted, 1 error.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { intOption, parseArgs } from "../args.ts";
import { loadContent } from "../content.ts";
import { serialiseLog } from "../log.ts";
import { formatSummary } from "../match.ts";
import type { BuildSpec } from "@cyberlane/botclient";
import type { BuildBook } from "../scripts.ts";
import { haltLines, runScriptMatch, teamOf } from "../scripts.ts";

// Logs go below the league package unless --out says otherwise (the folder is ignored by git).
const DEFAULT_OUT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "out", "matches");

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const mapId = args.options.map ?? "district";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const seed = intOption(args, "seed", 1);
  const maxMinutes = intOption(args, "max-minutes", 90);
  const content = loadContent(mapId, modeId);
  // --a and --b put one bot on every seat of a team: a build of @cyberlane/botclient (see BUILD_NAMES) or a
  // script package of content/scripts as lua:<name>. Without them the mode's default bots play.
  // --in <file> adds builds for gen:<name> and ts:<name> (a search's top.json or a family file, strong list).
  const book: BuildBook = {};
  if (args.options.in) {
    const raw = JSON.parse(readFileSync(args.options.in, "utf8")) as { strong?: { name: string; build?: BuildSpec }[] };
    for (const t of raw.strong ?? []) if (t.build) book[t.name] = t.build;
  }
  const roster = args.options.a ? teamOf(content, args.options.a, book) : undefined;
  const rosterB = args.options.b ? teamOf(content, args.options.b, book) : undefined;
  const { log, summary, scripts } = await runScriptMatch(content, { seed, maxMinutes, roster, rosterB });
  console.log(formatSummary(summary));
  if (scripts.length > 0) {
    console.log("  scripts (VM instructions per window: mean and peak; memory peak; seconds packing views and in Lua):");
    for (const s of scripts) {
      console.log(
        `    seat ${s.seat} ${s.name.padEnd(14)} ${Math.round(s.instructionsMean).toString().padStart(7)} ${String(s.instructionsPeak).padStart(8)} ` +
          `${(s.memoryPeakBytes / 1048576).toFixed(1).padStart(5)} MB ${s.packSeconds.toFixed(2).padStart(6)} s ${s.luaSeconds.toFixed(2).padStart(6)} s  ${s.commands} commands, ${s.blocked} held back`,
      );
      // What the script printed: the first lines, and the last ones before the end or the halt.
      for (const line of s.log) console.log(`      | ${line}`);
      if (s.logDropped > 0) console.log(`      | ... ${s.logDropped} more lines ...`);
      for (const line of s.logTail) console.log(`      | ${line}`);
      if (s.halted !== null) {
        console.log(`      halted at tick ${s.halted.tick}: ${s.halted.message}`);
        for (const line of s.halted.detail.split("\n")) console.log(`      ! ${line}`);
      }
    }
    for (const line of haltLines(scripts)) console.log(`  SCRIPT HALTED: ${line}`);
  }
  if (args.options["no-log"] === undefined) {
    const dir = resolve(args.options.out ?? DEFAULT_OUT);
    mkdirSync(dir, { recursive: true });
    const stem = join(dir, `${mapId}-${modeId}-seed${seed}`);
    writeFileSync(`${stem}.log.jsonl`, serialiseLog(log));
    writeFileSync(`${stem}.summary.json`, JSON.stringify({ ...summary, scripts }, null, 2) + "\n");
    console.log(`  log      ${stem}.log.jsonl`);
    console.log(`  summary  ${stem}.summary.json`);
  }
  return summary.finished && haltLines(scripts).length === 0 ? 0 : 2;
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
