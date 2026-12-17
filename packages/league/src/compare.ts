// The league's build comparison: every build against every other over many seeds, each pairing played with the
// sides swapped, so that neither the map side nor the seed's persona decides. The result is a table of win
// rates next to the price of each build at fixed match times: a build that wins more than its price says is a
// price error to look at (docs/architecture.md, section 8).
import { BUILD_NAMES } from "@cyberlane/botclient";
import type { MatchContent } from "./content.ts";
import type { BotSpec } from "./match.ts";
import { runMatch } from "./match.ts";

export interface CompareOptions {
  seeds: number[];
  /** Builds to compare; defaults to all of them. */
  builds?: string[];
  /** Match times in minutes at which build prices are sampled. */
  sampleMinutes?: number[];
  maxMinutes?: number;
  /** Called after every match, for progress output. */
  onMatch?: (done: number, total: number) => void;
}

export interface PairResult {
  a: string;
  b: string;
  /** Matches won by build a, by build b, and draws or unfinished matches. */
  winsA: number;
  winsB: number;
  other: number;
}

export interface BuildResult {
  name: string;
  matches: number;
  wins: number;
  winRate: number;
  /** 95 % interval of the win rate (pooled comparison only). */
  low?: number;
  high?: number;
  /** Mean P(E) of the build at each sample time, over the matches that reached it. */
  priceAt: number[];
  /** Mean kills, deaths and casts per match and player. */
  kills: number;
  deaths: number;
  casts: number;
  /** Mean match length in minutes of the build's matches. */
  minutes: number;
}

export interface CompareResult {
  mode: string;
  map: string;
  seeds: number[];
  sampleMinutes: number[];
  builds: BuildResult[];
  pairs: PairResult[];
  matches: number;
  unfinished: number;
  gameMinutes: number;
  wallSeconds: number;
  /** Shortest and longest match in minutes. */
  shortest: number;
  longest: number;
}

interface Tally {
  matches: number;
  wins: number;
  priceSum: number[];
  priceN: number[];
  kills: number;
  deaths: number;
  casts: number;
  players: number;
  minutes: number;
}

/** A team of one build: every seat plays it, on the lanes of the mode's default roster. */
function team(content: MatchContent, build: string): BotSpec[] {
  return (content.mode.defaultBots ?? []).map((d) => ({ type: build, lane: d.lane }));
}

export function compareBuilds(content: MatchContent, options: CompareOptions): CompareResult {
  const names = options.builds ?? BUILD_NAMES;
  const sampleMinutes = options.sampleMinutes ?? [3, 6, 9, 12];
  const tally: Record<string, Tally> = {};
  for (const n of names) {
    tally[n] = { matches: 0, wins: 0, priceSum: sampleMinutes.map(() => 0), priceN: sampleMinutes.map(() => 0), kills: 0, deaths: 0, casts: 0, players: 0, minutes: 0 };
  }
  const pairs: PairResult[] = [];
  const total = ((names.length * (names.length - 1)) / 2) * options.seeds.length * 2;
  let done = 0;
  let unfinished = 0;
  let gameMinutes = 0;
  let wallSeconds = 0;
  let shortest = Infinity;
  let longest = 0;
  const teamSize = content.mode.teamSize;
  for (let i = 0; i < names.length; i++) {
    for (let j = i + 1; j < names.length; j++) {
      const pair: PairResult = { a: names[i], b: names[j], winsA: 0, winsB: 0, other: 0 };
      for (const seed of options.seeds) {
        for (const swapped of [false, true]) {
          const onA = swapped ? names[j] : names[i];
          const onB = swapped ? names[i] : names[j];
          const { summary } = runMatch(content, {
            seed,
            roster: team(content, onA),
            rosterB: team(content, onB),
            maxMinutes: options.maxMinutes ?? 60,
            sampleMinutes,
          });
          done++;
          const minutes = summary.durationSeconds / 60;
          gameMinutes += minutes;
          wallSeconds += summary.wallSeconds;
          shortest = Math.min(shortest, minutes);
          longest = Math.max(longest, minutes);
          if (!summary.finished) unfinished++;
          const winner = summary.winner === "A" ? onA : summary.winner === "B" ? onB : null;
          if (winner === pair.a) pair.winsA++;
          else if (winner === pair.b) pair.winsB++;
          else pair.other++;
          for (const [build, first] of [[onA, 0], [onB, teamSize]] as [string, number][]) {
            const t = tally[build];
            t.matches++;
            t.minutes += minutes;
            if (winner === build) t.wins++;
            for (let seat = first; seat < first + teamSize; seat++) {
              const p = summary.players[seat];
              t.kills += p.kills;
              t.deaths += p.deaths;
              t.casts += p.casts;
              t.players++;
              for (let k = 0; k < summary.priceSamples.length; k++) {
                t.priceSum[k] += summary.priceSamples[k].prices[seat];
                t.priceN[k]++;
              }
            }
          }
          options.onMatch?.(done, total);
        }
      }
      pairs.push(pair);
    }
  }
  const builds: BuildResult[] = names.map((name) => {
    const t = tally[name];
    return {
      name,
      matches: t.matches,
      wins: t.wins,
      winRate: t.matches > 0 ? t.wins / t.matches : 0,
      priceAt: t.priceSum.map((s, k) => (t.priceN[k] > 0 ? s / t.priceN[k] : 0)),
      kills: t.players > 0 ? t.kills / t.players : 0,
      deaths: t.players > 0 ? t.deaths / t.players : 0,
      casts: t.players > 0 ? t.casts / t.players : 0,
      minutes: t.matches > 0 ? t.minutes / t.matches : 0,
    };
  });
  return { mode: content.modeId, map: content.mapId, seeds: options.seeds, sampleMinutes, builds, pairs, matches: done, unfinished, gameMinutes, wallSeconds, shortest, longest };
}

function pct(x: number): string {
  return (x * 100).toFixed(0).padStart(3) + " %";
}

/** The comparison as text: one row per build, then the matrix of pairings. */
export function formatComparison(r: CompareResult): string {
  const lines: string[] = [];
  const perPair = r.seeds.length * 2;
  lines.push(`${r.map} ${r.mode}: ${r.builds.length} builds, ${r.seeds.length} seeds, sides swapped: ${perPair} matches per pairing, ${r.matches} in all`);
  lines.push(
    `match length ${r.shortest.toFixed(1)} to ${r.longest.toFixed(1)} minutes, ${r.unfinished} unfinished; ` +
      `${r.gameMinutes.toFixed(0)} game minutes in ${r.wallSeconds.toFixed(0)} s (${(r.gameMinutes / Math.max(1e-9, r.wallSeconds)).toFixed(1)} game minutes per second)`,
  );
  lines.push("");
  const head = ["build".padEnd(9), "wins".padStart(9), "rate".padStart(6)].concat(r.sampleMinutes.map((m) => `P@${m}min`.padStart(8))).concat(["K".padStart(5), "D".padStart(5), "casts".padStart(6), "min".padStart(5)]);
  lines.push(head.join(" "));
  for (const b of r.builds) {
    const row = [b.name.padEnd(9), `${b.wins}/${b.matches}`.padStart(9), pct(b.winRate).padStart(6)]
      .concat(b.priceAt.map((p) => p.toFixed(0).padStart(8)))
      .concat([b.kills.toFixed(1).padStart(5), b.deaths.toFixed(1).padStart(5), b.casts.toFixed(0).padStart(6), b.minutes.toFixed(1).padStart(5)]);
    lines.push(row.join(" "));
  }
  lines.push("");
  lines.push("wins of the row's build against the column's build, in percent of their matches:");
  lines.push(["".padEnd(9)].concat(r.builds.map((b) => b.name.slice(0, 8).padStart(8))).join(" "));
  for (const row of r.builds) {
    const cells: string[] = [row.name.padEnd(9)];
    for (const col of r.builds) {
      if (row.name === col.name) {
        cells.push("-".padStart(8));
        continue;
      }
      const p = r.pairs.find((x) => (x.a === row.name && x.b === col.name) || (x.a === col.name && x.b === row.name));
      if (!p) {
        cells.push("".padStart(8));
        continue;
      }
      const wins = p.a === row.name ? p.winsA : p.winsB;
      cells.push(((wins / perPair) * 100).toFixed(0).padStart(8));
    }
    lines.push(cells.join(" "));
  }
  return lines.join("\n");
}

/**
 * Builds whose win rate is out of line with their price: more than `margin` away from one half. With equal
 * Credits every build spends about the same, so a build that wins far more than half of its matches gets more
 * for its Credits than the others; one that wins far fewer gets less.
 */
export function outliers(r: CompareResult, margin = 0.15): { name: string; winRate: number; verdict: string }[] {
  const out: { name: string; winRate: number; verdict: string }[] = [];
  for (const b of r.builds) {
    if (b.winRate >= 0.5 + margin) out.push({ name: b.name, winRate: b.winRate, verdict: "wins more than its price says: underpriced, or played better than the others" });
    else if (b.winRate <= 0.5 - margin) out.push({ name: b.name, winRate: b.winRate, verdict: "wins less than its price says: overpriced, or played worse than the others" });
  }
  return out;
}
