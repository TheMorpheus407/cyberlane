// The search against a mixture: which build beats the field as it stands?
//
// The search of chapter 9 (search/search.ts) looks for builds that win more than their price lets expect, against
// a fixed group. This one asks the question the balance target asks: the field is the stable mixture of a
// population, every opponent weighs what the mixture gives it, and a candidate's score is its win rate against
// that. It plays with the fast TypeScript tactic; what it finds counts only once the generic script has
// confirmed it against the same mixture (meta/loop.ts).
import type { BuildSpec } from "@cyberlane/botclient";
import type { Preview, Prng } from "@cyberlane/sim";
import type { Genome } from "../search/genome.ts";
import { augmentGenome, crossover, genomeKey, mutate, randomLegalGenome, toBuildSpec } from "../search/genome.ts";
import type { Pool } from "../search/pool.ts";
import { CONTROL_PLANS } from "../search/search.ts";
import type { Measured, Opponent } from "./orders.ts";
import { emptyTally, playRound, weightedRate } from "./orders.ts";

export interface MixtureSearchOptions {
  map: string;
  mode: string;
  generations: number;
  /** New builds per generation. */
  population: number;
  elites: number;
  /** Share of every generation after the first that is drawn at random. */
  fresh: number;
  /** Seeds every build plays, seeds for the better half, and seeds for the best at the end. */
  rounds: [number, number, number];
  /** How many builds get the last stage. */
  finalists: number;
  seedBase: number;
  maxMinutes: number;
}

export function mixtureSearchDefaults(map: string, mode: string): MixtureSearchOptions {
  const district = map === "district";
  return {
    map,
    mode,
    generations: district ? 3 : 6,
    population: district ? 16 : 40,
    elites: district ? 6 : 10,
    fresh: 0.25,
    rounds: district ? [1, 1, 2] : [1, 2, 5],
    finalists: district ? 6 : 12,
    seedBase: 301,
    maxMinutes: district ? 60 : 40,
  };
}

export interface Found {
  id: string;
  origin: string;
  genome: Genome;
  build: BuildSpec;
  rate: number;
  low: number;
  high: number;
  games: number;
}

/** A build of a population as a genome the search can start from: its purchases without upgrades, its first cycle. */
export function genomeOfSpec(spec: BuildSpec): Genome {
  const steps = spec.opening.filter((s) => !("replace" in s));
  return { steps: JSON.parse(JSON.stringify(steps)) as Genome["steps"], plan: (spec.plans[0] ?? ["weapon", "integrity"]).slice() };
}

/**
 * Evolves builds against a weighted field. `seeds` are builds to start from (the population's own, and what
 * earlier passes found). Returns the finalists, best first, each with its rate against the field.
 */
export async function searchAgainst(
  pool: Pool,
  preview: Preview,
  rng: Prng,
  prefix: string,
  field: Opponent[],
  seeds: { origin: string; genome: Genome }[],
  o: MixtureSearchOptions,
  onGeneration?: (generation: number, measured: number, best: { id: string; rate: number }[]) => void,
): Promise<Found[]> {
  const weights = field.map((f) => f.weight);
  interface Entry {
    id: string;
    origin: string;
    genome: Genome;
    m: Measured;
  }
  const all: Entry[] = [];
  const seen = new Set<string>();
  const add = (list: Entry[], origin: string, genome: Genome): boolean => {
    const key = genomeKey(genome);
    if (seen.has(key)) return false;
    seen.add(key);
    const id = `${prefix}-${all.length + list.length + 1}`;
    list.push({ id, origin, genome, m: { name: id, build: toBuildSpec(genome, id), tally: emptyTally(field.length), rounds: 0 } });
    return true;
  };
  const rate = (e: Entry): number => weightedRate(e.m.tally, weights).rate;
  const lower = (e: Entry): number => weightedRate(e.m.tally, weights, 1).low;
  const byRate = (list: Entry[]): Entry[] => list.slice().sort((a, b) => rate(b) - rate(a) || (a.id < b.id ? -1 : 1));
  const upTo = async (list: Entry[], rounds: number): Promise<void> => {
    for (let r = 0; r < rounds; r++) {
      const need = list.filter((e) => e.m.rounds <= r).map((e) => e.m);
      if (need.length > 0) await playRound(pool, o.map, o.mode, o.seedBase + r, need, field, o.maxMinutes);
    }
  };
  for (let gen = 0; gen < o.generations; gen++) {
    const fresh: Entry[] = [];
    if (gen === 0) {
      for (const s of seeds) add(fresh, s.origin, s.genome);
      CONTROL_PLANS.forEach((plan, i) => add(fresh, `control ${i + 1} (Augments only)`, augmentGenome(plan)));
      for (let tries = 0; fresh.length < o.population + seeds.length && tries < o.population * 20; tries++) add(fresh, "random", randomLegalGenome(rng, preview));
    } else {
      // Parents: the builds whose rate is most surely high (one standard deviation below their rate).
      const parents = all.slice().sort((a, b) => lower(b) - lower(a) || (a.id < b.id ? -1 : 1)).slice(0, o.elites);
      const pickParent = (): Entry => parents[Math.min(rng.int(parents.length), rng.int(parents.length))];
      const bred = Math.round(o.population * (1 - o.fresh));
      for (let tries = 0; fresh.length < bred && tries < bred * 20 && parents.length > 0; tries++) {
        if (rng.next() < 0.7) {
          const p = pickParent();
          add(fresh, `mutation of ${p.id}`, mutate(rng, p.genome, preview));
        } else {
          const p = pickParent();
          const q = pickParent();
          if (p === q) continue;
          let child = crossover(rng, p.genome, q.genome, preview);
          if (rng.next() < 0.3) child = mutate(rng, child, preview);
          add(fresh, `cross of ${p.id} and ${q.id}`, child);
        }
      }
      for (let tries = 0; fresh.length < o.population && tries < o.population * 20; tries++) add(fresh, "random", randomLegalGenome(rng, preview));
    }
    await upTo(fresh, o.rounds[0]);
    await upTo(byRate(fresh).slice(0, Math.ceil(fresh.length / 2)), o.rounds[1]);
    for (const e of fresh) all.push(e);
    onGeneration?.(gen, all.length, byRate(all.filter((e) => e.m.rounds >= o.rounds[1])).slice(0, 3).map((e) => ({ id: e.id, rate: rate(e) })));
  }
  // The best of everything get the last stage: the rate of a build picked as the best of hundreds is too high
  // by selection, and more matches on the same build take most of that away.
  const finalists = all.slice().sort((a, b) => lower(b) - lower(a) || (a.id < b.id ? -1 : 1)).slice(0, o.finalists);
  await upTo(finalists, o.rounds[2]);
  return byRate(finalists).map((e) => {
    const r = weightedRate(e.m.tally, weights);
    return { id: e.id, origin: e.origin, genome: e.genome, build: e.m.build, rate: r.rate, low: r.low, high: r.high, games: r.games };
  });
}
