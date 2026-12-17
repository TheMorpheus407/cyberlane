// The league for script packages: lists of matches between the example bots of content/scripts (and their
// TypeScript models), one record per match, and the tables made from the records.
//
// A match list is plain data, so it can be split over several processes and the records put together again.
import { readFileSync, readdirSync, statSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createHasher } from "@cyberlane/sim";
import type { MatchContent } from "./content.ts";
import { CONTENT_DIR } from "./content.ts";
import type { ObjectiveSummary } from "./match.ts";
import { replayMatch } from "./replay.ts";
import type { BuildBook } from "./scripts.ts";
import { GENERIC_PREFIX, SCRIPT_PREFIX, TS_PREFIX, buildOf, haltLines, isScript, runScriptMatch, teamOf } from "./scripts.ts";
import { wilson } from "./search/stats.ts";

/** The eleven example bots, in the order of the tables. */
export const SCRIPT_BOTS = ["needle", "lockdown", "stinger", "bulwark", "lunge", "mire", "ghost", "baseline", "snare", "ram", "carry"];

/** Example bot to the build of @cyberlane/botclient it was ported from. Snare and Ram have no model. */
export const MODEL_OF: Record<string, string> = {
  needle: "poke",
  lockdown: "burst",
  stinger: "onhit",
  bulwark: "tank",
  lunge: "assassin",
  mire: "zone",
  ghost: "dodger",
  baseline: "augments",
};

export interface Pairing {
  /** Bot types of team A and team B: a build name, or lua:<package>. Every seat of a team plays the same. */
  a: string;
  b: string;
  seed: number;
}

export interface MatchRecord extends Pairing {
  map: string;
  mode: string;
  finished: boolean;
  winner: string | null;
  minutes: number;
  /** Identity of the final state and of all window/seat/sequence/command entries, for host regressions. */
  finalHash?: string;
  commandHash?: string;
  /** One line per script that was halted. */
  halts: string[];
  /** Null if the replay was not asked for. */
  replayIdentical: boolean | null;
  wallSeconds: number;
  /** Seconds spent packing views for scripts and inside Lua, summed over all scripts of the match. */
  packSeconds: number;
  luaSeconds: number;
  scripts: number;
  windows: number;
  /** The largest number of VM instructions any script used in one window, and the mean over all scripts. */
  instructionsPeak: number;
  instructionsMean: number;
  memoryPeakBytes: number;
  kills: [number, number];
  lastHits: [number, number];
  denies: [number, number];
  casts: [number, number];
  /** M5: neutral objectives per team, the takes with the Credit lead at that moment, and the lead by minute. */
  objectives?: ObjectiveSummary;
  /** Credits earned per team over the match. */
  earned?: [number, number];
}

export function scriptType(name: string): string {
  return "lua:bot-" + name;
}

export async function playPairing(content: MatchContent, p: Pairing, verify: boolean, maxMinutes = 60, book: BuildBook = {}): Promise<MatchRecord> {
  const { log, summary, scripts } = await runScriptMatch(content, { seed: p.seed, roster: teamOf(content, p.a, book), rosterB: teamOf(content, p.b, book), maxMinutes });
  const sum = (key: "kills" | "lastHits" | "denies" | "casts"): [number, number] => {
    const out: [number, number] = [0, 0];
    for (const pl of summary.players) out[pl.team === "A" ? 0 : 1] += pl[key];
    return out;
  };
  const commands = createHasher();
  for (const window of log.windows) commands.str(JSON.stringify([window.w, window.c ?? []]));
  return {
    ...p,
    map: content.mapId,
    mode: content.modeId,
    finished: summary.finished,
    winner: summary.winner,
    minutes: summary.durationSeconds / 60,
    finalHash: log.end.h,
    commandHash: commands.digest(),
    halts: haltLines(scripts),
    replayIdentical: verify ? replayMatch(content, log).ok : null,
    wallSeconds: summary.wallSeconds,
    packSeconds: scripts.reduce((n, s) => n + s.packSeconds, 0),
    luaSeconds: scripts.reduce((n, s) => n + s.luaSeconds, 0),
    scripts: scripts.length,
    windows: summary.windows,
    instructionsPeak: scripts.reduce((n, s) => Math.max(n, s.instructionsPeak), 0),
    instructionsMean: scripts.length > 0 ? scripts.reduce((n, s) => n + s.instructionsMean, 0) / scripts.length : 0,
    memoryPeakBytes: scripts.reduce((n, s) => Math.max(n, s.memoryPeakBytes), 0),
    kills: sum("kills"),
    lastHits: sum("lastHits"),
    denies: sum("denies"),
    casts: sum("casts"),
    objectives: summary.objectives,
    earned: [summary.players.filter((pl) => pl.team === "A").reduce((n, pl) => n + pl.creditsEarned, 0), summary.players.filter((pl) => pl.team === "B").reduce((n, pl) => n + pl.creditsEarned, 0)],
  };
}

// ---- match lists ------------------------------------------------------------------------------------------------

/** Every bot against its neighbour in the list (the last against the first), so that each plays in every seed. */
export function finishList(seeds: number[], bots: string[] = SCRIPT_BOTS): Pairing[] {
  const out: Pairing[] = [];
  for (const seed of seeds) {
    for (let i = 0; i < bots.length; i += 2) {
      // The pairing shifts with the seed, so that over ten seeds every bot meets several others on both sides.
      const a = bots[(i + seed) % bots.length];
      const b = bots[(i + 1 + seed) % bots.length];
      out.push(seed % 2 === 0 ? { a: scriptType(a), b: scriptType(b), seed } : { a: scriptType(b), b: scriptType(a), seed });
    }
  }
  return out;
}

/** Every ported bot against its TypeScript model, each seed with the sides swapped. */
export function versusList(seeds: number[]): Pairing[] {
  const out: Pairing[] = [];
  for (const name of Object.keys(MODEL_OF)) {
    // The build bots of @cyberlane/botclient put a laner on every seat, so the script does the same here
    // (the variant "lanes"): the comparison is about the port, not about what a jungler is worth.
    const script = scriptType(name) + ":lanes";
    for (const seed of seeds) {
      out.push({ a: script, b: MODEL_OF[name], seed });
      out.push({ a: MODEL_OF[name], b: script, seed });
    }
  }
  return out;
}

/** Every bot against every other, each seed with the sides swapped. */
export function tableList(seeds: number[], bots: string[] = SCRIPT_BOTS): Pairing[] {
  const out: Pairing[] = [];
  for (let i = 0; i < bots.length; i++) {
    for (let j = i + 1; j < bots.length; j++) {
      for (const seed of seeds) {
        out.push({ a: scriptType(bots[i]), b: scriptType(bots[j]), seed });
        out.push({ a: scriptType(bots[j]), b: scriptType(bots[i]), seed });
      }
    }
  }
  return out;
}

/** The same team on both sides: eight Lua bots, or their TypeScript models, for the speed comparison. */
export function speedList(seeds: number[], bots: string[]): Pairing[] {
  const out: Pairing[] = [];
  for (const seed of seeds) for (const bot of bots) out.push({ a: bot, b: bot, seed });
  return out;
}

/** Two bot types against each other, each seed with the sides swapped. */
export function duelList(a: string, b: string, seeds: number[]): Pairing[] {
  const out: Pairing[] = [];
  for (const seed of seeds) {
    out.push({ a, b, seed });
    out.push({ a: b, b: a, seed });
  }
  return out;
}

/**
 * The confirmation list: every candidate against every bot of the reference group, each seed with the sides
 * swapped. A candidate is a bot type; the league's search hands over its builds as `gen:<name>`.
 */
export function confirmList(candidates: string[], seeds: number[], refs: string[] = SCRIPT_BOTS): Pairing[] {
  const out: Pairing[] = [];
  for (const c of candidates) {
    for (const ref of refs) {
      for (const seed of seeds) {
        out.push({ a: c, b: scriptType(ref), seed });
        out.push({ a: scriptType(ref), b: c, seed });
      }
    }
  }
  return out;
}

/** The probe list: every probe against its twin, each seed with the sides swapped (probes.ts). */
export function probeList(probes: string[], seeds: number[], twin: (name: string) => string): Pairing[] {
  const out: Pairing[] = [];
  for (const p of probes) out.push(...duelList(GENERIC_PREFIX + p, GENERIC_PREFIX + twin(p), seeds));
  return out;
}

/**
 * The probes: one row per probe with what it bought instead of Augments, its rate against its twin, the 95 %
 * interval and the verdict against one half.
 */
export function formatProbes(records: MatchRecord[], probes: string[], price: (name: string) => number): string {
  if (records.length === 0) return "no matches";
  const lines: string[] = [];
  lines.push(`${records[0].map} ${records[0].mode}: ${probes.length} probes, each against its twin (the same Augment order without the probe's purchase), sides swapped, ${records.length} matches`);
  lines.push(["probe".padEnd(24), "price".padStart(6), "wins".padStart(9), "rate".padStart(6), "95 % interval".padStart(14), "verdict".padStart(10), "minutes".padStart(8)].join(" "));
  for (const p of probes) {
    const type = GENERIC_PREFIX + p;
    const mine = records.filter((r) => r.a === type || r.b === type);
    if (mine.length === 0) continue;
    const s = standing(mine, type);
    const verdict = s.low > 0.5 ? "too cheap" : s.high < 0.5 ? "too dear" : "open";
    lines.push([p.padEnd(24), String(price(p)).padStart(6), `${s.wins}/${s.games}`.padStart(9), pct(s.rate).padStart(6), interval(s).padStart(14), verdict.padStart(10), s.minutes.toFixed(1).padStart(8)].join(" "));
  }
  lines.push("");
  lines.push("price: what the probe's opening costs more than its twin's, in Credits (a Program that scales with the build costs more later). verdict: too cheap = the whole 95 % interval lies above one half (the purchase returns more than the Augments its twin bought instead), too dear = wholly below, open = the interval contains one half");
  lines.push(lengthLine(records));
  const bad = problems(records);
  lines.push(bad.length === 0 ? "every match ended, no script was halted" : `${bad.length} PROBLEMS:`);
  for (const b of bad) lines.push("  " + b);
  return lines.join("\n");
}

// ---- journal ----------------------------------------------------------------------------------------------------

let codePrint: string | null = null;

/**
 * Fingerprint of everything besides the content files that decides how a match of scripts goes: the rules core,
 * the TypeScript bots, the script host with its helper library, the script packages, and the match loop.
 * A journal keyed with it never answers a match from before a change to any of them.
 */
export function codeFingerprint(): string {
  if (codePrint !== null) return codePrint;
  const packagesDir = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
  const files: string[] = [];
  const collect = (dir: string): void => {
    for (const entry of readdirSync(dir).sort()) {
      const path = join(dir, entry);
      if (statSync(path).isDirectory()) collect(path);
      else if (/\.(ts|lua|json)$/.test(entry)) files.push(path);
    }
  };
  for (const dir of [join(packagesDir, "sim", "src"), join(packagesDir, "botclient", "src"), join(packagesDir, "script-host", "src"), join(packagesDir, "script-host", "lua"), join(CONTENT_DIR, "scripts")]) collect(dir);
  for (const file of ["match.ts", "scripts.ts", "log.ts", "replay.ts"]) files.push(join(packagesDir, "league", "src", file));
  const h = createHasher();
  for (const file of files) {
    h.str(file.slice(packagesDir.length));
    h.str(readFileSync(file, "utf8"));
  }
  codePrint = h.digest();
  return codePrint;
}

/** Key of one match in a journal: the pairing, the builds it names, the content, the code, and how it is played. */
export function pairingKey(content: MatchContent, p: Pairing, verify: boolean, maxMinutes: number, book: BuildBook = {}): string {
  const h = createHasher();
  h.str(JSON.stringify([p.a, p.b, p.seed, content.mapId, content.modeId, verify, maxMinutes]));
  h.str(JSON.stringify([buildOf(p.a, book), buildOf(p.b, book)]));
  h.str(content.fingerprint.map + content.fingerprint.balance + content.fingerprint.mode + content.fingerprint.pricing);
  h.str(codeFingerprint());
  const g = createHasher();
  g.str("script-league");
  g.str(JSON.stringify(p));
  return h.digest() + g.digest();
}

/** One line for a duel: how often the first type won, and what both sides did on average. */
export function formatDuel(records: MatchRecord[], a: string, b: string): string {
  if (records.length === 0) return "no matches";
  let winsA = 0;
  let winsB = 0;
  const stat = { lastHits: [0, 0], denies: [0, 0], kills: [0, 0], casts: [0, 0] };
  for (const r of records) {
    const side = r.a === a ? 0 : 1;
    if (r.winner === (side === 0 ? "A" : "B")) winsA++;
    else if (r.winner === (side === 0 ? "B" : "A")) winsB++;
    for (const key of ["lastHits", "denies", "kills", "casts"] as const) {
      stat[key][0] += r[key][side];
      stat[key][1] += r[key][1 - side];
    }
  }
  const n = records.length;
  const per = (v: number[]): string => `${(v[0] / n).toFixed(1)}:${(v[1] / n).toFixed(1)}`;
  const minutes = records.reduce((x, r) => x + r.minutes, 0) / n;
  const ci = wilson(winsA + (n - winsA - winsB) / 2, n);
  const lines = [
    `${records[0].map} ${records[0].mode}: ${a} against ${b}, ${n} matches, sides swapped, ${minutes.toFixed(1)} minutes on average`,
    `  ${a} wins ${winsA} (${((winsA / n) * 100).toFixed(0)} %, 95 % interval ${interval(ci)}), ${b} wins ${winsB}, other ${n - winsA - winsB}; per match last hits ${per(stat.lastHits)}, denies ${per(stat.denies)}, kills ${per(stat.kills)}, casts ${per(stat.casts)}`,
  ];
  for (const p of problems(records)) lines.push("  PROBLEM: " + p);
  return lines.join("\n");
}

// ---- tables -----------------------------------------------------------------------------------------------------

/** "lua:bot-needle:lanes" to "needle"; a build name stays as it is. */
function name(type: string): string {
  if (type.startsWith(GENERIC_PREFIX) || type.startsWith(TS_PREFIX)) return type;
  return type.startsWith(SCRIPT_PREFIX + "bot-") ? type.slice("lua:bot-".length).split(":")[0] : type;
}

function pct(x: number): string {
  return (x * 100).toFixed(0).padStart(3) + " %";
}

/** "41 to 58 %". */
function interval(ci: { low: number; high: number }): string {
  return `${(ci.low * 100).toFixed(0)} to ${(ci.high * 100).toFixed(0)} %`;
}

/**
 * Wins of a bot type over a list of records, draws and unfinished matches as halves, with the 95 % Wilson
 * interval of the rate.
 */
export function standing(records: MatchRecord[], type: string): { games: number; wins: number; rate: number; low: number; high: number; minutes: number } {
  let games = 0;
  let wins = 0;
  let minutes = 0;
  for (const r of records) {
    const side = r.a === type ? 0 : r.b === type ? 1 : -1;
    if (side < 0) continue;
    games++;
    minutes += r.minutes;
    if (r.winner === (side === 0 ? "A" : "B")) wins += 1;
    else if (r.winner !== (side === 0 ? "B" : "A")) wins += 0.5;
  }
  const ci = wilson(wins, games);
  return { games, wins, rate: games > 0 ? wins / games : 0, low: ci.low, high: ci.high, minutes: games > 0 ? minutes / games : 0 };
}

/** Share of the matches whose length lies in the target range of the map (spec v3 section 3), and the mean length. */
export function lengthLine(records: MatchRecord[]): string {
  if (records.length === 0) return "";
  const district = records[0].map === "district";
  const lo = district ? 20 : 10;
  const hi = district ? 30 : 15;
  const inside = records.filter((r) => r.minutes >= lo && r.minutes <= hi).length;
  const mean = records.reduce((n, r) => n + r.minutes, 0) / records.length;
  const sorted = records.map((r) => r.minutes).sort((x, y) => x - y);
  return `match length: mean ${mean.toFixed(1)} minutes, median ${sorted[Math.floor(sorted.length / 2)].toFixed(1)}, ${((inside / records.length) * 100).toFixed(0)} % inside the target of ${lo} to ${hi} minutes, ${((sorted.filter((m) => m < lo).length / records.length) * 100).toFixed(0)} % shorter, ${((sorted.filter((m) => m > hi).length / records.length) * 100).toFixed(0)} % longer`;
}

/**
 * The confirmation of candidates: one row per candidate with its rate against the reference group, the 95 %
 * interval and the verdict against the 65 % mark, then its rate against each reference bot.
 */
export function formatConfirm(records: MatchRecord[], candidates: string[], refs: string[] = SCRIPT_BOTS): string {
  if (records.length === 0) return "no matches";
  const lines: string[] = [];
  const present = refs.filter((b) => records.some((r) => name(r.a) === b || name(r.b) === b));
  lines.push(`${records[0].map} ${records[0].mode}: ${candidates.length} candidates against ${present.length} reference scripts, sides swapped, ${records.length} matches`);
  lines.push(["candidate".padEnd(22), "wins".padStart(9), "rate".padStart(6), "95 % interval".padStart(14), "verdict".padStart(9), "minutes".padStart(8), "  against " + present.map((b) => b.slice(0, 6).padStart(6)).join(" ")].join(" "));
  let sum = 0;
  let above = 0;
  let clearly = 0;
  for (const c of candidates) {
    const mine = records.filter((r) => r.a === c || r.b === c);
    if (mine.length === 0) continue;
    const s = standing(mine, c);
    sum += s.rate;
    if (s.rate > 0.65) above++;
    if (s.low > 0.65) clearly++;
    const verdict = s.low > 0.65 ? "above" : s.high < 0.65 ? "below" : "open";
    const cells = present.map((b) => {
      const games = mine.filter((r) => name(r.a) === b || name(r.b) === b);
      return games.length === 0 ? "".padStart(6) : (standing(games, c).rate * 100).toFixed(0).padStart(6);
    });
    lines.push([c.padEnd(22), `${s.wins}/${s.games}`.padStart(9), pct(s.rate).padStart(6), interval(s).padStart(14), verdict.padStart(9), s.minutes.toFixed(1).padStart(8), "          " + cells.join(" ")].join(" "));
  }
  const n = candidates.filter((c) => records.some((r) => r.a === c || r.b === c)).length;
  lines.push("");
  lines.push(`mean win rate ${((sum / Math.max(1, n)) * 100).toFixed(0)} %; ${above} of ${n} candidates above 65 %, ${clearly} of them with the whole 95 % interval above 65 %`);
  lines.push("verdict: above = the whole 95 % interval lies above 65 %, below = wholly under it, open = the interval contains 65 %");
  lines.push(lengthLine(records));
  const bad = problems(records);
  lines.push(bad.length === 0 ? "every match ended, no script was halted" : `${bad.length} PROBLEMS:`);
  for (const b of bad) lines.push("  " + b);
  return lines.join("\n");
}

export function problems(records: MatchRecord[]): string[] {
  const out: string[] = [];
  for (const r of records) {
    const label = `${r.map} ${r.mode} seed ${r.seed} ${name(r.a)} against ${name(r.b)}`;
    if (!r.finished) out.push(`${label}: not finished after ${r.minutes.toFixed(1)} minutes`);
    for (const h of r.halts) out.push(`${label}: ${h}`);
    if (r.replayIdentical === false) out.push(`${label}: the replay from the command log diverged`);
  }
  return out;
}

/** The completion check: one line per match, then what went wrong, if anything. */
export function formatFinish(records: MatchRecord[]): string {
  const lines: string[] = [];
  if (records.length === 0) return "no matches";
  lines.push(`${records[0].map} ${records[0].mode}: ${records.length} matches`);
  lines.push("seed  team A     team B      time  winner  replay     instructions per window (mean, peak)");
  for (const r of [...records].sort((x, y) => x.seed - y.seed || x.a.localeCompare(y.a))) {
    lines.push(
      [
        String(r.seed).padStart(4),
        " " + name(r.a).padEnd(10),
        name(r.b).padEnd(10),
        r.minutes.toFixed(1).padStart(5),
        (r.finished ? (r.winner ?? "-") : "ABORTED").padStart(7),
        " " + (r.replayIdentical === null ? "-" : r.replayIdentical ? "identical" : "DIVERGED").padEnd(10),
        Math.round(r.instructionsMean).toString().padStart(7),
        String(r.instructionsPeak).padStart(8),
        r.halts.length > 0 ? " HALTED" : "",
      ].join(" "),
    );
  }
  const appearances: Record<string, number> = {};
  for (const r of records) for (const t of [r.a, r.b]) appearances[name(t)] = (appearances[name(t)] ?? 0) + 1;
  lines.push("matches per bot: " + Object.keys(appearances).sort().map((k) => `${k} ${appearances[k]}`).join(", "));
  const bad = problems(records);
  const minutes = records.map((r) => r.minutes);
  lines.push(`match length ${Math.min(...minutes).toFixed(1)} to ${Math.max(...minutes).toFixed(1)} minutes; peak of VM instructions in one window ${Math.max(...records.map((r) => r.instructionsPeak))}; peak memory ${(Math.max(...records.map((r) => r.memoryPeakBytes)) / 1048576).toFixed(1)} MB`);
  lines.push(bad.length === 0 ? "every match ended with a destroyed Core, no script was halted, every replay was identical" : `${bad.length} PROBLEMS:`);
  for (const b of bad) lines.push("  " + b);
  return lines.join("\n");
}

/** Lua bot against its TypeScript model. */
export function formatVersus(records: MatchRecord[]): string {
  const lines: string[] = [];
  if (records.length === 0) return "no matches";
  lines.push(`${records[0].map} ${records[0].mode}: each script against the TypeScript bot it was ported from, sides swapped`);
  lines.push("script     model     matches  script wins  model wins  other   rate   last hits S:M  denies S:M  kills S:M   casts S:M");
  for (const bot of Object.keys(MODEL_OF)) {
    const mine = records.filter((r) => name(r.a) === bot || name(r.b) === bot).filter((r) => isScript(r.a) !== isScript(r.b));
    if (mine.length === 0) continue;
    let wins = 0;
    let losses = 0;
    const stat = { lastHits: [0, 0], denies: [0, 0], kills: [0, 0], casts: [0, 0] };
    for (const r of mine) {
      const side = isScript(r.a) ? 0 : 1;
      const won = r.winner === (side === 0 ? "A" : "B");
      const lost = r.winner === (side === 0 ? "B" : "A");
      if (won) wins++;
      if (lost) losses++;
      for (const key of ["lastHits", "denies", "kills", "casts"] as const) {
        stat[key][0] += r[key][side];
        stat[key][1] += r[key][1 - side];
      }
    }
    const per = (v: number[]): string => `${(v[0] / mine.length).toFixed(0)}:${(v[1] / mine.length).toFixed(0)}`;
    lines.push(
      [
        bot.padEnd(10),
        MODEL_OF[bot].padEnd(9),
        String(mine.length).padStart(7),
        String(wins).padStart(12),
        String(losses).padStart(11),
        String(mine.length - wins - losses).padStart(6),
        pct(wins / mine.length).padStart(7),
        per(stat.lastHits).padStart(14),
        per(stat.denies).padStart(11),
        per(stat.kills).padStart(10),
        per(stat.casts).padStart(11),
      ].join(" "),
    );
  }
  const bad = problems(records);
  for (const b of bad) lines.push("PROBLEM: " + b);
  return lines.join("\n");
}

/** Every bot against every other: one row per bot, then the matrix. */
export function formatTable(records: MatchRecord[], bots: string[] = SCRIPT_BOTS): string {
  const lines: string[] = [];
  if (records.length === 0) return "no matches";
  const present = bots.filter((b) => records.some((r) => name(r.a) === b || name(r.b) === b));
  const minutes = records.map((r) => r.minutes);
  lines.push(`${records[0].map} ${records[0].mode}: ${present.length} scripts, ${records.length} matches, ${Math.min(...minutes).toFixed(1)} to ${Math.max(...minutes).toFixed(1)} minutes`);
  lines.push("script       wins   matches   rate  95 % interval   kills  deaths  last hits  denies  casts   minutes");
  for (const bot of present) {
    const mine = records.filter((r) => name(r.a) === bot || name(r.b) === bot);
    let wins = 0;
    let kills = 0;
    let deaths = 0;
    let lastHits = 0;
    let denies = 0;
    let casts = 0;
    let mins = 0;
    for (const r of mine) {
      const side = name(r.a) === bot ? 0 : 1;
      if (r.winner === (side === 0 ? "A" : "B")) wins++;
      kills += r.kills[side];
      deaths += r.kills[1 - side];
      lastHits += r.lastHits[side];
      denies += r.denies[side];
      casts += r.casts[side];
      mins += r.minutes;
    }
    const n = mine.length;
    lines.push(
      [
        bot.padEnd(10),
        String(wins).padStart(6),
        String(n).padStart(9),
        pct(wins / n).padStart(6),
        interval(wilson(wins, n)).padStart(14),
        (kills / n).toFixed(1).padStart(7),
        (deaths / n).toFixed(1).padStart(7),
        (lastHits / n).toFixed(0).padStart(10),
        (denies / n).toFixed(0).padStart(7),
        (casts / n).toFixed(0).padStart(6),
        (mins / n).toFixed(1).padStart(9),
      ].join(" "),
    );
  }
  lines.push("");
  lines.push("wins of the row's script against the column's script, in percent of their matches:");
  lines.push(["".padEnd(10)].concat(present.map((b) => b.slice(0, 8).padStart(8))).join(" "));
  for (const row of present) {
    const cells = [row.padEnd(10)];
    for (const col of present) {
      if (row === col) {
        cells.push("-".padStart(8));
        continue;
      }
      const games = records.filter((r) => (name(r.a) === row && name(r.b) === col) || (name(r.a) === col && name(r.b) === row));
      if (games.length === 0) {
        cells.push("".padStart(8));
        continue;
      }
      const wins = games.filter((r) => r.winner === (name(r.a) === row ? "A" : "B")).length;
      cells.push(((wins / games.length) * 100).toFixed(0).padStart(8));
    }
    lines.push(cells.join(" "));
  }
  const bad = problems(records);
  lines.push("");
  lines.push(lengthLine(records));
  lines.push(bad.length === 0 ? "every match ended, no script was halted" : `${bad.length} PROBLEMS:`);
  for (const b of bad) lines.push("  " + b);
  return lines.join("\n");
}

/** Game minutes per second of computing, and where the time goes. */
export function formatSpeed(records: MatchRecord[]): string {
  const lines: string[] = [];
  if (records.length === 0) return "no matches";
  lines.push(`${records[0].map} ${records[0].mode}: speed with the same bot on every seat`);
  lines.push("bots                matches  game min  seconds  game min/s   of which: packing views   in Lua   rules core and the rest   instr/window (mean, peak)");
  const groups = new Map<string, MatchRecord[]>();
  for (const r of records) {
    const key = r.scripts > 0 ? "lua" : "typescript";
    groups.set(key, (groups.get(key) ?? []).concat(r));
  }
  for (const [key, list] of groups) {
    const game = list.reduce((n, r) => n + r.minutes, 0);
    const wall = list.reduce((n, r) => n + r.wallSeconds, 0);
    const pack = list.reduce((n, r) => n + r.packSeconds, 0);
    const lua = list.reduce((n, r) => n + r.luaSeconds, 0);
    const rest = wall - pack - lua;
    lines.push(
      [
        (key === "lua" ? "Lua scripts" : "TypeScript bots").padEnd(19),
        String(list.length).padStart(7),
        game.toFixed(0).padStart(9),
        wall.toFixed(1).padStart(8),
        (game / wall).toFixed(2).padStart(11),
        `${pack.toFixed(1)} s (${pct(pack / wall).trim()})`.padStart(26),
        `${lua.toFixed(1)} s (${pct(lua / wall).trim()})`.padStart(16),
        `${rest.toFixed(1)} s (${pct(rest / wall).trim()})`.padStart(22),
        key === "lua" ? `   ${Math.round(list.reduce((n, r) => n + r.instructionsMean, 0) / list.length)}, ${Math.max(...list.map((r) => r.instructionsPeak))}` : "",
      ].join(" "),
    );
  }
  return lines.join("\n");
}
