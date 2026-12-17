// Objectives (a) and (b) of the standing exploit hunt:
//   (a) Cheapest build beating the reference field above ceiling, by price band (<= 2500, <= 5000, <= 8000, uncapped)
//   (b) Highest win rate under a price cap across all 132 blocks and universal 23-stat scaling
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/hunt/blockCoverage.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "league/search/pool.h"
#include "sim/pricing/preview.h"

namespace cl::league {

struct HuntCandidateRecord {
  std::string id;
  double generation;
  std::string origin;
  std::string bandId;
  double openingPrice;
  std::string summary;
  base::Ref<bots::BuildSpec> spec;
  base::Ref<Genome> genome;
  base::Ref<SearchEvaluation> screen;
  base::Null<base::Ref<SearchEvaluation>> confirm;
  base::Opt<double> extraGames = base::none;
};
CL_FIELDS(HuntCandidateRecord, id, generation, origin, bandId, openingPrice, summary, spec, genome, screen, confirm, extraGames);

struct BandSummary {
  std::string bandId;
  std::string label;
  double maxCredits;
  double evaluated;
  double confirmedCount;
  double bestRate;
  std::string bestId;
  double bestPrice;
  std::string bestSummary;
  base::Array<base::Ref<HuntCandidateRecord>> breaches;
  base::Null<base::Ref<HuntCandidateRecord>> cheapestBreach;
};
CL_FIELDS(BandSummary, bandId, label, maxCredits, evaluated, confirmedCount, bestRate, bestId, bestPrice, bestSummary, breaches, cheapestBreach);

struct CombatHuntResult;

struct CombatHuntOptions {
  double seed;
  /** Wall-clock deadline timestamp (`Date.now() + durationMs`). */
  double deadlineMs;
  /** Maximum generations (safety cap; time budget normally stops first). */
  double maxGenerations;
  double population;
  double winRateCeiling;
  double confirmLowerBound;
  double screenRounds;
  double confirmRounds;
  /** Independent Stage-2 verification rounds run whenever Stage-1 confirm exceeds `winRateCeiling` (eliminates multiple-testing false positives). */
  base::Opt<double> verifyRounds = base::none;
  std::string map;
  std::string mode;
  double maxMinutes;
  /** Optional subset of reference build names (defaults to all 8 reference builds). */
  base::Opt<base::Array<std::string>> refNames = base::none;
  /** Blocks the hunt is asked to play: its fresh candidates carry the least-played of them (hunt/targeted.ts). */
  base::Opt<base::Array<std::string>> targetBlocks = base::none;
  /** Every block the coverage table lists (the register's ids). */
  base::Opt<base::Array<std::string>> blocks = base::none;
  base::Opt<base::Fn<void(base::Ref<CombatHuntResult> state)>> onProgress = base::none;
};
CL_FIELDS(CombatHuntOptions, seed, deadlineMs, maxGenerations, population, winRateCeiling, confirmLowerBound, screenRounds, confirmRounds,
          verifyRounds, map, mode, maxMinutes, refNames, targetBlocks, blocks, onProgress);

struct CombatHuntResult {
  double generations;
  double candidatesEvaluated;
  double confirmedEvaluations;
  double matchesPlayed;
  base::Array<base::Ref<BandSummary>> bands;
  base::Array<base::Ref<HuntCandidateRecord>> topOverall;
  base::Array<base::Ref<HuntCandidateRecord>> breaches;
  bool breached;
  /** What the hunt played and found per block (hunt/blockCoverage.ts). */
  base::Array<base::Ref<BlockCoverage>> coverage;
};
CL_FIELDS(CombatHuntResult, generations, candidatesEvaluated, confirmedEvaluations, matchesPlayed, bands, topOverall, breaches, breached, coverage);

/** Runs multi-threaded evolutionary + red-team combat exploit search across all 4 price bands. */
base::Ref<CombatHuntResult> runCombatHunt(base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<CombatHuntOptions> o);

}  // namespace cl::league
