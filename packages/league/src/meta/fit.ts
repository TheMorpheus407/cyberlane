// Coefficients set together, against a panel.
//
// A coefficient of the price function that is set from one family of builds fits that family and overshoots for
// the others (docs/design/programs.md, 9.8; found in balance round 1). This file sets several at once: a
// panel of builds (the example scripts with their orders, what the searches found, whatever else should stay
// playable) plays a round robin with the fast TypeScript tactic under a vector of coefficients, and the vector is
// moved until no member of the panel wins or loses much against the rest. The measure is the mean squared
// distance of the members' rates from one half, plus a small charge for moving a coefficient far from where it
// stood, so that a coefficient the panel says nothing about stays where it is.
//
// Every vector plays the same seeds, so two vectors are compared on the same matches. The search is a
// coordinate search in the logarithm of each coefficient: sweep by sweep, each coefficient tries a step down
// and a step up and keeps the best; the step halves from sweep to sweep. It is slow and plain on purpose: every
// value it tried is in the trace, and the trace is the dose-response curve of each coefficient on this panel.
//
// What comes out is a proposal. The panel's orders are fixed while it runs, so a member that keeps buying what
// just got dearer looks weaker than a player would be; the orders are searched again afterwards
// (cli/orders.ts) and the result is measured in script play (cli/meta.ts).
import type { BuildSpec } from "@cyberlane/botclient";
import type { BuildBook } from "../scripts.ts";
import type { MatchJob } from "../search/jobs.ts";
import type { Pool } from "../search/pool.ts";
import type { LuaJob, LuaPool } from "./luaPool.ts";

export interface PanelMember {
  name: string;
  build: BuildSpec;
  /** Weight in the measure (a family with five variants should not count five times). */
  weight: number;
}

export interface FitOptions {
  map: string;
  mode: string;
  seeds: number[];
  maxMinutes: number;
  /** Coefficients to move, with the value they start from. */
  start: Record<string, number>;
  /** Largest factor by which a coefficient may leave its starting value, either way. */
  span: number;
  /** Factor of the first step; it shrinks to its square root with every sweep. */
  step: number;
  sweeps: number;
  /** Charge per squared natural logarithm of (value / start), in units of squared rate. */
  anchor: number;
}

export interface Evaluation {
  values: Record<string, number>;
  /** Rate of every member against the rest of the panel. */
  rates: number[];
  /** Weighted mean squared distance of the rates from one half. */
  spread: number;
  /** spread plus the charge for the distance from the starting values. */
  score: number;
  matches: number;
}

export interface FitTrace {
  sweep: number;
  coefficient: string;
  tried: { value: number; spread: number; score: number }[];
  kept: number;
}

export interface FitResult {
  options: FitOptions;
  members: string[];
  start: Evaluation;
  best: Evaluation;
  trace: FitTrace[];
  evaluations: number;
}

function key(values: Record<string, number>): string {
  return Object.keys(values)
    .sort()
    .map((k) => `${k}=${values[k]}`)
    .join(",");
}

/** A value with three significant digits: coefficients are written into a content file by hand. */
export function tidy(v: number): number {
  if (v === 0) return 0;
  const digits = 3 - Math.ceil(Math.log10(Math.abs(v)));
  const f = Math.pow(10, digits);
  return Math.round(v * f) / f;
}

/** The panel's round robin under a vector of coefficients: every pair, every seed, both sides. */
export async function evaluatePanel(pool: Pool, panel: PanelMember[], values: Record<string, number>, o: FitOptions): Promise<Evaluation> {
  const jobs: MatchJob[] = [];
  const meta: { i: number; j: number }[] = [];
  for (let i = 0; i < panel.length; i++) {
    for (let j = i + 1; j < panel.length; j++) {
      for (const seed of o.seeds) {
        for (const flip of [false, true]) {
          const a = flip ? panel[j] : panel[i];
          const b = flip ? panel[i] : panel[j];
          jobs.push({ map: o.map, mode: o.mode, seed, a: { name: a.name, build: a.build }, b: { name: b.name, build: b.build }, sampleMinutes: [], maxMinutes: o.maxMinutes, coefficients: values });
          meta.push(flip ? { i: j, j: i } : { i, j });
        }
      }
    }
  }
  const outcomes = await pool.run(jobs);
  const wins = panel.map(() => 0);
  const games = panel.map(() => 0);
  for (let k = 0; k < jobs.length; k++) {
    const { i, j } = meta[k];
    const w = outcomes[k].winner;
    const a = w === "A" ? 1 : w === "B" ? 0 : 0.5;
    wins[i] += a;
    wins[j] += 1 - a;
    games[i]++;
    games[j]++;
  }
  const rates = panel.map((_, i) => (games[i] > 0 ? wins[i] / games[i] : 0.5));
  let spread = 0;
  let total = 0;
  panel.forEach((m, i) => {
    spread += m.weight * (rates[i] - 0.5) * (rates[i] - 0.5);
    total += m.weight;
  });
  spread = total > 0 ? spread / total : 0;
  let charge = 0;
  for (const name of Object.keys(values)) {
    const d = Math.log(values[name] / o.start[name]);
    charge += o.anchor * d * d;
  }
  return { values: { ...values }, rates, spread, score: spread + charge, matches: jobs.length };
}

/** A panel member as the script league plays it: a bot type (`lua:bot-x`, `gen:<build>`) and its weight. */
export interface ScriptMember {
  name: string;
  type: string;
  weight: number;
}

/**
 * The same round robin in script play: the real yardstick, about fifteen times slower. The coefficients reach
 * the matches through CYBERLANE_PRICING, which the worker processes read when they start, so every vector gets
 * a pool of its own; the journal is shared and keeps the vectors apart by the content fingerprint.
 */
export async function evaluatePanelInScriptPlay(
  open: () => LuaPool,
  panel: ScriptMember[],
  book: BuildBook,
  values: Record<string, number>,
  o: FitOptions,
): Promise<Evaluation> {
  const before = process.env.CYBERLANE_PRICING;
  // Every coefficient of the run is in the patch, the ones at their starting value too: the fingerprint of a
  // vector must not depend on which of its values happen to differ from the file.
  process.env.CYBERLANE_PRICING = JSON.stringify(values, Object.keys(values).sort());
  const pool = open();
  try {
    const jobs: LuaJob[] = [];
    const meta: { i: number; j: number }[] = [];
    for (let i = 0; i < panel.length; i++) {
      for (let j = i + 1; j < panel.length; j++) {
        for (const seed of o.seeds) {
          jobs.push({ map: o.map, mode: o.mode, a: panel[i].type, b: panel[j].type, seed });
          meta.push({ i, j });
          jobs.push({ map: o.map, mode: o.mode, a: panel[j].type, b: panel[i].type, seed });
          meta.push({ i: j, j: i });
        }
      }
    }
    const records = await pool.run(jobs, book);
    const wins = panel.map(() => 0);
    const games = panel.map(() => 0);
    for (let k = 0; k < jobs.length; k++) {
      const { i, j } = meta[k];
      const a = records[k].winner === "A" ? 1 : records[k].winner === "B" ? 0 : 0.5;
      wins[i] += a;
      wins[j] += 1 - a;
      games[i]++;
      games[j]++;
    }
    const rates = panel.map((_, i) => (games[i] > 0 ? wins[i] / games[i] : 0.5));
    let spread = 0;
    let total = 0;
    panel.forEach((m, i) => {
      spread += m.weight * (rates[i] - 0.5) * (rates[i] - 0.5);
      total += m.weight;
    });
    spread = total > 0 ? spread / total : 0;
    let charge = 0;
    for (const name of Object.keys(values)) {
      const d = Math.log(values[name] / o.start[name]);
      charge += o.anchor * d * d;
    }
    return { values: { ...values }, rates, spread, score: spread + charge, matches: jobs.length };
  } finally {
    await pool.close();
    if (before === undefined) delete process.env.CYBERLANE_PRICING;
    else process.env.CYBERLANE_PRICING = before;
  }
}

/** The coordinate search. `onStep` is told every decision. `evaluate` replaces the TypeScript league (script play). */
export async function fitCoefficients(
  pool: Pool | null,
  panel: PanelMember[],
  o: FitOptions,
  onStep?: (t: FitTrace, best: Evaluation) => void,
  evaluate?: (values: Record<string, number>) => Promise<Evaluation>,
): Promise<FitResult> {
  const names = Object.keys(o.start);
  const seen = new Map<string, Evaluation>();
  let evaluations = 0;
  const at = async (values: Record<string, number>): Promise<Evaluation> => {
    const k = key(values);
    let e = seen.get(k);
    if (!e) {
      if (evaluate) e = await evaluate(values);
      else if (pool) e = await evaluatePanel(pool, panel, values, o);
      else throw new Error("fit: neither a pool nor an evaluation was given");
      seen.set(k, e);
      evaluations++;
    }
    return e;
  };
  const start = await at({ ...o.start });
  let best = start;
  const trace: FitTrace[] = [];
  let step = o.step;
  for (let sweep = 0; sweep < o.sweeps; sweep++) {
    for (const name of names) {
      const here = best.values[name];
      const lo = o.start[name] / o.span;
      const hi = o.start[name] * o.span;
      const candidates = [here / step, here * step].map((v) => tidy(Math.max(lo, Math.min(hi, v)))).filter((v) => v !== here);
      const tried = [{ value: here, spread: best.spread, score: best.score }];
      let next = best;
      for (const v of candidates) {
        const e = await at({ ...best.values, [name]: v });
        tried.push({ value: v, spread: e.spread, score: e.score });
        if (e.score < next.score) next = e;
      }
      best = next;
      const t: FitTrace = { sweep, coefficient: name, tried: tried.sort((a, b) => a.value - b.value), kept: best.values[name] };
      trace.push(t);
      onStep?.(t, best);
    }
    step = Math.sqrt(step);
  }
  return { options: o, members: panel.map((m) => m.name), start, best, trace, evaluations };
}

function pct(x: number): string {
  return (x * 100).toFixed(0).padStart(3) + " %";
}

export function formatFit(r: FitResult, panel: PanelMember[]): string {
  const lines: string[] = [];
  const o = r.options;
  lines.push(`${o.map} ${o.mode}: ${panel.length} panel members, round robin with the TypeScript tactic, seeds ${o.seeds.join(", ")} with swapped sides (${r.start.matches} matches per vector), ${r.evaluations} vectors`);
  lines.push("");
  lines.push(["coefficient".padEnd(24), "start".padStart(10), "fitted".padStart(10), "factor".padStart(8)].join(" "));
  for (const name of Object.keys(o.start)) lines.push([name.padEnd(24), String(o.start[name]).padStart(10), String(r.best.values[name]).padStart(10), (r.best.values[name] / o.start[name]).toFixed(2).padStart(8)].join(" "));
  lines.push("");
  const rms = (e: Evaluation): string => (Math.sqrt(e.spread) * 100).toFixed(1);
  lines.push(`distance of the members' rates from one half (root mean square, in points): ${rms(r.start)} at the start, ${rms(r.best)} fitted`);
  lines.push("");
  lines.push(["member".padEnd(22), "weight".padStart(7), "start".padStart(7), "fitted".padStart(7)].join(" "));
  panel.forEach((m, i) => lines.push([m.name.padEnd(22), m.weight.toFixed(2).padStart(7), pct(r.start.rates[i]).padStart(7), pct(r.best.rates[i]).padStart(7)].join(" ")));
  lines.push("");
  lines.push("Trace: what each coefficient was tried at, with the distance from one half in points (the value kept is marked):");
  for (const t of r.trace) {
    lines.push(`  sweep ${t.sweep + 1} ${t.coefficient.padEnd(22)} ${t.tried.map((x) => `${x.value}: ${(Math.sqrt(x.spread) * 100).toFixed(1)}${x.value === t.kept ? " *" : ""}`).join("   ")}`);
  }
  lines.push("");
  lines.push("The panel's purchase orders are fixed in this run: a member that keeps buying what got dearer looks weaker here than a player would be. Search the orders again and measure in script play before a value is taken.");
  return lines.join("\n");
}
