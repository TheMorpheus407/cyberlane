// node packages/league/src/cli/scripts.ts <task> [options]      (--help prints the usage below)
//
// The league of the script packages in content/scripts: the ten example bots, and the generic bot that plays
// any build it is handed. Matches are spread over up to eight processes; with --journal every finished match is
// remembered, so a run that was interrupted continues where it stopped.
// Exit code: 0 fine, 2 a match did not end, a script was halted or a replay diverged, 1 error.
import { spawn } from "node:child_process";
import { appendFileSync, existsSync, readFileSync, writeFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import type { BuildSpec } from "@cyberlane/botclient";
import { intOption, parseArgs, seedList } from "../args.ts";
import { loadContent } from "../content.ts";
import type { MatchRecord, Pairing } from "../scriptLeague.ts";
import { probeBook, twinOf } from "../probes.ts";
import { MODEL_OF, SCRIPT_BOTS, confirmList, duelList, finishList, formatConfirm, formatDuel, formatFinish, formatProbes, formatSpeed, formatTable, formatVersus, pairingKey, playPairing, probeList, scriptType, speedList, tableList, versusList } from "../scriptLeague.ts";
import { previewFor } from "../search/setup.ts";
import type { BuildBook } from "../scripts.ts";
import { GENERIC_PREFIX, TS_PREFIX } from "../scripts.ts";

const USAGE = `node packages/league/src/cli/scripts.ts <task> [options]

Tasks
  finish    every example script plays in every seed; fails unless every match ends with a destroyed Core, no
            script is halted and (with --verify) every replay from the command log is identical
  versus    every ported script against the TypeScript bot it was ported from, sides swapped
  table     every example script against every other, sides swapped: the yardstick of a balance round, with
            the 95 % interval of every rate
  confirm   --in <file>: the builds of a search (top.json) or of a family file, each played by the generic
            script against the ten example scripts, sides swapped: what a search found counts only if it
            holds here
  probes    one purchase at a time against the Augments it displaces: every probe of probes.ts (a build of
            Augments with one Program bought first) against its twin without it; --probes a,b narrows them
  duel      --a <type> --b <type>: two bot types against each other, sides swapped
  speed     the same bot on every seat: Lua scripts and their TypeScript models
  help      this text

Bot types
  <name>                  a build of @cyberlane/botclient, played by the TypeScript bot (poke, burst, ...)
  lua:<package>[:variant] a script package of content/scripts (lua:bot-mire); the variant reaches the script as
                          params.variant (nododge, nopatience, nodeny, lanes, joined with +)
  gen:<build>[:variant]   the generic script package playing a build: one of --in <file>, else a registered one
  ts:<build>              the TypeScript bot playing a build of --in <file>

Options
  --map backstreet|district   default backstreet        --mode 1v1|2v2|4v4   default by map
  --seeds 1-10                seeds, as a range or a list (1,4,9)
  --jobs 8                    processes, at most twelve
  --bots a,b,c                narrows the example scripts (for confirm: the reference group)
  --in <file>                 builds: a search's top.json ({ strong, weak }), a list of { name, build }, or
                              { name: build }
  --which strong|weak         which list of a top.json (default strong)      --top 20   only the first n
  --as gen|ts                 confirm: who plays the candidates (default gen, the generic script)
  --variant <words>           table, confirm: every example script plays with this variant (noflee: the scripts
                              as they were before they cast on the way home; olddodge: the dodger before it
                              read which classes a threat touches; handorder: the purchase orders as written)
  --journal <file>            remembers every match; start the same command again to continue
  --out <file.json>           writes the records           --verify   replays every match from its command log
  --max-minutes 60            safety limit per match

Rule variants and coefficients without editing content/: CYBERLANE_BALANCE='{"programs":{"droneDamageFactor":0.5}}'
and CYBERLANE_PRICING='{"droneValue":0.6}' in the environment (see packages/league/src/content.ts).`;

const MARK = "@@record ";

interface Plan {
  list: Pairing[];
  /** Candidates of a confirmation, as bot types. */
  candidates: string[];
  book: BuildBook;
}

/** Builds of a file: a search's top.json, a list of teams, or a record of builds by name. */
function readBook(file: string | undefined, which: string, top: number): { book: BuildBook; names: string[] } {
  const book: BuildBook = {};
  const names: string[] = [];
  if (!file) return { book, names };
  const raw = JSON.parse(readFileSync(file, "utf8")) as unknown;
  let teams: { name: string; build?: BuildSpec }[];
  if (Array.isArray(raw)) teams = raw as { name: string; build?: BuildSpec }[];
  else if (typeof raw === "object" && raw !== null && Array.isArray((raw as Record<string, unknown>)[which])) teams = (raw as Record<string, { name: string; build?: BuildSpec }[]>)[which];
  else teams = Object.keys(raw as BuildBook).map((name) => ({ name, build: (raw as BuildBook)[name] }));
  for (const t of teams.slice(0, top)) {
    if (!t.build) continue;
    book[t.name] = t.build;
    names.push(t.name);
  }
  return { book, names };
}

function planFor(task: string, seeds: number[], bots: string[], options: Record<string, string>): Plan {
  const { book, names } = readBook(options.in, options.which ?? "strong", options.top ? Number(options.top) : 1000);
  const plan = (list: Pairing[], candidates: string[] = []): Plan => ({ list, candidates, book });
  if (task === "duel") {
    if (!options.a || !options.b) throw new Error("duel needs --a and --b (see --help for bot types)");
    return plan(duelList(options.a, options.b, seeds));
  }
  if (task === "confirm") {
    if (names.length === 0) throw new Error("confirm needs --in <file> with builds");
    const prefix = options.as === "ts" ? TS_PREFIX : GENERIC_PREFIX;
    const candidates = names.map((n) => prefix + n);
    // --variant gives every script of the reference group that variant (olddodge: the dodger before it read classes).
    const v = options.variant;
    const list = confirmList(candidates, seeds, bots);
    const ref = (type: string): string => (v && type.startsWith("lua:") ? `${type}:${v}` : type);
    return plan(v ? list.map((p) => ({ ...p, a: ref(p.a), b: ref(p.b) })) : list, candidates);
  }
  if (task === "probes") {
    const all = probeBook();
    for (const name of Object.keys(all)) book[name] = all[name];
    const wanted = options.probes ? options.probes.split(",") : null;
    const probes = Object.keys(all).filter((n) => n.includes("+") && (wanted === null || wanted.includes(n.split("+")[1]) || wanted.includes(n)));
    return plan(probeList(probes, seeds, twinOf), probes);
  }
  if (task === "finish") return plan(finishList(seeds, bots));
  if (task === "versus") return plan(versusList(seeds).filter((p) => bots.some((b) => p.a.startsWith(scriptType(b) + ":") || p.b.startsWith(scriptType(b) + ":"))));
  if (task === "table") {
    // --variant switches a habit off for every script of the table (to measure what the habit is worth).
    const v = options.variant;
    const list = tableList(seeds, bots);
    return plan(v ? list.map((p) => ({ ...p, a: `${p.a}:${v}`, b: `${p.b}:${v}` })) : list);
  }
  if (task === "speed") {
    const lua = bots.map(scriptType);
    const models = bots.filter((b) => MODEL_OF[b]).map((b) => MODEL_OF[b]);
    return plan(speedList(seeds, lua.concat(models)));
  }
  throw new Error(`unknown task "${task}" (finish, versus, table, confirm, probes, duel, speed; --help for more)`);
}

function format(task: string, records: MatchRecord[], bots: string[], plan: Plan, options: Record<string, string>): string {
  if (task === "duel") return formatDuel(records, options.a, options.b);
  if (task === "probes") {
    // What the probe bought: the price of its opening alone, by the public price function of the mode.
    const preview = previewFor(records[0].map, records[0].mode);
    const opening = (name: string): number => {
      const augments: Record<string, number> = {};
      const programs = [];
      for (const step of plan.book[name].opening) {
        if ("program" in step) programs.push(step.program);
        else if ("augment" in step) augments[step.augment] = (augments[step.augment] ?? 0) + 1;
      }
      return preview.price({ augments, programs });
    };
    // The probe's opening against its twin's: the Credits the probe spent on what the twin does not have.
    return formatProbes(records, plan.candidates, (name) => opening(name) - opening(twinOf(name)));
  }
  if (task === "confirm") return formatConfirm(records, plan.candidates, bots);
  if (task === "finish") return formatFinish(records);
  if (task === "versus") return formatVersus(records);
  if (task === "table") return formatTable(records, bots);
  return formatSpeed(records);
}

function runChild(args: string[], onRecord: (index: number, r: MatchRecord) => void): Promise<number> {
  return new Promise((resolve, reject) => {
    // argv[0] is the Node binary this process runs on.
    const child = spawn(process.argv[0], [fileURLToPath(import.meta.url), ...args], { stdio: ["ignore", "pipe", "pipe"] });
    let buffer = "";
    child.stdout.on("data", (chunk) => {
      buffer += chunk.toString();
      for (;;) {
        const end = buffer.indexOf("\n");
        if (end < 0) break;
        const line = buffer.slice(0, end);
        buffer = buffer.slice(end + 1);
        if (line.startsWith(MARK)) {
          const { i, r } = JSON.parse(line.slice(MARK.length)) as { i: number; r: MatchRecord };
          onRecord(i, r);
        }
      }
    });
    child.stderr.on("data", (chunk) => process.stderr.write(chunk.toString()));
    child.on("error", reject);
    child.on("close", (code) => resolve(code ?? 1));
  });
}

async function main(): Promise<number> {
  const argv = process.argv.slice(2);
  const args = parseArgs(argv);
  const task = args.positional[0] ?? "help";
  if (task === "help" || args.options.help !== undefined || argv.includes("-h")) {
    console.log(USAGE);
    return 0;
  }
  const mapId = args.options.map ?? "backstreet";
  const modeId = args.options.mode ?? (mapId === "district" ? "4v4" : "1v1");
  const seeds = seedList(args.options.seeds ?? "1-10");
  const verify = args.options.verify !== undefined;
  const maxMinutes = intOption(args, "max-minutes", 60);
  const bots = args.options.bots ? args.options.bots.split(",") : SCRIPT_BOTS;
  for (const b of bots) if (!SCRIPT_BOTS.includes(b)) throw new Error(`unknown script "${b}" (known: ${SCRIPT_BOTS.join(", ")})`);
  const plan = planFor(task, seeds, bots, args.options);
  const list = plan.list;
  const content = loadContent(mapId, modeId);
  if (args.options.only !== undefined) {
    // A worker: the matches the parent names, each record on a line of its own.
    for (const i of args.options.only.split(",").map(Number)) {
      const r = await playPairing(content, list[i], verify, maxMinutes, plan.book);
      process.stdout.write(MARK + JSON.stringify({ i, r }) + "\n");
    }
    return 0;
  }
  const records: (MatchRecord | undefined)[] = new Array<MatchRecord | undefined>(list.length).fill(undefined);
  // The journal: one line per finished match, keyed by everything its result depends on.
  const journal = args.options.journal;
  const keys = journal !== undefined ? list.map((p) => pairingKey(content, p, verify, maxMinutes, plan.book)) : [];
  let fromJournal = 0;
  if (journal !== undefined && existsSync(journal)) {
    const known = new Map<string, MatchRecord>();
    for (const line of readFileSync(journal, "utf8").split("\n")) {
      if (line.length === 0) continue;
      try {
        const rec = JSON.parse(line) as { k: string; r: MatchRecord };
        known.set(rec.k, rec.r);
      } catch {
        // A line cut off by an interruption: that match is simply played again.
      }
    }
    for (let i = 0; i < list.length; i++) {
      const have = known.get(keys[i]);
      if (have !== undefined) {
        records[i] = have;
        fromJournal++;
      }
    }
  }
  const todo: number[] = [];
  for (let i = 0; i < list.length; i++) if (records[i] === undefined) todo.push(i);
  const jobs = Math.max(1, Math.min(12, intOption(args, "jobs", 1), Math.max(1, todo.length)));
  const started = Number(process.hrtime.bigint()) / 1e9;
  let played = 0;
  const note = (i: number, r: MatchRecord): void => {
    records[i] = r;
    played++;
    if (journal !== undefined) appendFileSync(journal, JSON.stringify({ k: keys[i], r }) + "\n");
    const tenth = Math.floor((played * 10) / todo.length);
    if (tenth > Math.floor(((played - 1) * 10) / todo.length)) process.stderr.write(`  ${played} of ${todo.length} matches\n`);
  };
  if (todo.length > 0 && jobs === 1) {
    for (const i of todo) note(i, await playPairing(content, list[i], verify, maxMinutes, plan.book));
  } else if (todo.length > 0) {
    const passed = argv.filter((a, i, all) => !["--jobs", "--out", "--journal"].includes(a) && !["--jobs", "--out", "--journal"].includes(all[i - 1] ?? "") && !/^--(jobs|out|journal)=/.test(a));
    const shares: number[][] = Array.from({ length: jobs }, () => []);
    todo.forEach((i, k) => shares[k % jobs].push(i));
    const codes = await Promise.all(shares.map((share) => runChild([...passed, "--only", share.join(",")], note)));
    if (codes.some((c) => c !== 0)) throw new Error("a worker process failed");
  }
  const done = records.filter((r): r is MatchRecord => r !== undefined);
  if (done.length !== list.length) throw new Error(`${list.length} matches were planned and ${done.length} came back`);
  const elapsed = Number(process.hrtime.bigint()) / 1e9 - started;
  console.log(format(task, done, bots, plan, args.options));
  const gameMinutes = done.reduce((n, r) => n + r.minutes, 0);
  console.log(`\n${done.length} matches, ${gameMinutes.toFixed(0)} game minutes; ${played} played in ${elapsed.toFixed(0)} s on ${jobs} process${jobs === 1 ? "" : "es"}${journal !== undefined ? `, ${fromJournal} taken from the journal` : ""}`);
  // One record per line: a table of 1800 matches stays readable in a diff and small in the repository.
  if (args.options.out) writeFileSync(args.options.out, "[\n" + done.map((r) => JSON.stringify(r)).join(",\n") + "\n]\n");
  const bad = done.some((r) => !r.finished || r.halts.length > 0 || r.replayIdentical === false);
  return bad ? 2 : 0;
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
