// Objectives (a) and (b) of the standing exploit hunt:
//   (a) Cheapest build beating the reference field above ceiling, by price band (<= 2500, <= 5000, <= 8000, uncapped)
//   (b) Highest win rate under a price cap across all 132 blocks and universal 23-stat scaling
import type { BuildSpec } from "@cyberlane/botclient";
import type { Preview } from "@cyberlane/sim";
import { createPrng } from "@cyberlane/sim";
import type { Evaluation } from "../search/evaluate.ts";
import { evaluateMany } from "../search/evaluate.ts";
import type { Genome } from "../search/genome.ts";
import { crossover, describeGenome, genomeKey, mutate, toBuildSpec } from "../search/genome.ts";
import type { Pool } from "../search/pool.ts";
import { referenceGroup } from "../search/search.ts";
import type { BlockCoverage } from "./blockCoverage.ts";
import { blockCoverage, blocksOfSpec, leastCovered } from "./blockCoverage.ts";
import { PRICE_BANDS, adversarialSeeds, fitSpecToBand, openingBuildPrice, randomBandGenome } from "./seeds.ts";
import { targetedCandidate } from "./targeted.ts";

export interface HuntCandidateRecord {
  id: string;
  generation: number;
  origin: string;
  bandId: string;
  openingPrice: number;
  summary: string;
  spec: BuildSpec;
  genome: Genome;
  screen: Evaluation;
  confirm: Evaluation | null;
  extraGames?: number;
}

export interface BandSummary {
  bandId: string;
  label: string;
  maxCredits: number;
  evaluated: number;
  confirmedCount: number;
  bestRate: number;
  bestId: string;
  bestPrice: number;
  bestSummary: string;
  breaches: HuntCandidateRecord[];
  cheapestBreach: HuntCandidateRecord | null;
}

export interface CombatHuntOptions {
  seed: number;
  /** Wall-clock deadline timestamp (`Date.now() + durationMs`). */
  deadlineMs: number;
  /** Maximum generations (safety cap; time budget normally stops first). */
  maxGenerations: number;
  population: number;
  winRateCeiling: number;
  confirmLowerBound: number;
  screenRounds: number;
  confirmRounds: number;
  /** Independent Stage-2 verification rounds run whenever Stage-1 confirm exceeds `winRateCeiling` (eliminates multiple-testing false positives). */
  verifyRounds?: number;
  map: string;
  mode: string;
  maxMinutes: number;
  /** Optional subset of reference build names (defaults to all 8 reference builds). */
  refNames?: string[];
  /** Blocks the hunt is asked to play: its fresh candidates carry the least-played of them (hunt/targeted.ts). */
  targetBlocks?: string[];
  /** Every block the coverage table lists (the register's ids). */
  blocks?: string[];
  onProgress?: (state: CombatHuntResult) => void;
}

export interface CombatHuntResult {
  generations: number;
  candidatesEvaluated: number;
  confirmedEvaluations: number;
  matchesPlayed: number;
  bands: BandSummary[];
  topOverall: HuntCandidateRecord[];
  breaches: HuntCandidateRecord[];
  breached: boolean;
  /** What the hunt played and found per block (hunt/blockCoverage.ts). */
  coverage: BlockCoverage[];
}

function summarizeCombat(records: HuntCandidateRecord[], generations: number, winRateCeiling: number, confirmLowerBound: number, blocks: string[]): CombatHuntResult {
  let matchesPlayed = 0;
  let confirmedEvaluations = 0;
  for (const r of records) {
    matchesPlayed += r.screen.games + (r.confirm?.games ?? 0) + (r.extraGames ?? 0);
    if (r.confirm) confirmedEvaluations++;
  }
  const effective = (r: HuntCandidateRecord): Evaluation => r.confirm ?? r.screen;
  const isBreach = (r: HuntCandidateRecord): boolean =>
    r.confirm !== null && r.confirm.rate > winRateCeiling && r.confirm.interval.low > confirmLowerBound;

  const bands: BandSummary[] = PRICE_BANDS.map((b) => {
    const inBand = records.filter((r) => r.openingPrice >= 0 && r.openingPrice <= b.maxCredits);
    const confirmed = inBand.filter((r) => r.confirm !== null);
    const sorted = (confirmed.length > 0 ? confirmed : inBand)
      .slice()
      .sort((x, y) => effective(y).rate - effective(x).rate || effective(y).interval.low - effective(x).interval.low);
    const best = sorted[0];
    const breaches = inBand.filter(isBreach).sort((x, y) => x.openingPrice - y.openingPrice || (y.confirm!.rate - x.confirm!.rate));
    return {
      bandId: b.id,
      label: b.label,
      maxCredits: b.maxCredits,
      evaluated: inBand.length,
      confirmedCount: confirmed.length,
      bestRate: best ? effective(best).rate : 0,
      bestId: best?.id ?? "none",
      bestPrice: best?.openingPrice ?? 0,
      bestSummary: best?.summary ?? "none",
      breaches,
      cheapestBreach: breaches[0] ?? null,
    };
  });

  const allBreaches = records.filter(isBreach).sort((a, b) => (b.confirm!.rate - a.confirm!.rate) || (a.openingPrice - b.openingPrice));
  const topOverall = records
    .filter((r) => r.confirm !== null)
    .sort((a, b) => (b.confirm!.rate - a.confirm!.rate) || (b.confirm!.interval.low - a.confirm!.interval.low))
    .slice(0, 15);

  return {
    generations,
    candidatesEvaluated: records.length,
    confirmedEvaluations,
    matchesPlayed,
    bands,
    topOverall,
    breaches: allBreaches,
    breached: allBreaches.length > 0,
    coverage: blockCoverage(records, blocks, winRateCeiling, confirmLowerBound),
  };
}

/** Runs multi-threaded evolutionary + red-team combat exploit search across all 4 price bands. */
export async function runCombatHunt(pool: Pool, preview: Preview, o: CombatHuntOptions): Promise<CombatHuntResult> {
  const rng = createPrng(o.seed);
  const refs = referenceGroup(o.refNames);
  const targets = o.targetBlocks ?? [];
  const unreachable = new Set<string>();
  const blocks = o.blocks ?? [];
  const records: HuntCandidateRecord[] = [];
  const seen = new Set<string>();
  const screenOpts = {
    map: o.map,
    mode: o.mode,
    refs,
    sampleMinutes: [3, 6, 9],
    maxMinutes: o.maxMinutes,
    seedBase: o.seed,
    minRounds: o.screenRounds,
    maxRounds: o.screenRounds,
    band: { low: 0.35, high: o.winRateCeiling },
    z: 1.64,
  };

  let gen = 0;
  while (gen < o.maxGenerations && (gen === 0 || Date.now() < o.deadlineMs)) {
    const batch: { id: string; origin: string; bandId: string; openingPrice: number; spec: BuildSpec; genome: Genome }[] = [];
    const pushItem = (origin: string, bandId: string, spec: BuildSpec, genome: Genome): boolean => {
      const key = `${bandId}:${genomeKey(genome)}`;
      if (seen.has(key)) return false;
      const price = openingBuildPrice(preview, spec);
      if (price < 0) return false;
      seen.add(key);
      const id = `h${gen}-${batch.length + 1}`;
      batch.push({ id, origin, bandId, openingPrice: price, spec: { ...spec, name: id, dodge: true }, genome });
      return true;
    };

    const fill = (): void => {
      let tries = 0;
      while (batch.length < o.population && tries < o.population * 15) {
        tries++;
        const band = PRICE_BANDS[batch.length % PRICE_BANDS.length];
        // A targeted hunt asks for the wanted block that has been played least, this batch included.
        const want = leastCovered([...records, ...batch], targets.filter((b) => !unreachable.has(b)));
        const made = want === null ? null : targetedCandidate(rng, preview, band, want);
        if (made) {
          pushItem(made.origin, band.id, made.spec, made.genome);
          continue;
        }
        // Neither the genome nor a catalogue starter produces this block: asking again would stall the hunt.
        if (want !== null) unreachable.add(want);
        const { genome } = randomBandGenome(rng, preview, band);
        const spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band.maxCredits);
        pushItem("random", band.id, spec, genome);
      }
    };

    if (gen === 0) {
      // Seed generation 0 with all red-team archetypes (and price-fitted variants for tight bands).
      const seeds = adversarialSeeds(preview);
      for (const s of seeds) {
        const band = PRICE_BANDS.find((b) => s.openingPrice <= b.maxCredits) ?? PRICE_BANDS[PRICE_BANDS.length - 1];
        pushItem(s.origin, band.id, s.spec, s.genome);
        if (s.openingPrice > 2500) {
          const fitted = fitSpecToBand(preview, s.spec, 2500);
          if (fitted.opening.length > 0) pushItem(`${s.origin} (<=2500)`, "band-2500", fitted, s.genome);
        }
      }
      // Fill remaining slots with random price-banded legal builds.
      fill();
    } else {
      // Breed from top performers across all bands (prioritizing high win rate & high lower bound).
      const ranked = records
        .slice()
        .sort((a, b) => {
          const ea = a.confirm ?? a.screen;
          const eb = b.confirm ?? b.screen;
          return eb.rate - ea.rate || eb.interval.low - ea.interval.low;
        });
      // A targeted hunt breeds from the best builds that carry a wanted block, and breeds less: most of its
      // matches go to blocks that have not been played enough.
      const wanted = targets.length > 0 ? ranked.filter((r) => blocksOfSpec(r.spec).some((b) => targets.includes(b))) : ranked;
      const elitePool = wanted.slice(0, Math.max(8, Math.min(24, Math.floor(wanted.length * 0.25))));
      const bredTarget = Math.round(o.population * (targets.length > 0 ? 0.3 : 0.7));
      let tries = 0;
      while (batch.length < bredTarget && tries < o.population * 15 && elitePool.length > 0) {
        tries++;
        const band = PRICE_BANDS[batch.length % PRICE_BANDS.length];
        const p1 = elitePool[Math.min(rng.int(elitePool.length), rng.int(elitePool.length))];
        let child: Genome;
        let origin: string;
        if (rng.next() < 0.72 || elitePool.length < 2) {
          child = mutate(rng, p1.genome, preview);
          if (rng.next() < 0.35) child = mutate(rng, child, preview);
          origin = `mutate(${p1.id})`;
        } else {
          const p2 = elitePool[rng.int(elitePool.length)];
          child = crossover(rng, p1.genome, p2.genome, preview);
          if (rng.next() < 0.4) child = mutate(rng, child, preview);
          origin = `cross(${p1.id},${p2.id})`;
        }
        const spec = fitSpecToBand(preview, toBuildSpec(child, "tmp"), band.maxCredits);
        pushItem(origin, band.id, spec, child);
      }
      // 30% fresh immigrants across all bands so the hunt never gets stuck in a local optimum.
      fill();
    }

    if (batch.length === 0) break;
    const screenEvals = await evaluateMany(
      pool,
      batch.map((b) => ({ name: b.id, build: b.spec })),
      { ...screenOpts, seedBase: o.seed + gen * 17 },
    );

    const genRecords: HuntCandidateRecord[] = batch.map((b, i) => ({
      id: b.id,
      generation: gen,
      origin: b.origin,
      bandId: b.bandId,
      openingPrice: b.openingPrice,
      summary: describeGenome(b.genome),
      spec: b.spec,
      genome: b.genome,
      screen: screenEvals[i],
      confirm: null,
    }));

    // Promote every promising candidate (rate >= 0.56 or top 2 in this generation) to full confirmation rounds!
    const sortedGen = genRecords.slice().sort((a, b) => b.screen.rate - a.screen.rate);
    const toConfirm: HuntCandidateRecord[] = [];
    for (let i = 0; i < sortedGen.length; i++) {
      const r = sortedGen[i];
      if (r.screen.rate >= 0.56 || i < 2) toConfirm.push(r);
      if (toConfirm.length >= 6) break;
    }

    if (toConfirm.length > 0 && o.confirmRounds > 0) {
      const confirmEvals = await evaluateMany(
        pool,
        toConfirm.map((r) => ({ name: r.id, build: r.spec })),
        {
          ...screenOpts,
          seedBase: o.seed + 10_000 + gen * 31,
          minRounds: o.confirmRounds,
          maxRounds: o.confirmRounds,
        },
      );
      for (let i = 0; i < toConfirm.length; i++) toConfirm[i].confirm = confirmEvals[i];

      // Stage-2 independent verification for any Stage-1 exceedance to eliminate multiple-testing false positives.
      const verifyRounds = o.verifyRounds ?? 0;
      if (verifyRounds > 0) {
        const flagged = toConfirm.filter((r) => r.confirm !== null && r.confirm.rate > o.winRateCeiling);
        if (flagged.length > 0) {
          const verifyEvals = await evaluateMany(
            pool,
            flagged.map((r) => ({ name: r.id, build: r.spec })),
            {
              ...screenOpts,
              seedBase: o.seed + 1_000_000 + gen * 97,
              minRounds: verifyRounds,
              maxRounds: verifyRounds,
            },
          );
          for (let i = 0; i < flagged.length; i++) {
            flagged[i].extraGames = (flagged[i].extraGames ?? 0) + (flagged[i].confirm?.games ?? 0);
            flagged[i].confirm = verifyEvals[i];
          }
        }
      }
    }

    for (const r of genRecords) records.push(r);
    gen++;
    o.onProgress?.(summarizeCombat(records, gen, o.winRateCeiling, o.confirmLowerBound, blocks));
  }

  return summarizeCombat(records, gen, o.winRateCeiling, o.confirmLowerBound, blocks);
}
