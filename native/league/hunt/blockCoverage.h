// Block-level evidence of a hunt: which blocks the candidates actually carried into their matches, and what
// the search found with them. The ranked checklist of a hunt is filled from this table.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/search/evaluate.h"

namespace cl::league {

/** Builds with a block that must have been played before the block counts as searched. */
inline constexpr double MIN_SCREENED = 8;

struct CoverageRecord {
  std::string id;
  base::Ref<bots::BuildSpec> spec;
  base::Ref<SearchEvaluation> screen;
  base::Null<base::Ref<SearchEvaluation>> confirm;
};
CL_FIELDS(CoverageRecord, id, spec, screen, confirm);

CL_ENUM_NAMED(CoverageStatus, (passed, "passed"), (not_passed, "not passed"), (thin, "thin"), (not_generated, "not generated"));

struct BlockCoverage {
  std::string block;
  /** Candidates whose played build contains the block, and how many of them went through confirmation. */
  double screened;
  double confirmed;
  /** Best rate of a candidate with the block (confirmed if it was confirmed, else its screening rate). */
  double bestRate;
  std::string bestId;
  double breaches;
  CoverageStatus status;
};
CL_FIELDS(BlockCoverage, block, screened, confirmed, bestRate, bestId, breaches, status);

/** Ids of the blocks in the Programs a build buys. The price fitting may have dropped Programs of the genome. */
base::Array<std::string> blocksOfSpec(base::Ref<bots::BuildSpec> spec);

base::Array<base::Ref<BlockCoverage>> blockCoverage(base::Array<base::Ref<CoverageRecord>> records, base::Array<std::string> blocks, double ceiling,
                                                    double lower);

struct LeastCoveredPlayed {
  base::Ref<bots::BuildSpec> spec;
};
CL_FIELDS(LeastCoveredPlayed, spec);

/** The target block that has been played least so far, ties in the order given. */
base::Null<std::string> leastCovered(base::Array<base::Ref<LeastCoveredPlayed>> played, base::Array<std::string> targets);

base::Array<std::string> formatBlockCoverage(base::Array<base::Ref<BlockCoverage>> rows);

}  // namespace cl::league
