// The table of a population (who beats whom, how often) and what follows from it: the stable mixture, how
// sure it is, and how a candidate fares against it.
#pragma once

#include <string>

#include "base/base.h"
#include "league/scriptLeague.h"
#include "league/search/stats.h"
#include "sim/math/prng.h"

namespace cl::league {

struct Cell {
  double games;
  /** Wins of the row against the column, draws and unfinished matches as halves. */
  double wins;
};
CL_FIELDS(Cell, games, wins);

/** Wins and games of every bot type against every other, from match records. Types not in `types` are ignored. */
base::Array<base::Array<base::Ref<Cell>>> tableOf(base::Array<std::string> types, base::Array<base::Ref<MatchRecord>> records);

/** Win rates of a table; one half on the diagonal and for pairs that never met. */
base::Array<base::Array<double>> ratesOf(base::Array<base::Array<base::Ref<Cell>>> cells);

/**
 * A table as it could have come out as well: every pair's wins drawn again from its measured rate (pulled a
 * little toward one half, so that 40 of 40 is not taken for a certainty).
 */
base::Array<base::Array<base::Ref<Cell>>> resample(base::Array<base::Array<base::Ref<Cell>>> cells, base::Ref<sim::Prng> rng);

struct MixtureReportBestAgainst {
  double low;
  double median;
  double high;
};
CL_FIELDS(MixtureReportBestAgainst, low, median, high);

struct MixtureReport {
  /** The equilibrium of the measured table. */
  base::Array<double> weights;
  /** Win rate of every member against that mixture (one half for its support, less for the rest). */
  base::Array<double> against;
  /** Over tables drawn again: mean weight, the 5th and 95th percentile, and how often the weight was 5 % or more. */
  base::Array<double> mean;
  base::Array<double> low;
  base::Array<double> high;
  base::Array<double> present;
  /**
   * How far the measured mixture can be beaten on tables drawn again: the 5th, 50th and 95th percentile of the
   * best member's rate against it. This is the uncertainty of "nobody in the population beats the mixture".
   */
  base::Ref<MixtureReportBestAgainst> bestAgainst;
  double rounds;
};
CL_FIELDS(MixtureReport, weights, against, mean, low, high, present, bestAgainst, rounds);

/** The stable mixture of a table and its uncertainty from `rounds` tables drawn again (seeded: repeatable). */
base::Ref<MixtureReport> mixtureOf(base::Array<base::Array<base::Ref<Cell>>> cells, base::Ref<sim::Prng> rng, double rounds = 400);

struct RateAgainstMixtureResult : Interval {
  double rate;
  double games;
};
CL_FIELDS_EXTENDS(RateAgainstMixtureResult, Interval, rate, games);

/**
 * A candidate's win rate against a mixture, from its cells against the members: the weighted mean with the
 * interval of a stratified sample (the same sum as orders.weightedRate, on cells).
 */
base::Ref<RateAgainstMixtureResult> rateAgainstMixture(base::Array<base::Ref<Cell>> row, base::Array<double> mixture, double z = 1.96);

}  // namespace cl::league
