// The search for price errors: an evolutionary loop over builds. Every generation is measured against the
// reference group; the builds that win most above what their price lets expect become parents of the next one
// (mutation and crossover), and a share of each generation is drawn fresh so that the search keeps looking
// elsewhere too. Everything that was measured is kept: the report is made from all of it, not from the winners.
//
// The loop is deterministic: the generator is seeded and matches are deterministic. Together with the pool's
// journal that makes a search interruptible: started again with the same options it replays the matches it has
// from the journal and continues.
import type { BuildSpec } from "@cyberlane/botclient";
import { BUILDS, BUILD_NAMES } from "@cyberlane/botclient";
import type { Preview } from "@cyberlane/sim";
import { createPrng } from "@cyberlane/sim";
import type { EvalOptions } from "./evaluate.ts";
import { evaluateMany } from "./evaluate.ts";
import type { Focus, Genome } from "./genome.ts";
import { augmentGenome, crossover, fromBuildSpec, genomeKey, mutate, randomLegalGenome, setFocus, toBuildSpec } from "./genome.ts";
import type { TeamSpec } from "./jobs.ts";
import type { Pool } from "./pool.ts";
import type { Entry } from "./report.ts";
import { analyseEntries } from "./report.ts";

export interface SearchOptions {
  seed: number;
  generations: number;
  /** New builds per generation. */
  population: number;
  /** Parents taken from everything measured so far. */
  elites: number;
  /** Share of every generation after the first that is drawn at random instead of bred. */
  fresh: number;
  evaluation: EvalOptions;
  /** What the generator adds to every cast Program: a cost in Credits, or self-inflicted drawbacks. */
  focus?: Focus;
  /** Credits at which builds are priced for the report. */
  budget: number;
  margin: number;
}

/** Augment orders without Programs: the control group. Their excess shows what plain stats are worth. */
export const CONTROL_PLANS: string[][] = [
  ["weapon", "integrity", "weapon", "fireRate", "plating"],
  ["weapon", "weapon", "fireRate", "integrity", "plating"],
  ["integrity", "weapon", "plating", "weapon", "fireRate", "mobility"],
  ["integrity", "plating", "integrity", "firewall", "weapon"],
];

/**
 * The reference group: the registered builds, all of them dodging. Prices assume an opponent who plays and
 * counters perfectly, so a candidate is measured against opponents that step out of what can be dodged.
 */
export function referenceGroup(names: string[] = BUILD_NAMES): TeamSpec[] {
  return names.map((n) => {
    const build: BuildSpec = { ...BUILDS[n], name: `ref-${n}`, dodge: true };
    return { name: `ref-${n}`, build };
  });
}

export function teamOf(id: string, g: Genome): TeamSpec {
  return { name: id, build: toBuildSpec(g, id) };
}

export interface SearchProgress {
  generation: number;
  evaluated: number;
  best: { id: string; excess: number; rate: number }[];
}

export async function runSearch(pool: Pool, preview: Preview, o: SearchOptions, onGeneration?: (p: SearchProgress, entries: Entry[]) => void): Promise<Entry[]> {
  const rng = createPrng(o.seed);
  setFocus(o.focus ?? "none");
  const entries: Entry[] = [];
  const seen = new Set<string>();
  for (let gen = 0; gen < o.generations; gen++) {
    const fresh: { id: string; origin: string; genome: Genome }[] = [];
    const add = (origin: string, genome: Genome): boolean => {
      const key = genomeKey(genome);
      if (seen.has(key)) return false;
      seen.add(key);
      fresh.push({ id: `g${gen}-${fresh.length + 1}`, origin, genome });
      return true;
    };
    if (gen === 0) {
      CONTROL_PLANS.forEach((plan, i) => add(`control ${i + 1} (Augments only)`, augmentGenome(plan)));
      for (const name of BUILD_NAMES) if (BUILDS[name].opening.length > 0) add(`registered build ${name}`, fromBuildSpec(BUILDS[name]));
      for (let tries = 0; fresh.length < o.population && tries < o.population * 20; tries++) add("random", randomLegalGenome(rng, preview));
    } else {
      // Parents: the builds whose whole interval lies highest above their expectation.
      const report = analyseEntries(entries, preview, { budget: o.budget, margin: o.margin, z: o.evaluation.z });
      const ranked = report.findings.filter((f) => f.blocks.length > 0).sort((a, b) => b.excessLow - a.excessLow || (a.id < b.id ? -1 : 1));
      const parents = ranked.slice(0, o.elites).map((f) => entries.find((e) => e.id === f.id) as Entry);
      const pickParent = (): Entry => {
        // A small tournament: the better of two random parents.
        const a = rng.int(parents.length);
        const b = rng.int(parents.length);
        return parents[Math.min(a, b)];
      };
      const bred = Math.round(o.population * (1 - o.fresh));
      for (let tries = 0; fresh.length < bred && tries < bred * 20 && parents.length > 0; tries++) {
        if (rng.next() < 0.7) {
          const p = pickParent();
          add(`mutation of ${p.id}`, mutate(rng, p.genome, preview));
        } else {
          const p = pickParent();
          const q = pickParent();
          if (p === q) continue;
          let child = crossover(rng, p.genome, q.genome, preview);
          if (rng.next() < 0.3) child = mutate(rng, child, preview);
          add(`cross of ${p.id} and ${q.id}`, child);
        }
      }
      for (let tries = 0; fresh.length < o.population && tries < o.population * 20; tries++) add("random", randomLegalGenome(rng, preview));
    }
    const evals = await evaluateMany(
      pool,
      fresh.map((f) => teamOf(f.id, f.genome)),
      o.evaluation,
    );
    fresh.forEach((f, i) => entries.push({ id: f.id, generation: gen, origin: f.origin, genome: f.genome, evaluation: evals[i] }));
    if (onGeneration) {
      const report = analyseEntries(entries, preview, { budget: o.budget, margin: o.margin, z: o.evaluation.z });
      onGeneration({ generation: gen, evaluated: entries.length, best: report.findings.slice(0, 3).map((f) => ({ id: f.id, excess: f.excess, rate: f.rate })) }, entries);
    }
  }
  return entries;
}
