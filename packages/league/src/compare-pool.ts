// The build comparison of compare.ts, played in parallel on the league's pool: same pairings, same result shape,
// plus a 95 % interval for every win rate.
import type { BuildResult, CompareResult, PairResult } from "./compare.ts";
import type { MatchJob, TeamSpec } from "./search/jobs.ts";
import type { Pool } from "./search/pool.ts";
import { wilson } from "./search/stats.ts";

export interface PoolCompareOptions {
  map: string;
  mode: string;
  seeds: number[];
  /** The field: registered builds by name, or builds given in full. */
  teams: TeamSpec[];
  sampleMinutes: number[];
  maxMinutes?: number;
  /** Coefficients that replace those of content/pricing.json. */
  coefficients?: Record<string, number>;
  onProgress?: (done: number, total: number) => void;
}

/**
 * Every team against every other over the seeds with swapped sides. Draws and unfinished matches count as half
 * a win for each side in the interval; the `wins` column counts wins only.
 */
export async function compareWithPool(pool: Pool, o: PoolCompareOptions): Promise<CompareResult> {
  const names = o.teams.map((t) => t.name);
  const jobs: MatchJob[] = [];
  const meta: { i: number; j: number; swapped: boolean }[] = [];
  for (let i = 0; i < names.length; i++) {
    for (let j = i + 1; j < names.length; j++) {
      for (const seed of o.seeds) {
        for (const swapped of [false, true]) {
          const a = swapped ? o.teams[j] : o.teams[i];
          const b = swapped ? o.teams[i] : o.teams[j];
          const job: MatchJob = { map: o.map, mode: o.mode, seed, a, b, sampleMinutes: o.sampleMinutes, maxMinutes: o.maxMinutes ?? 60 };
          if (o.coefficients) job.coefficients = o.coefficients;
          jobs.push(job);
          meta.push({ i, j, swapped });
        }
      }
    }
  }
  const started = process.hrtime.bigint();
  const outcomes = await pool.run(jobs, o.onProgress);
  const elapsed = Number(process.hrtime.bigint() - started) / 1e9;
  const tally = names.map(() => ({ matches: 0, wins: 0, half: 0, priceSum: o.sampleMinutes.map(() => 0), priceN: o.sampleMinutes.map(() => 0), kills: 0, deaths: 0, casts: 0, minutes: 0 }));
  const pairs = new Map<string, PairResult>();
  let unfinished = 0;
  let gameMinutes = 0;
  let shortest = Infinity;
  let longest = 0;
  for (let k = 0; k < jobs.length; k++) {
    const { i, j, swapped } = meta[k];
    const r = outcomes[k];
    const key = `${i}:${j}`;
    let pair = pairs.get(key);
    if (!pair) {
      pair = { a: names[i], b: names[j], winsA: 0, winsB: 0, other: 0 };
      pairs.set(key, pair);
    }
    gameMinutes += r.minutes;
    shortest = Math.min(shortest, r.minutes);
    longest = Math.max(longest, r.minutes);
    if (r.winner === "none") unfinished++;
    const winner = r.winner === "A" ? (swapped ? j : i) : r.winner === "B" ? (swapped ? i : j) : -1;
    if (winner === i) pair.winsA++;
    else if (winner === j) pair.winsB++;
    else pair.other++;
    const sides: [number, typeof r.a][] = [
      [swapped ? j : i, r.a],
      [swapped ? i : j, r.b],
    ];
    for (const [idx, side] of sides) {
      const t = tally[idx];
      t.matches++;
      t.minutes += r.minutes;
      if (winner === idx) t.wins++;
      else if (winner === -1) t.half++;
      t.kills += side.kills;
      t.deaths += side.deaths;
      t.casts += side.casts;
      for (let s = 0; s < side.price.length; s++) {
        if (side.price[s] < 0) continue;
        t.priceSum[s] += side.price[s];
        t.priceN[s]++;
      }
    }
  }
  const builds: BuildResult[] = names.map((name, idx) => {
    const t = tally[idx];
    const ci = wilson(t.wins + t.half / 2, t.matches);
    return {
      name,
      matches: t.matches,
      wins: t.wins,
      winRate: t.matches > 0 ? t.wins / t.matches : 0,
      low: ci.low,
      high: ci.high,
      priceAt: t.priceSum.map((s, k) => (t.priceN[k] > 0 ? s / t.priceN[k] : 0)),
      kills: t.matches > 0 ? t.kills / t.matches : 0,
      deaths: t.matches > 0 ? t.deaths / t.matches : 0,
      casts: t.matches > 0 ? t.casts / t.matches : 0,
      minutes: t.matches > 0 ? t.minutes / t.matches : 0,
    };
  });
  return { mode: o.mode, map: o.map, seeds: o.seeds, sampleMinutes: o.sampleMinutes, builds, pairs: [...pairs.values()], matches: jobs.length, unfinished, gameMinutes, wallSeconds: elapsed, shortest: jobs.length > 0 ? shortest : 0, longest };
}

/** The table of a comparison as Markdown rows, for the design documents. */
export function markdownComparison(r: CompareResult): string {
  const lines: string[] = [];
  lines.push(`| build | wins | rate | 95 % interval | ${r.sampleMinutes.map((m) => `P at ${m} min`).join(" | ")} | kills | deaths | casts |`);
  lines.push(`|---|---|---|---|${r.sampleMinutes.map(() => "---|").join("")}---|---|---|`);
  for (const b of r.builds) {
    const ci = b.low !== undefined && b.high !== undefined ? `${(b.low * 100).toFixed(0)} to ${(b.high * 100).toFixed(0)} %` : "";
    lines.push(`| ${b.name} | ${b.wins}/${b.matches} | ${(b.winRate * 100).toFixed(0)} % | ${ci} | ${b.priceAt.map((p) => p.toFixed(0)).join(" | ")} | ${b.kills.toFixed(1)} | ${b.deaths.toFixed(1)} | ${b.casts.toFixed(0)} |`);
  }
  return lines.join("\n");
}
