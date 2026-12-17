// Purchase orders that follow the prices.
//
// A player who sees new prices rewrites the order in which a script buys. The league does that here: for one
// way to play (a script's kit and tactic stay) it searches the order of purchases, the Augment cycle and the
// moment of each upgrade that wins most against a field, with the fast TypeScript tactic. What it finds is
// then confirmed with the script itself (cli/orders.ts); only that confirmation decides.
//
// The search is a small evolution with racing: many variants get one seed against the field, the better ones
// more, and the best of what was measured breed the next variants. Every candidate plays the same seeds, so
// two candidates are compared on the same matches.
import type { BuildSpec } from "@cyberlane/botclient";
import type { Prng, ProgramDef } from "@cyberlane/sim";
import type { MatchJob } from "../search/jobs.ts";
import type { Pool } from "../search/pool.ts";
import type { Interval } from "../search/stats.ts";
import type { Order, OrderStep } from "./playstyles.ts";
import { AUGMENTS_OF, HAND_ORDERS, specOf } from "./playstyles.ts";

/** What an order of a script may be made of. */
export interface OrderSpace {
  /** Programs every order buys, once each. */
  programs: string[];
  /** Upgrades an order may contain: one Program swapped for another. */
  upgrades: { from: string; to: string }[];
  augments: string[];
}

export const MAX_OPENING_AUGMENTS = 12;
export const MIN_CYCLE = 3;
export const MAX_CYCLE = 7;
/** Worth of build and purse together at which an upgrade may be set. */
export const UPGRADE_AT = [2500, 3500, 5000, 6000, 7000, 9000, 12000];

/** The space of a script's orders: the Programs and upgrades of its hand-written order, and every Augment its style allows. */
export function spaceOf(name: string, augments: string[]): OrderSpace {
  const hand = HAND_ORDERS[name];
  if (!hand) throw new Error(`no script "${name}"`);
  const programs: string[] = [];
  const upgrades: { from: string; to: string }[] = [];
  for (const step of hand.opening) {
    if ("replace" in step) upgrades.push({ from: step.replace, to: step.program });
    else if ("program" in step) programs.push(step.program);
  }
  const own = AUGMENTS_OF[name];
  return { programs, upgrades, augments: augments.filter((id) => own === undefined || own.includes(id)).sort() };
}

export function orderKey(order: Order): string {
  return JSON.stringify([order.opening, order.cycle]);
}

function cloneOrder(order: Order): Order {
  return { opening: order.opening.map((s) => ({ ...s })), cycle: order.cycle.slice() };
}

/**
 * Brings an order back into its space: every Program of the kit exactly once, an upgrade at most once and after
 * the Program it replaces, known Augments only, the opening and the cycle within their lengths.
 */
export function repairOrder(order: Order, space: OrderSpace): Order {
  const opening: OrderStep[] = [];
  const bought = new Set<string>();
  const upgraded = new Set<string>();
  let levels = 0;
  for (const step of order.opening) {
    if ("augment" in step) {
      if (space.augments.includes(step.augment) && levels < MAX_OPENING_AUGMENTS) {
        opening.push({ augment: step.augment });
        levels++;
      }
    } else if ("replace" in step) {
      const known = space.upgrades.some((u) => u.from === step.replace && u.to === step.program);
      if (known && !upgraded.has(step.replace)) {
        opening.push({ replace: step.replace, program: step.program, at: step.at });
        upgraded.add(step.replace);
      }
    } else if (space.programs.includes(step.program) && !bought.has(step.program)) {
      opening.push({ program: step.program });
      bought.add(step.program);
    }
  }
  for (const id of space.programs) if (!bought.has(id)) opening.push({ program: id });
  // An upgrade stands after the purchase of what it replaces.
  for (let i = 0; i < opening.length; i++) {
    const step = opening[i];
    if (!("replace" in step)) continue;
    const from = opening.findIndex((s) => !("replace" in s) && "program" in s && s.program === step.replace);
    if (from > i) {
      opening.splice(i, 1);
      opening.splice(from, 0, step);
      i--;
    }
  }
  let cycle = order.cycle.filter((id) => space.augments.includes(id)).slice(0, MAX_CYCLE);
  if (cycle.length === 0) cycle = ["weapon", "integrity", "plating"].filter((id) => space.augments.includes(id));
  while (cycle.length < MIN_CYCLE) cycle.push(cycle[cycle.length % Math.max(1, cycle.length)] ?? space.augments[0]);
  return { opening, cycle };
}

function pick<T>(rng: Prng, list: T[]): T {
  return list[rng.int(list.length)];
}

/** An Augment for a new step: mostly one the order already buys, sometimes any. */
function someAugment(rng: Prng, order: Order, space: OrderSpace): string {
  const used = order.cycle.concat(order.opening.flatMap((s) => ("augment" in s ? [s.augment] : [])));
  if (used.length > 0 && rng.next() < 0.6) return pick(rng, used);
  return pick(rng, space.augments);
}

/** One change to an order. The result is repaired, so it is always a legal order of the space. */
export function mutateOrder(rng: Prng, order: Order, space: OrderSpace): Order {
  const o = cloneOrder(order);
  const n = o.opening.length;
  const kind = rng.int(11);
  if (kind === 0 && n >= 2) {
    const i = rng.int(n - 1);
    [o.opening[i], o.opening[i + 1]] = [o.opening[i + 1], o.opening[i]];
  } else if (kind === 1 && n >= 2) {
    const [step] = o.opening.splice(rng.int(n), 1);
    o.opening.splice(rng.int(n), 0, step);
  } else if (kind === 2) {
    o.opening.splice(rng.int(n + 1), 0, { augment: someAugment(rng, o, space) });
  } else if (kind === 3) {
    const at = o.opening.map((s, i) => ("augment" in s ? i : -1)).filter((i) => i >= 0);
    if (at.length > 0) o.opening.splice(pick(rng, at), 1);
  } else if (kind === 4) {
    const at = o.opening.map((s, i) => ("augment" in s ? i : -1)).filter((i) => i >= 0);
    if (at.length > 0) o.opening[pick(rng, at)] = { augment: pick(rng, space.augments) };
  } else if (kind === 5) {
    o.cycle[rng.int(o.cycle.length)] = pick(rng, space.augments);
  } else if (kind === 6 && o.cycle.length < MAX_CYCLE) {
    o.cycle.splice(rng.int(o.cycle.length + 1), 0, someAugment(rng, o, space));
  } else if (kind === 7 && o.cycle.length > MIN_CYCLE) {
    o.cycle.splice(rng.int(o.cycle.length), 1);
  } else if (kind === 8 && o.cycle.length >= 2) {
    const i = rng.int(o.cycle.length);
    const j = rng.int(o.cycle.length);
    [o.cycle[i], o.cycle[j]] = [o.cycle[j], o.cycle[i]];
  } else if (kind === 9 && space.upgrades.length > 0) {
    const u = pick(rng, space.upgrades);
    const at = o.opening.findIndex((s) => "replace" in s && s.replace === u.from);
    if (at >= 0 && rng.next() < 0.4) o.opening.splice(at, 1);
    else if (at >= 0) o.opening[at] = { replace: u.from, program: u.to, at: pick(rng, UPGRADE_AT) };
    else o.opening.push({ replace: u.from, program: u.to, at: pick(rng, UPGRADE_AT) });
  } else {
    // A Program later or earlier by a few places: when a Program is bought is the largest single choice.
    const at = o.opening.map((s, i) => (!("augment" in s) && !("replace" in s) ? i : -1)).filter((i) => i >= 0);
    if (at.length > 0) {
      const i = pick(rng, at);
      const [step] = o.opening.splice(i, 1);
      const to = Math.max(0, Math.min(o.opening.length, i + (rng.next() < 0.5 ? -1 : 1) * (1 + rng.int(3))));
      o.opening.splice(to, 0, step);
    }
  }
  return repairOrder(o, space);
}

/** A variant some changes away. */
export function varyOrder(rng: Prng, order: Order, space: OrderSpace, changes: number): Order {
  let o = order;
  for (let i = 0; i < changes; i++) o = mutateOrder(rng, o, space);
  return o;
}

// ---- measuring ----------------------------------------------------------------------------------------------

/** An opponent of the field with its weight (weights need not add up to one). */
export interface Opponent {
  name: string;
  build: BuildSpec;
  weight: number;
}

export interface Tally {
  /** Wins (draws as halves) and games per opponent, in the order of the field. */
  wins: number[];
  games: number[];
}

export function emptyTally(n: number): Tally {
  return { wins: new Array<number>(n).fill(0), games: new Array<number>(n).fill(0) };
}

/**
 * The win rate against a weighted field with its 95 % interval: the weighted mean of the rates against each
 * opponent, with the variance of a stratified sample. Opponents without a game are left out (and the weights
 * of the others scaled up); half a game is added to each side of every opponent for the variance, so that
 * 0 of 4 does not pass for certainty.
 */
export function weightedRate(tally: Tally, weights: number[], z = 1.96): Interval & { rate: number; games: number } {
  let total = 0;
  for (let j = 0; j < weights.length; j++) if (tally.games[j] > 0) total += weights[j];
  if (!(total > 0)) return { rate: 0.5, low: 0, high: 1, games: 0 };
  let rate = 0;
  let variance = 0;
  let games = 0;
  for (let j = 0; j < weights.length; j++) {
    const n = tally.games[j];
    if (n <= 0) continue;
    const w = weights[j] / total;
    rate += (w * tally.wins[j]) / n;
    const smoothed = (tally.wins[j] + 0.5) / (n + 1);
    variance += (w * w * smoothed * (1 - smoothed)) / n;
    games += n;
  }
  const half = z * Math.sqrt(variance);
  return { rate, low: Math.max(0, rate - half), high: Math.min(1, rate + half), games };
}

export interface Measured {
  name: string;
  build: BuildSpec;
  tally: Tally;
  rounds: number;
}

/** Plays one more seed (both sides) of every candidate against every opponent and adds the results. */
export async function playRound(pool: Pool, map: string, mode: string, seed: number, candidates: Measured[], field: Opponent[], maxMinutes: number): Promise<void> {
  const jobs: MatchJob[] = [];
  const meta: { c: Measured; j: number; side: "A" | "B" }[] = [];
  for (const c of candidates) {
    for (let j = 0; j < field.length; j++) {
      for (const side of ["A", "B"] as const) {
        const mine = { name: c.name, build: c.build };
        const theirs = { name: field[j].name, build: field[j].build };
        jobs.push({ map, mode, seed, a: side === "A" ? mine : theirs, b: side === "A" ? theirs : mine, sampleMinutes: [], maxMinutes });
        meta.push({ c, j, side });
      }
    }
  }
  const outcomes = await pool.run(jobs);
  for (let k = 0; k < jobs.length; k++) {
    const { c, j, side } = meta[k];
    const w = outcomes[k].winner;
    c.tally.games[j]++;
    c.tally.wins[j] += w === side ? 1 : w === "draw" || w === "none" ? 0.5 : 0;
  }
  for (const c of candidates) c.rounds++;
}

export interface OrderSearchOptions {
  map: string;
  mode: string;
  seed: number;
  generations: number;
  /** New variants per generation. */
  variants: number;
  /** How many of a generation get the second stage of seeds, and how many the third. */
  second: number;
  third: number;
  /** Seeds after the first, second and third stage. */
  rounds: [number, number, number];
  seedBase: number;
  maxMinutes: number;
}

export function orderSearchDefaults(map: string, mode: string): OrderSearchOptions {
  const district = map === "district";
  return {
    map,
    mode,
    seed: 1,
    generations: district ? 3 : 4,
    variants: district ? 10 : 20,
    second: district ? 4 : 8,
    third: district ? 2 : 3,
    rounds: district ? [1, 2, 3] : [1, 3, 6],
    seedBase: 201,
    maxMinutes: district ? 60 : 40,
  };
}

export interface OrderResult {
  order: Order;
  rate: number;
  low: number;
  high: number;
  games: number;
}

/**
 * Searches the orders of one script. `start` are the orders to begin from (the present one first); `field`
 * is what it plays against. Returns everything that reached the last stage, best first, and the starting
 * orders with what they scored.
 */
export async function searchOrders(
  pool: Pool,
  rng: Prng,
  name: string,
  kit: Record<string, ProgramDef>,
  space: OrderSpace,
  start: Order[],
  field: Opponent[],
  o: OrderSearchOptions,
  onGeneration?: (generation: number, best: OrderResult, measured: number) => void,
): Promise<{ ranked: OrderResult[]; start: OrderResult[] }> {
  const weights = field.map((f) => f.weight);
  const all = new Map<string, { order: Order; m: Measured }>();
  const entry = (order: Order): { order: Order; m: Measured } | null => {
    const fixed = repairOrder(order, space);
    const key = orderKey(fixed);
    if (all.has(key)) return null;
    const e = { order: fixed, m: { name: `${name}#${all.size + 1}`, build: specOf(`${name}#${all.size + 1}`, fixed, kit), tally: emptyTally(field.length), rounds: 0 } };
    all.set(key, e);
    return e;
  };
  const rate = (e: { m: Measured }): number => weightedRate(e.m.tally, weights).rate;
  const upTo = async (list: { m: Measured }[], rounds: number): Promise<void> => {
    for (let r = 0; r < rounds; r++) {
      const need = list.filter((e) => e.m.rounds <= r).map((e) => e.m);
      // Every candidate plays the same seeds in the same order: seed r is the r-th seed of each.
      if (need.length > 0) await playRound(pool, o.map, o.mode, o.seedBase + r, need, field, o.maxMinutes);
    }
  };
  const starters = start.map((s) => entry(s)).filter((e): e is { order: Order; m: Measured } => e !== null);
  // The starting orders are measured in full: they are what every variant has to beat.
  await upTo(starters, o.rounds[2]);
  const finished = (): { order: Order; m: Measured }[] => [...all.values()].filter((e) => e.m.rounds >= o.rounds[2]).sort((a, b) => rate(b) - rate(a) || (a.m.name < b.m.name ? -1 : 1));
  for (let gen = 0; gen < o.generations; gen++) {
    const parents = finished().slice(0, 4);
    const fresh: { order: Order; m: Measured }[] = [];
    for (let tries = 0; fresh.length < o.variants && tries < o.variants * 30; tries++) {
      // The best parent breeds most; early generations change more at once.
      const parent = parents[Math.min(parents.length - 1, Math.floor(rng.next() * rng.next() * parents.length))];
      const e = entry(varyOrder(rng, parent.order, space, 1 + rng.int(gen === 0 ? 4 : 2)));
      if (e) fresh.push(e);
    }
    await upTo(fresh, o.rounds[0]);
    const byRate = (list: { order: Order; m: Measured }[]): { order: Order; m: Measured }[] => list.slice().sort((a, b) => rate(b) - rate(a) || (a.m.name < b.m.name ? -1 : 1));
    const second = byRate(fresh).slice(0, o.second);
    await upTo(second, o.rounds[1]);
    const third = byRate(second).slice(0, o.third);
    await upTo(third, o.rounds[2]);
    if (onGeneration) {
      const best = finished()[0];
      const r = weightedRate(best.m.tally, weights);
      onGeneration(gen, { order: best.order, rate: r.rate, low: r.low, high: r.high, games: r.games }, all.size);
    }
  }
  const result = (e: { order: Order; m: Measured }): OrderResult => {
    const r = weightedRate(e.m.tally, weights);
    return { order: e.order, rate: r.rate, low: r.low, high: r.high, games: r.games };
  };
  return { ranked: finished().map(result), start: starters.map(result) };
}
