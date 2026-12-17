// Measured rates of play: what bots reach per minute in real matches, next to what the price function assumes.
// Recharge sources are priced by "the highest rate reachable in play", basic attacks by the share of attacks
// that land on each class of target. Both were estimates in the first draft; this turns match telemetry into
// the numbers (mean, median and 90th percentile per player and match, for all players and for winners).
import type { MatchJob, MatchOutcome, TeamSpec } from "./search/jobs.ts";
import type { Pool } from "./search/pool.ts";
import { mean, quantile } from "./search/stats.ts";
import { TARGET_CLASSES } from "./telemetry.ts";

export interface RateRow {
  name: string;
  unit: string;
  all: { mean: number; median: number; p90: number };
  winners: { mean: number; median: number; p90: number };
}

export interface RatesResult {
  map: string;
  mode: string;
  matches: number;
  players: number;
  rows: RateRow[];
}

export interface RatesOptions {
  map: string;
  mode: string;
  seeds: number[];
  teams: TeamSpec[];
  maxMinutes: number;
  coefficients?: Record<string, number>;
}

/** Plays the field against itself with telemetry and aggregates per player and match. */
export async function measureRates(pool: Pool, o: RatesOptions): Promise<RatesResult> {
  const jobs: MatchJob[] = [];
  for (let i = 0; i < o.teams.length; i++) {
    for (let j = i + 1; j < o.teams.length; j++) {
      for (const seed of o.seeds) {
        for (const swapped of [false, true]) {
          const job: MatchJob = { map: o.map, mode: o.mode, seed, a: swapped ? o.teams[j] : o.teams[i], b: swapped ? o.teams[i] : o.teams[j], sampleMinutes: [], maxMinutes: o.maxMinutes, telemetry: true };
          if (o.coefficients) job.coefficients = o.coefficients;
          jobs.push(job);
        }
      }
    }
  }
  const outcomes: MatchOutcome[] = await pool.run(jobs);
  const series: Record<string, { all: number[]; winners: number[]; unit: string }> = {};
  const order: string[] = [];
  const note = (name: string, unit: string, value: number, won: boolean): void => {
    if (!series[name]) {
      series[name] = { all: [], winners: [], unit };
      order.push(name);
    }
    series[name].all.push(value);
    if (won) series[name].winners.push(value);
  };
  let players = 0;
  for (const out of outcomes) {
    const t = out.telemetry;
    if (!t) continue;
    const half = t.length / 2;
    for (const s of t) {
      if (s.aliveSeconds < 60) continue;
      players++;
      const won = out.winner === (s.seat < half ? "A" : "B");
      const minutes = s.aliveSeconds / 60;
      const slots = Math.max(1, s.attackSlots);
      let landed = 0;
      for (const c of TARGET_CLASSES) landed += s.attackHits[c];
      note("basic attacks landed, share of the attacks possible", "share", landed / slots, won);
      for (const c of TARGET_CLASSES) note(`basic attacks on ${c}, share of the attacks possible`, "share", s.attackHits[c] / slots, won);
      for (const c of TARGET_CLASSES) note(`basic attack hits on ${c}`, "per minute", s.attackHits[c] / minutes, won);
      for (const c of TARGET_CLASSES) note(`Program hits on ${c}`, "per minute", s.programHits[c] / minutes, won);
      const attackTotal = TARGET_CLASSES.reduce((sum, c) => sum + s.attackDamage[c], 0);
      const programTotal = TARGET_CLASSES.reduce((sum, c) => sum + s.programDamage[c], 0);
      for (const c of TARGET_CLASSES) if (attackTotal > 0) note(`share of basic attack damage on ${c}`, "share", s.attackDamage[c] / attackTotal, won);
      if (programTotal > 0) for (const c of TARGET_CLASSES) note(`share of Program damage on ${c}`, "share", s.programDamage[c] / programTotal, won);
      note("last hits on enemy Drones", "per minute", (s.lastHitsByAttack + s.lastHitsByProgram) / minutes, won);
      if (programTotal > 0) note("last hits on enemy Drones by Programs", "per minute", s.lastHitsByProgram / minutes, won);
      note("denies", "per minute", s.denies / minutes, won);
      note("takedowns (kills and assists)", "per minute", s.takedowns / minutes, won);
      note("metres walked", "per minute", s.metres / minutes, won);
      const pool = s.maxIntegritySeconds / s.aliveSeconds;
      for (const c of ["enemyOperative", "enemyDrone", "neutral", "structure"]) note(`Integrity lost to ${c}, in pools`, "per minute", s.damageTaken[c] / pool / minutes, won);
      note("casts", "per minute", s.casts / minutes, won);
      note("engagements with enemy Operatives", "per minute", s.engagements / minutes, won);
      note("time in engagements", "share", s.engagedSeconds / s.aliveSeconds, won);
      if (s.engagements > 0) note("length of an engagement", "seconds", s.engagedSeconds / s.engagements, won);
      note("time standing still", "share", s.stillSeconds / s.aliveSeconds, won);
      note("time in cover", "share", s.coverSeconds / s.aliveSeconds, won);
    }
  }
  const stat = (v: number[]): { mean: number; median: number; p90: number } => ({ mean: mean(v), median: quantile(v, 0.5), p90: quantile(v, 0.9) });
  return { map: o.map, mode: o.mode, matches: outcomes.length, players, rows: order.map((name) => ({ name, unit: series[name].unit, all: stat(series[name].all), winners: stat(series[name].winners) })) };
}

export function formatRates(r: RatesResult): string {
  const f = (x: number): string => (x >= 100 ? x.toFixed(0) : x >= 10 ? x.toFixed(1) : x.toFixed(2)).padStart(7);
  const lines: string[] = [];
  lines.push(`${r.map} ${r.mode}: ${r.matches} matches, ${r.players} players (per player and match, alive at least a minute)`);
  lines.push(["".padEnd(58), "all: mean", " median", "    p90", " | winners: mean", " median", "    p90"].join(""));
  for (const row of r.rows) lines.push([`${row.name} (${row.unit})`.padEnd(58), "  ", f(row.all.mean), f(row.all.median), f(row.all.p90), " |         ", f(row.winners.mean), f(row.winners.median), f(row.winners.p90)].join(""));
  return lines.join("\n");
}
