// Measures a build against a reference group: tournaments with swapped sides, round by round, until the result
// is clear or the limit is reached. A round is one seed against every reference build on both sides. After each
// round the Wilson interval of the win rate decides: a build whose interval lies inside the unremarkable band,
// or wholly above or below it, needs no more matches. That keeps a search fast: most builds are clear early.
#pragma once

#include <string>

#include "base/base.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/stats.h"

namespace cl::league {

struct EvalOptions {
  std::string map;
  std::string mode;
  /** The reference group every candidate plays. */
  base::Array<base::Ref<TeamSpec>> refs;
  base::Array<double> sampleMinutes;
  double maxMinutes;
  /** First seed; round r plays seed `seedBase + r`. */
  double seedBase;
  double minRounds;
  double maxRounds;
  /** Win rates inside this band are unremarkable. */
  base::Ref<Interval> band;
  /** Width of the interval in standard deviations (1.96 = 95 %). */
  double z;
  base::Opt<base::Record<double>> coefficients = base::none;
};
CL_FIELDS(EvalOptions, map, mode, refs, sampleMinutes, maxMinutes, seedBase, minRounds, maxRounds, band, z, coefficients);

CL_ENUM(SearchMatchRecordSide, A, B);

/** One match from the candidate's point of view. */
struct SearchMatchRecord {
  std::string ref;
  double seed;
  SearchMatchRecordSide side;
  /** 1 won, 0 lost, 0.5 a draw or a match stopped by the safety limit. */
  double result;
  /** Logarithm of the candidate's build price over the reference's, averaged over the sample times. */
  double logRatio;
  double minutes;
};
CL_FIELDS(SearchMatchRecord, ref, seed, side, result, logRatio, minutes);

CL_ENUM(SearchEvaluationStopped, inside, above, below, limit);

struct SearchEvaluation {
  std::string name;
  double games;
  /** Wins, with draws counted as halves. */
  double wins;
  double rate;
  base::Ref<Interval> interval;
  double rounds;
  /** Why no more rounds were played: the interval was clear, or the limit was reached. */
  SearchEvaluationStopped stopped;
  base::Array<base::Ref<SearchMatchRecord>> records;
  /** Mean P(E) at the sample times, of the candidate and of its opponents. */
  base::Array<double> priceAt;
  base::Array<double> refPriceAt;
  double kills;
  double deaths;
  double casts;
  double minutes;
};
CL_FIELDS(SearchEvaluation, name, games, wins, rate, interval, rounds, stopped, records, priceAt, refPriceAt, kills, deaths, casts, minutes);

/** Evaluates all candidates, round by round. Results are in the order of the candidates. */
base::Array<base::Ref<SearchEvaluation>> evaluateMany(base::Ref<Pool> pool, base::Array<base::Ref<TeamSpec>> candidates, base::Ref<EvalOptions> o,
                                                      base::Opt<base::Fn<void(double round, double active)>> onRound = base::none);

}  // namespace cl::league
