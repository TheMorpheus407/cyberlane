// node packages/league/src/cli/feel.ts --out <directory> [--map backstreet|district] [--seeds 1-3] [--opponents 2]
//      [--bots needle,carry,...] [--jobs 2] [--max-minutes 60]
//
// What a match feels like (feel.ts): plays matches of the example scripts and reports, with the 10th percentile,
// the median and the 90th, how soon the first purchase comes, how Credits flow, how long a kill, a death and a
// trip home take, and how much of the time nothing happens.
//
// Backstreet: every script against the next --opponents scripts of the list, on every seed, sides swapped.
// District: mixed teams, four scripts against the next four of the list, shifted by one per seed, sides swapped.
// Writes report.txt (also printed), report.json (the aggregates) and matches.json (one line per match) into
// --out; a journal per process there lets the same command continue an interrupted run.
// At most two processes unless --jobs says otherwise. Exit code: 0 done, 2 a match did not end, 1 error.
import { spawn } from "node:child_process";
import { appendFileSync, existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { intOption, parseArgs, seedList } from "../args.ts";
import type { MatchContent } from "../content.ts";
import { loadContent } from "../content.ts";
import type { FeelCollector } from "../feel.ts";
import { createFeel } from "../feel.ts";
import type { FeelRecord } from "../feelReport.ts";
import { aggregate, formatFeel } from "../feelReport.ts";
import type { BotSpec } from "../match.ts";
import { SCRIPT_BOTS, scriptType } from "../scriptLeague.ts";
import { haltLines, runScriptMatch } from "../scripts.ts";

interface Planned {
  key: string;
  seed: number;
  a: string[];
  b: string[];
}

function plan(content: MatchContent, bots: string[], seeds: number[], opponents: number): Planned[] {
  const out: Planned[] = [];
  const size = content.mode.teamSize;
  const push = (seed: number, a: string[], b: string[]): void => {
    out.push({ key: `${content.mapId}|${seed}|${a.join(",")}|${b.join(",")}`, seed, a, b });
    out.push({ key: `${content.mapId}|${seed}|${b.join(",")}|${a.join(",")}`, seed, a: b, b: a });
  };
  if (size === 1) {
    for (let i = 0; i < bots.length; i++) for (let k = 1; k <= opponents; k++) for (const seed of seeds) push(seed, [bots[i]], [bots[(i + k) % bots.length]]);
  } else {
    const team = (from: number): string[] => Array.from({ length: size }, (_, j) => bots[(from + j) % bots.length]);
    seeds.forEach((seed, n) => push(seed, team(n), team(n + size)));
  }
  return out;
}

function roster(content: MatchContent, names: string[]): BotSpec[] {
  return (content.mode.defaultBots ?? []).map((d, i) => ({ type: scriptType(names[i]), lane: d.lane, role: d.type === "jungler" ? "jungle" : "lane" }));
}

async function play(content: MatchContent, p: Planned, maxMinutes: number): Promise<FeelRecord> {
  let collector: FeelCollector | null = null;
  let world: Parameters<FeelCollector["result"]>[0] | null = null;
  const { summary, scripts } = await runScriptMatch(content, {
    seed: p.seed,
    roster: roster(content, p.a),
    rosterB: roster(content, p.b),
    maxMinutes,
    keepLog: false,
    observe: (ctx, w) => {
      world = w;
      collector = createFeel(ctx, w);
      return collector;
    },
  });
  if (collector === null || world === null) throw new Error("the match did not start");
  const halts = haltLines(scripts);
  if (halts.length > 0) process.stderr.write(`  ${p.key}: ${halts.join("; ")}\n`);
  return { map: content.mapId, mode: content.modeId, seed: p.seed, bots: p.a.concat(p.b).map(scriptType), winner: summary.winner, finished: summary.finished, feel: (collector as FeelCollector).result(world) };
}

function child(argv: string[]): Promise<number> {
  return new Promise((resolve) => {
    // argv[0] is the Node binary this process runs on.
    const proc = spawn(process.argv[0], [fileURLToPath(import.meta.url), ...argv], { stdio: ["ignore", "inherit", "inherit"] });
    proc.on("close", (code) => resolve(code ?? 1));
  });
}

async function main(): Promise<number> {
  const argv = process.argv.slice(2);
  const args = parseArgs(argv);
  const out = args.options.out;
  if (!out) throw new Error("--out <directory> is required");
  mkdirSync(out, { recursive: true });
  const mapId = args.options.map ?? "backstreet";
  const content = loadContent(mapId, args.options.mode ?? (mapId === "district" ? "4v4" : "1v1"));
  const bots = args.options.bots ? args.options.bots.split(",") : SCRIPT_BOTS;
  for (const b of bots) if (!SCRIPT_BOTS.includes(b)) throw new Error(`unknown script "${b}" (known: ${SCRIPT_BOTS.join(", ")})`);
  const list = plan(content, bots, seedList(args.options.seeds ?? "1-3"), intOption(args, "opponents", 2));
  const maxMinutes = intOption(args, "max-minutes", 60);
  const done = new Map<string, FeelRecord>();
  const journals = (): string[] => readdirSync(out).filter((f) => f.startsWith(`journal-${mapId}.`)).map((f) => join(out, f));
  const read = (): void => {
    for (const file of journals()) {
      for (const line of readFileSync(file, "utf8").split("\n")) {
        if (line.length === 0) continue;
        const entry = JSON.parse(line) as { k: string; r: FeelRecord };
        done.set(entry.k, entry.r);
      }
    }
  };
  read();
  const share = args.options.share;
  if (share !== undefined) {
    // A worker: plays its share of what is still missing and writes only its own journal.
    const [index, of] = share.split("/").map(Number);
    const journal = join(out, `journal-${mapId}.${index}.jsonl`);
    if (!existsSync(journal)) writeFileSync(journal, "");
    const todo = list.filter((p) => !done.has(p.key)).filter((_, i) => i % of === index);
    for (const p of todo) appendFileSync(journal, JSON.stringify({ k: p.key, r: await play(content, p, maxMinutes) }) + "\n");
    return 0;
  }
  const jobs = Math.max(1, Math.min(12, intOption(args, "jobs", 2)));
  if (list.some((p) => !done.has(p.key))) {
    const codes = await Promise.all(Array.from({ length: jobs }, (_, i) => child([...argv, "--share", `${i}/${jobs}`])));
    if (codes.some((c) => c !== 0)) throw new Error("a worker process failed");
    read();
  }
  const records = list.map((p) => done.get(p.key)).filter((r): r is FeelRecord => r !== undefined);
  if (records.length !== list.length) throw new Error(`${list.length} matches were planned and ${records.length} came back`);
  const report = aggregate(records);
  const text = formatFeel(report, `What a match feels like: ${content.mapId} ${content.modeId}, ${bots.length} example scripts`);
  console.log(text);
  writeFileSync(join(out, `report-${mapId}.txt`), text);
  writeFileSync(join(out, `report-${mapId}.json`), JSON.stringify(report, null, 1) + "\n");
  writeFileSync(join(out, `matches-${mapId}.json`), "[\n" + records.map((r) => JSON.stringify(r)).join(",\n") + "\n]\n");
  return records.some((r) => !r.finished) ? 2 : 0;
}

main().then(
  (code) => {
    process.exitCode = code;
  },
  (err: unknown) => {
    console.error(err instanceof Error ? err.message : String(err));
    process.exitCode = 1;
  },
);
