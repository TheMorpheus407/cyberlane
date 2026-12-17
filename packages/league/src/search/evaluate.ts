// Measures a build against a reference group: tournaments with swapped sides, round by round, until the result
// is clear or the limit is reached. A round is one seed against every reference build on both sides. After each
// round the Wilson interval of the win rate decides: a build whose interval lies inside the unremarkable band,
// or wholly above or below it, needs no more matches. That keeps a search fast: most builds are clear early.
import type { MatchJob, MatchOutcome, TeamSpec } from "./jobs.ts";
import type { Pool } from "./pool.ts";
import type { Interval } from "./stats.ts";
import { wilson } from "./stats.ts";

export interface EvalOptions {
  map: string;
  mode: string;
  /** The reference group every candidate plays. */
  refs: TeamSpec[];
  sampleMinutes: number[];
  maxMinutes: number;
  /** First seed; round r plays seed `seedBase + r`. */
  seedBase: number;
  minRounds: number;
  maxRounds: number;
  /** Win rates inside this band are unremarkable. */
  band: Interval;
  /** Width of the interval in standard deviations (1.96 = 95 %). */
  z: number;
  coefficients?: Record<string, number>;
}

/** One match from the candidate's point of view. */
export interface MatchRecord {
  ref: string;
  seed: number;
  side: "A" | "B";
  /** 1 won, 0 lost, 0.5 a draw or a match stopped by the safety limit. */
  result: number;
  /** Logarithm of the candidate's build price over the reference's, averaged over the sample times. */
  logRatio: number;
  minutes: number;
}

export interface Evaluation {
  name: string;
  games: number;
  /** Wins, with draws counted as halves. */
  wins: number;
  rate: number;
  interval: Interval;
  rounds: number;
  /** Why no more rounds were played: the interval was clear, or the limit was reached. */
  stopped: "inside" | "above" | "below" | "limit";
  records: MatchRecord[];
  /** Mean P(E) at the sample times, of the candidate and of its opponents. */
  priceAt: number[];
  refPriceAt: number[];
  kills: number;
  deaths: number;
  casts: number;
  minutes: number;
}

function logRatio(mine: MatchOutcome["a"], theirs: MatchOutcome["a"]): number {
  // A hundred Credits are added to both sides, so that a build that has bought nothing yet still has a ratio.
  const ratio = (a: number, b: number): number => Math.log((a + 100) / (b + 100));
  let sum = 0;
  let n = 0;
  for (let k = 0; k < mine.price.length; k++) {
    if (mine.price[k] < 0 || theirs.price[k] < 0) continue;
    sum += ratio(mine.price[k], theirs.price[k]);
    n++;
  }
  return n > 0 ? sum / n : ratio(mine.finalPrice, theirs.finalPrice);
}

interface Running {
  team: TeamSpec;
  ev: Evaluation;
  priceSum: number[];
  priceN: number[];
  refSum: number[];
  done: boolean;
}

function verdict(ev: Evaluation, o: EvalOptions): Evaluation["stopped"] | null {
  if (ev.interval.low > o.band.high) return "above";
  if (ev.interval.high < o.band.low) return "below";
  if (ev.interval.low > o.band.low && ev.interval.high < o.band.high) return "inside";
  return null;
}

/** Evaluates all candidates, round by round. Results are in the order of the candidates. */
export async function evaluateMany(pool: Pool, candidates: TeamSpec[], o: EvalOptions, onRound?: (round: number, active: number) => void): Promise<Evaluation[]> {
  const run: Running[] = candidates.map((team) => ({
    team,
    ev: { name: team.name, games: 0, wins: 0, rate: 0, interval: { low: 0, high: 1 }, rounds: 0, stopped: "limit", records: [], priceAt: [], refPriceAt: [], kills: 0, deaths: 0, casts: 0, minutes: 0 },
    priceSum: o.sampleMinutes.map(() => 0),
    priceN: o.sampleMinutes.map(() => 0),
    refSum: o.sampleMinutes.map(() => 0),
    done: false,
  }));
  for (let round = 0; round < o.maxRounds; round++) {
    const active = run.filter((r) => !r.done);
    if (active.length === 0) break;
    onRound?.(round, active.length);
    const jobs: MatchJob[] = [];
    const meta: { r: Running; ref: string; side: "A" | "B" }[] = [];
    const seed = o.seedBase + round;
    for (const r of active) {
      for (const ref of o.refs) {
        for (const side of ["A", "B"] as const) {
          const job: MatchJob = { map: o.map, mode: o.mode, seed, a: side === "A" ? r.team : ref, b: side === "A" ? ref : r.team, sampleMinutes: o.sampleMinutes, maxMinutes: o.maxMinutes };
          if (o.coefficients) job.coefficients = o.coefficients;
          jobs.push(job);
          meta.push({ r, ref: ref.name, side });
        }
      }
    }
    const outcomes = await pool.run(jobs);
    for (let k = 0; k < jobs.length; k++) {
      const { r, ref, side } = meta[k];
      const out = outcomes[k];
      const mine = side === "A" ? out.a : out.b;
      const theirs = side === "A" ? out.b : out.a;
      const result = out.winner === side ? 1 : out.winner === "draw" || out.winner === "none" ? 0.5 : 0;
      const ev = r.ev;
      ev.records.push({ ref, seed, side, result, logRatio: logRatio(mine, theirs), minutes: out.minutes });
      ev.games++;
      ev.wins += result;
      ev.kills += mine.kills;
      ev.deaths += mine.deaths;
      ev.casts += mine.casts;
      ev.minutes += out.minutes;
      for (let s = 0; s < mine.price.length; s++) {
        if (mine.price[s] < 0 || theirs.price[s] < 0) continue;
        r.priceSum[s] += mine.price[s];
        r.refSum[s] += theirs.price[s];
        r.priceN[s]++;
      }
    }
    for (const r of active) {
      const ev = r.ev;
      ev.rounds = round + 1;
      ev.rate = ev.wins / ev.games;
      ev.interval = wilson(ev.wins, ev.games, o.z);
      if (ev.rounds >= o.minRounds) {
        const v = verdict(ev, o);
        if (v !== null) {
          ev.stopped = v;
          r.done = true;
        }
      }
    }
  }
  return run.map((r) => {
    const ev = r.ev;
    ev.priceAt = r.priceSum.map((s, k) => (r.priceN[k] > 0 ? s / r.priceN[k] : 0));
    ev.refPriceAt = r.refSum.map((s, k) => (r.priceN[k] > 0 ? s / r.priceN[k] : 0));
    if (ev.games > 0) {
      ev.kills /= ev.games;
      ev.deaths /= ev.games;
      ev.casts /= ev.games;
      ev.minutes /= ev.games;
    }
    return ev;
  });
}
