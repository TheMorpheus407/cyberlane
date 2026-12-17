// Objectives (a) and (b) of the standing exploit hunt:
//   (a) Cheapest build beating the reference field above ceiling, by price band (<= 2500, <= 5000, <= 8000, uncapped)
//   (b) Highest win rate under a price cap across all 132 blocks and universal 23-stat scaling
#include "league/hunt/combatSearch.h"

#include "league/host.h"
#include "league/hunt/seeds.h"
#include "league/hunt/targeted.h"
#include "league/search/search.h"
#include "sim/math/prng.h"

namespace cl::league {

static base::Ref<CombatHuntResult> summarizeCombat(base::Array<base::Ref<HuntCandidateRecord>> records, double generations, double winRateCeiling,
                                                   double confirmLowerBound, base::Array<std::string> blocks);

static base::Ref<CombatHuntResult> summarizeCombat(base::Array<base::Ref<HuntCandidateRecord>> records, double generations, double winRateCeiling,
                                                   double confirmLowerBound, base::Array<std::string> blocks) {
  double matchesPlayed = 0;
  double confirmedEvaluations = 0;
  for (const auto& r : records) {
    matchesPlayed += r->screen->games + (r->confirm ? r->confirm->games : 0) + r->extraGames.orElse(0);
    if (r->confirm) confirmedEvaluations++;
  }
  const auto effective = [&](base::Ref<HuntCandidateRecord> r) {
    return r->confirm.orElse(r->screen);
  };
  const auto isBreach = [&](base::Ref<HuntCandidateRecord> r) {
    return r->confirm != base::none && r->confirm->rate > winRateCeiling && r->confirm->interval->low > confirmLowerBound;
  };

  const auto bands = PRICE_BANDS().map([&](base::Ref<PriceBand> b) {
    const auto inBand = records.filter([&](base::Ref<HuntCandidateRecord> r) { return r->openingPrice >= 0 && r->openingPrice <= b->maxCredits; });
    const auto confirmed = inBand.filter([&](base::Ref<HuntCandidateRecord> r) { return r->confirm != base::none; });
    const auto sorted =
        (confirmed.length() > 0 ? confirmed : inBand).slice().sort([&](base::Ref<HuntCandidateRecord> x, base::Ref<HuntCandidateRecord> y) {
          return base::truthyOr(effective(y)->rate - effective(x)->rate, effective(y)->interval->low - effective(x)->interval->low);
        });
    const auto best = sorted.get(0);
    const auto breaches = inBand.filter(isBreach).sort([&](base::Ref<HuntCandidateRecord> x, base::Ref<HuntCandidateRecord> y) {
      return base::truthyOr(x->openingPrice - y->openingPrice, y->confirm->rate - x->confirm->rate);
    });
    return base::make<BandSummary>({.bandId = b->id,
                                    .label = b->label,
                                    .maxCredits = b->maxCredits,
                                    .evaluated = inBand.length(),
                                    .confirmedCount = confirmed.length(),
                                    .bestRate = best ? effective(*best)->rate : 0,
                                    .bestId = best ? best->id : "none",
                                    .bestPrice = best ? best->openingPrice : 0,
                                    .bestSummary = best ? best->summary : "none",
                                    .breaches = breaches,
                                    .cheapestBreach = breaches.get(0)});
  });

  const auto allBreaches = records.filter(isBreach).sort([&](base::Ref<HuntCandidateRecord> a, base::Ref<HuntCandidateRecord> b) {
    return base::truthyOr(b->confirm->rate - a->confirm->rate, a->openingPrice - b->openingPrice);
  });
  const auto topOverall = records.filter([&](base::Ref<HuntCandidateRecord> r) { return r->confirm != base::none; })
                              .sort([&](base::Ref<HuntCandidateRecord> a, base::Ref<HuntCandidateRecord> b) {
                                return base::truthyOr(b->confirm->rate - a->confirm->rate, b->confirm->interval->low - a->confirm->interval->low);
                              })
                              .slice(0, 15);

  return base::make<CombatHuntResult>({.generations = generations,
                                       .candidatesEvaluated = records.length(),
                                       .confirmedEvaluations = confirmedEvaluations,
                                       .matchesPlayed = matchesPlayed,
                                       .bands = bands,
                                       .topOverall = topOverall,
                                       .breaches = allBreaches,
                                       .breached = allBreaches.length() > 0,
                                       .coverage = blockCoverage(records.map([&](base::Ref<HuntCandidateRecord> r) {
                                         return base::make<CoverageRecord>(
                                             {.id = r->id, .spec = r->spec, .screen = r->screen, .confirm = r->confirm});
                                       }),
                                                                 blocks, winRateCeiling, confirmLowerBound)});
}

namespace {
struct RunCombatHuntBatch {
  std::string id;
  std::string origin;
  std::string bandId;
  double openingPrice;
  base::Ref<bots::BuildSpec> spec;
  base::Ref<Genome> genome;
};
CL_FIELDS(RunCombatHuntBatch, id, origin, bandId, openingPrice, spec, genome);
}  // namespace

/** Runs multi-threaded evolutionary + red-team combat exploit search across all 4 price bands. */
base::Ref<CombatHuntResult> runCombatHunt(base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<CombatHuntOptions> o) {
  const auto rng = sim::createPrng(o->seed);
  const auto refs = o->refNames ? referenceGroup(*o->refNames) : referenceGroup();
  const auto targets = o->targetBlocks.orElse({});
  const base::Set<std::string> unreachable;
  const auto blocks = o->blocks.orElse({});
  const base::Array<base::Ref<HuntCandidateRecord>> records;
  const base::Set<std::string> seen;
  const auto screenOpts = base::make<EvalOptions>({.map = o->map,
                                                   .mode = o->mode,
                                                   .refs = refs,
                                                   .sampleMinutes = {3, 6, 9},
                                                   .maxMinutes = o->maxMinutes,
                                                   .seedBase = o->seed,
                                                   .minRounds = o->screenRounds,
                                                   .maxRounds = o->screenRounds,
                                                   .band = base::make<Interval>({.low = 0.35, .high = o->winRateCeiling}),
                                                   .z = 1.64});

  double gen = 0;
  while (gen < o->maxGenerations && (gen == 0 || dateNow() < o->deadlineMs)) {
    const base::Array<base::Ref<RunCombatHuntBatch>> batch;
    const auto pushItem = [&](std::string origin, std::string bandId, base::Ref<bots::BuildSpec> spec, base::Ref<Genome> genome) {
      const auto key = base::cat(bandId, ":", genomeKey(genome));
      if (seen.has(key)) return false;
      const double price = openingBuildPrice(preview, spec);
      if (price < 0) return false;
      seen.add(key);
      const auto id = base::cat("h", gen, "-", batch.length() + 1);
      const auto copy = base::make<bots::BuildSpec>(*spec);
      copy->name = id;
      copy->dodge = true;
      batch.push(
          base::make<RunCombatHuntBatch>({.id = id, .origin = origin, .bandId = bandId, .openingPrice = price, .spec = copy, .genome = genome}));
      return true;
    };

    const auto fill = [&]() {
      double tries = 0;
      while (batch.length() < o->population && tries < o->population * 15) {
        tries++;
        const auto band = PRICE_BANDS()[base::mod(batch.length(), PRICE_BANDS().length())];
        // A targeted hunt asks for the wanted block that has been played least, this batch included.
        const auto want =
            leastCovered(records.map([&](base::Ref<HuntCandidateRecord> r) { return base::make<LeastCoveredPlayed>({.spec = r->spec}); })
                             .concat(batch.map([&](base::Ref<RunCombatHuntBatch> b) { return base::make<LeastCoveredPlayed>({.spec = b->spec}); })),
                         targets.filter([&](std::string b) { return !unreachable.has(b); }));
        const auto made = want == base::none ? base::Null<base::Ref<TargetedCandidateResult>>{} : targetedCandidate(rng, preview, band, *want);
        if (made) {
          pushItem(made->origin, band->id, made->spec, made->genome);
          continue;
        }
        // Neither the genome nor a catalogue starter produces this block: asking again would stall the hunt.
        if (want != base::none) unreachable.add(*want);
        const auto randomBandGenomeResult = randomBandGenome(rng, preview, band);
        const auto genome = randomBandGenomeResult->genome;
        const auto spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band->maxCredits);
        pushItem("random", band->id, spec, genome);
      }
    };

    if (gen == 0) {
      // Seed generation 0 with all red-team archetypes (and price-fitted variants for tight bands).
      const auto seeds = adversarialSeeds(preview);
      for (const auto& s : seeds) {
        const auto band = PRICE_BANDS()
                              .find([&](base::Ref<PriceBand> b) { return s->openingPrice <= b->maxCredits; })
                              .orElse(PRICE_BANDS()[PRICE_BANDS().length() - 1]);
        pushItem(s->origin, band->id, s->spec, s->genome);
        if (s->openingPrice > 2500) {
          const auto fitted = fitSpecToBand(preview, s->spec, 2500);
          if (fitted->opening.length() > 0) pushItem(base::cat(s->origin, " (<=2500)"), "band-2500", fitted, s->genome);
        }
      }
      // Fill remaining slots with random price-banded legal builds.
      fill();
    } else {
      // Breed from top performers across all bands (prioritizing high win rate & high lower bound).
      const auto ranked = records.slice().sort([&](base::Ref<HuntCandidateRecord> a, base::Ref<HuntCandidateRecord> b) {
        const auto ea = a->confirm.orElse(a->screen);
        const auto eb = b->confirm.orElse(b->screen);
        return base::truthyOr(eb->rate - ea->rate, eb->interval->low - ea->interval->low);
      });
      // A targeted hunt breeds from the best builds that carry a wanted block, and breeds less: most of its
      // matches go to blocks that have not been played enough.
      const auto wanted = targets.length() > 0 ? ranked.filter([&](base::Ref<HuntCandidateRecord> r) {
        return blocksOfSpec(r->spec).some([&](std::string b) { return targets.includes(b); });
      })
                                               : ranked;
      const auto elitePool = wanted.slice(0, base::max(8, base::min(24, base::floor(wanted.length() * 0.25))));
      const double bredTarget = base::round(o->population * (targets.length() > 0 ? 0.3 : 0.7));
      double tries = 0;
      while (batch.length() < bredTarget && tries < o->population * 15 && elitePool.length() > 0) {
        tries++;
        const auto band = PRICE_BANDS()[base::mod(batch.length(), PRICE_BANDS().length())];
        const double first = rng->int_(elitePool.length());
        const auto p1 = elitePool[base::min(first, rng->int_(elitePool.length()))];
        base::Ref<Genome> child;
        std::string origin;
        if (rng->next() < 0.72 || elitePool.length() < 2) {
          child = mutate(rng, p1->genome, preview);
          if (rng->next() < 0.35) child = mutate(rng, child, preview);
          origin = base::cat("mutate(", p1->id, ")");
        } else {
          const auto p2 = elitePool[rng->int_(elitePool.length())];
          child = crossover(rng, p1->genome, p2->genome, preview);
          if (rng->next() < 0.4) child = mutate(rng, child, preview);
          origin = base::cat("cross(", p1->id, ",", p2->id, ")");
        }
        const auto spec = fitSpecToBand(preview, toBuildSpec(child, "tmp"), band->maxCredits);
        pushItem(origin, band->id, spec, child);
      }
      // 30% fresh immigrants across all bands so the hunt never gets stuck in a local optimum.
      fill();
    }

    if (batch.length() == 0) break;
    const auto screenCandidates = batch.map([&](base::Ref<RunCombatHuntBatch> b) { return base::make<TeamSpec>({.name = b->id, .build = b->spec}); });
    const auto screenOptions = base::make<EvalOptions>(*screenOpts);
    screenOptions->seedBase = o->seed + gen * 17;
    const auto screenEvals = evaluateMany(pool, screenCandidates, screenOptions);

    const auto genRecords = batch.map([&](base::Ref<RunCombatHuntBatch> b, double i) {
      return base::make<HuntCandidateRecord>({.id = b->id,
                                              .generation = gen,
                                              .origin = b->origin,
                                              .bandId = b->bandId,
                                              .openingPrice = b->openingPrice,
                                              .summary = describeGenome(b->genome),
                                              .spec = b->spec,
                                              .genome = b->genome,
                                              .screen = screenEvals[i],
                                              .confirm = base::none});
    });

    // Promote every promising candidate (rate >= 0.56 or top 2 in this generation) to full confirmation rounds!
    const auto sortedGen = genRecords.slice().sort(
        [&](base::Ref<HuntCandidateRecord> a, base::Ref<HuntCandidateRecord> b) { return b->screen->rate - a->screen->rate; });
    const base::Array<base::Ref<HuntCandidateRecord>> toConfirm;
    for (double i = 0; i < sortedGen.length(); i++) {
      const auto r = sortedGen[i];
      if (r->screen->rate >= 0.56 || i < 2) toConfirm.push(r);
      if (toConfirm.length() >= 6) break;
    }

    if (toConfirm.length() > 0 && o->confirmRounds > 0) {
      const auto confirmCandidates =
          toConfirm.map([&](base::Ref<HuntCandidateRecord> r) { return base::make<TeamSpec>({.name = r->id, .build = r->spec}); });
      const auto confirmOptions = base::make<EvalOptions>(*screenOpts);
      confirmOptions->seedBase = o->seed + 10'000 + gen * 31;
      confirmOptions->minRounds = o->confirmRounds;
      confirmOptions->maxRounds = o->confirmRounds;
      const auto confirmEvals = evaluateMany(pool, confirmCandidates, confirmOptions);
      for (double i = 0; i < toConfirm.length(); i++) toConfirm[i]->confirm = confirmEvals[i];

      // Stage-2 independent verification for any Stage-1 exceedance to eliminate multiple-testing false positives.
      const double verifyRounds = o->verifyRounds.orElse(0);
      if (verifyRounds > 0) {
        const auto flagged =
            toConfirm.filter([&](base::Ref<HuntCandidateRecord> r) { return r->confirm != base::none && r->confirm->rate > o->winRateCeiling; });
        if (flagged.length() > 0) {
          const auto verifyCandidates =
              flagged.map([&](base::Ref<HuntCandidateRecord> r) { return base::make<TeamSpec>({.name = r->id, .build = r->spec}); });
          const auto verifyOptions = base::make<EvalOptions>(*screenOpts);
          verifyOptions->seedBase = o->seed + 1'000'000 + gen * 97;
          verifyOptions->minRounds = verifyRounds;
          verifyOptions->maxRounds = verifyRounds;
          const auto verifyEvals = evaluateMany(pool, verifyCandidates, verifyOptions);
          for (double i = 0; i < flagged.length(); i++) {
            flagged[i]->extraGames = flagged[i]->extraGames.orElse(0) + (flagged[i]->confirm ? flagged[i]->confirm->games : 0);
            flagged[i]->confirm = verifyEvals[i];
          }
        }
      }
    }

    for (const auto& r : genRecords) records.push(r);
    gen++;
    if (o->onProgress.has()) (*o->onProgress)(summarizeCombat(records, gen, o->winRateCeiling, o->confirmLowerBound, blocks));
  }

  return summarizeCombat(records, gen, o->winRateCeiling, o->confirmLowerBound, blocks);
}

}  // namespace cl::league
