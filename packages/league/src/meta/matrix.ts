// The table of a population (who beats whom, how often) and what follows from it: the stable mixture, how
// sure it is, and how a candidate fares against it.
import type { Prng } from "@cyberlane/sim";
import type { MatchRecord } from "../scriptLeague.ts";
import type { Interval } from "../search/stats.ts";
import { exploitability, nashMixture, ratesAgainst } from "./nash.ts";

export interface Cell {
  games: number;
  /** Wins of the row against the column, draws and unfinished matches as halves. */
  wins: number;
}

/** Wins and games of every bot type against every other, from match records. Types not in `types` are ignored. */
export function tableOf(types: string[], records: MatchRecord[]): Cell[][] {
  const at = new Map(types.map((t, i) => [t, i]));
  const cells: Cell[][] = types.map(() => types.map(() => ({ games: 0, wins: 0 })));
  for (const r of records) {
    const i = at.get(r.a);
    const j = at.get(r.b);
    if (i === undefined || j === undefined || i === j) continue;
    const a = r.winner === "A" ? 1 : r.winner === "B" ? 0 : 0.5;
    cells[i][j].games++;
    cells[i][j].wins += a;
    cells[j][i].games++;
    cells[j][i].wins += 1 - a;
  }
  return cells;
}

/** Win rates of a table; one half on the diagonal and for pairs that never met. */
export function ratesOf(cells: Cell[][]): number[][] {
  return cells.map((row, i) => row.map((c, j) => (i === j || c.games === 0 ? 0.5 : c.wins / c.games)));
}

/** Standard normal by Box and Muller. */
function normal(rng: Prng): number {
  const u = Math.max(1e-12, rng.next());
  return Math.sqrt(-2 * Math.log(u)) * Math.cos(6.283185307179586 * rng.next());
}

/** A draw from Binomial(n, p): exact for small n, the normal approximation above. */
function binomial(rng: Prng, n: number, p: number): number {
  if (n <= 60) {
    let k = 0;
    for (let i = 0; i < n; i++) if (rng.next() < p) k++;
    return k;
  }
  return Math.max(0, Math.min(n, Math.round(n * p + Math.sqrt(n * p * (1 - p)) * normal(rng))));
}

/**
 * A table as it could have come out as well: every pair's wins drawn again from its measured rate (pulled a
 * little toward one half, so that 40 of 40 is not taken for a certainty).
 */
export function resample(cells: Cell[][], rng: Prng): Cell[][] {
  const n = cells.length;
  const out: Cell[][] = cells.map((row) => row.map((c) => ({ ...c })));
  for (let i = 0; i < n; i++) {
    for (let j = i + 1; j < n; j++) {
      const c = cells[i][j];
      if (c.games === 0) continue;
      const p = (c.wins + 0.5) / (c.games + 1);
      const wins = binomial(rng, c.games, p);
      out[i][j] = { games: c.games, wins };
      out[j][i] = { games: c.games, wins: c.games - wins };
    }
  }
  return out;
}

export interface MixtureReport {
  /** The equilibrium of the measured table. */
  weights: number[];
  /** Win rate of every member against that mixture (one half for its support, less for the rest). */
  against: number[];
  /** Over tables drawn again: mean weight, the 5th and 95th percentile, and how often the weight was 5 % or more. */
  mean: number[];
  low: number[];
  high: number[];
  present: number[];
  /**
   * How far the measured mixture can be beaten on tables drawn again: the 5th, 50th and 95th percentile of the
   * best member's rate against it. This is the uncertainty of "nobody in the population beats the mixture".
   */
  bestAgainst: { low: number; median: number; high: number };
  rounds: number;
}

function quantile(sorted: number[], q: number): number {
  if (sorted.length === 0) return 0;
  const pos = (sorted.length - 1) * q;
  const lo = Math.floor(pos);
  const hi = Math.ceil(pos);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - lo);
}

/** The stable mixture of a table and its uncertainty from `rounds` tables drawn again (seeded: repeatable). */
export function mixtureOf(cells: Cell[][], rng: Prng, rounds = 400): MixtureReport {
  const n = cells.length;
  const rates = ratesOf(cells);
  const weights = nashMixture(rates);
  const samples: number[][] = Array.from({ length: n }, () => []);
  const best: number[] = [];
  for (let r = 0; r < rounds; r++) {
    const again = ratesOf(resample(cells, rng));
    const w = nashMixture(again);
    for (let i = 0; i < n; i++) samples[i].push(w[i]);
    best.push(0.5 + exploitability(again, weights));
  }
  for (const s of samples) s.sort((a, b) => a - b);
  best.sort((a, b) => a - b);
  return {
    weights,
    against: ratesAgainst(rates, weights),
    mean: samples.map((s) => (s.length > 0 ? s.reduce((x, y) => x + y, 0) / s.length : 0)),
    low: samples.map((s) => quantile(s, 0.05)),
    high: samples.map((s) => quantile(s, 0.95)),
    present: samples.map((s) => (s.length > 0 ? s.filter((x) => x >= 0.05).length / s.length : 0)),
    bestAgainst: { low: quantile(best, 0.05), median: quantile(best, 0.5), high: quantile(best, 0.95) },
    rounds,
  };
}

/**
 * A candidate's win rate against a mixture, from its cells against the members: the weighted mean with the
 * interval of a stratified sample (the same sum as orders.weightedRate, on cells).
 */
export function rateAgainstMixture(row: Cell[], mixture: number[], z = 1.96): Interval & { rate: number; games: number } {
  let total = 0;
  for (let j = 0; j < mixture.length; j++) if (row[j].games > 0) total += mixture[j];
  if (!(total > 0)) return { rate: 0.5, low: 0, high: 1, games: 0 };
  let rate = 0;
  let variance = 0;
  let games = 0;
  for (let j = 0; j < mixture.length; j++) {
    const c = row[j];
    if (c.games <= 0 || mixture[j] <= 0) continue;
    const w = mixture[j] / total;
    rate += (w * c.wins) / c.games;
    const p = (c.wins + 0.5) / (c.games + 1);
    variance += (w * w * p * (1 - p)) / c.games;
    games += c.games;
  }
  const half = z * Math.sqrt(variance);
  return { rate, low: Math.max(0, rate - half), high: Math.min(1, rate + half), games };
}
