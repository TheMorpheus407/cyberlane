// Measured rates of play: what bots reach per minute in real matches, next to what the price function assumes.
// Recharge sources are priced by "the highest rate reachable in play", basic attacks by the share of attacks
// that land on each class of target. Both were estimates in the first draft; this turns match telemetry into
// the numbers (mean, median and 90th percentile per player and match, for all players and for winners).
#pragma once

#include <string>

#include "base/base.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"

namespace cl::league {

struct RateRowAll {
  double mean;
  double median;
  double p90;
};
CL_FIELDS(RateRowAll, mean, median, p90);

struct RateRowWinners {
  double mean;
  double median;
  double p90;
};
CL_FIELDS(RateRowWinners, mean, median, p90);

struct RateRow {
  std::string name;
  std::string unit;
  base::Ref<RateRowAll> all;
  base::Ref<RateRowWinners> winners;
};
CL_FIELDS(RateRow, name, unit, all, winners);

struct RatesResult {
  std::string map;
  std::string mode;
  double matches;
  double players;
  base::Array<base::Ref<RateRow>> rows;
};
CL_FIELDS(RatesResult, map, mode, matches, players, rows);

struct RatesOptions {
  std::string map;
  std::string mode;
  base::Array<double> seeds;
  base::Array<base::Ref<TeamSpec>> teams;
  double maxMinutes;
  base::Opt<base::Record<double>> coefficients = base::none;
};
CL_FIELDS(RatesOptions, map, mode, seeds, teams, maxMinutes, coefficients);

/** Plays the field against itself with telemetry and aggregates per player and match. */
base::Ref<RatesResult> measureRates(base::Ref<Pool> pool, base::Ref<RatesOptions> o);
std::string formatRates(base::Ref<RatesResult> r);

}  // namespace cl::league
