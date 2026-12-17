// The build comparison of compare.ts, played in parallel on the league's pool: same pairings, same result shape,
// plus a 95 % interval for every win rate.
#pragma once

#include <string>

#include "base/base.h"
#include "league/compare.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"

namespace cl::league {

struct PoolCompareOptions {
  std::string map;
  std::string mode;
  base::Array<double> seeds;
  /** The field: registered builds by name, or builds given in full. */
  base::Array<base::Ref<TeamSpec>> teams;
  base::Array<double> sampleMinutes;
  base::Opt<double> maxMinutes = base::none;
  /** Coefficients that replace those of content/pricing.json. */
  base::Opt<base::Record<double>> coefficients = base::none;
  base::Opt<base::Fn<void(double done, double total)>> onProgress = base::none;
};
CL_FIELDS(PoolCompareOptions, map, mode, seeds, teams, sampleMinutes, maxMinutes, coefficients, onProgress);

/**
 * Every team against every other over the seeds with swapped sides. Draws and unfinished matches count as half
 * a win for each side in the interval; the `wins` column counts wins only.
 */
base::Ref<CompareResult> compareWithPool(base::Ref<Pool> pool, base::Ref<PoolCompareOptions> o);

/** The table of a comparison as Markdown rows, for the design documents. */
std::string markdownComparison(base::Ref<CompareResult> r);

}  // namespace cl::league
