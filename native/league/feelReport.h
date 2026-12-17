// Many matches' feel numbers (feel.ts) as one report: the 10th percentile, the median and the 90th of every
// quantity a player would notice, with the sample each stands on.
#pragma once

#include <string>

#include "base/base.h"
#include "league/feel.h"

namespace cl::league {

/** One played match: who sat where, who won, and what it felt like. */
struct FeelRecord {
  std::string map;
  std::string mode;
  double seed;
  /** Bot type of every seat, team A first. */
  base::Array<std::string> bots;
  base::Null<std::string> winner;
  bool finished;
  base::Ref<MatchFeel> feel;
};
CL_FIELDS(FeelRecord, map, mode, seed, bots, winner, finished, feel);

struct Spread {
  double n;
  double p10;
  double median;
  double p90;
  double mean;
};
CL_FIELDS(Spread, n, p10, median, p90, mean);

base::Ref<Spread> spread(base::Array<double> values);

struct FeelReportShares {
  double part;
  double of;
};
CL_FIELDS(FeelReportShares, part, of);

struct FeelReport {
  double matches;
  double unfinished;
  base::Record<base::Ref<Spread>> spreads;
  base::Record<base::Ref<FeelReportShares>> shares;
  base::Record<base::Record<base::Ref<Spread>>> byBot;
};
CL_FIELDS(FeelReport, matches, unfinished, spreads, shares, byBot);

base::Ref<FeelReport> aggregate(base::Array<base::Ref<FeelRecord>> records);

std::string formatFeel(base::Ref<FeelReport> report, std::string title);

}  // namespace cl::league
