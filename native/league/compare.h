// The league's build comparison: every build against every other over many seeds, each pairing played with the
// sides swapped, so that neither the map side nor the seed's persona decides. The result is a table of win
// rates next to the price of each build at fixed match times: a build that wins more than its price says is a
// price error to look at (docs/architecture.md, section 8).
#pragma once

#include <string>

#include "base/base.h"
#include "league/content.h"

namespace cl::league {

struct CompareOptions {
  base::Array<double> seeds;
  /** Builds to compare; defaults to all of them. */
  base::Opt<base::Array<std::string>> builds = base::none;
  /** Match times in minutes at which build prices are sampled. */
  base::Opt<base::Array<double>> sampleMinutes = base::none;
  base::Opt<double> maxMinutes = base::none;
  /** Called after every match, for progress output. */
  base::Opt<base::Fn<void(double done, double total)>> onMatch = base::none;
};
CL_FIELDS(CompareOptions, seeds, builds, sampleMinutes, maxMinutes, onMatch);

struct PairResult {
  std::string a;
  std::string b;
  /** Matches won by build a, by build b, and draws or unfinished matches. */
  double winsA;
  double winsB;
  double other;
};
CL_FIELDS(PairResult, a, b, winsA, winsB, other);

struct BuildResult {
  std::string name;
  double matches;
  double wins;
  double winRate;
  /** 95 % interval of the win rate (pooled comparison only). */
  base::Opt<double> low = base::none;
  base::Opt<double> high = base::none;
  /** Mean P(E) of the build at each sample time, over the matches that reached it. */
  base::Array<double> priceAt;
  /** Mean kills, deaths and casts per match and player. */
  double kills;
  double deaths;
  double casts;
  /** Mean match length in minutes of the build's matches. */
  double minutes;
};
CL_FIELDS(BuildResult, name, matches, wins, winRate, low, high, priceAt, kills, deaths, casts, minutes);

struct CompareResult {
  std::string mode;
  std::string map;
  base::Array<double> seeds;
  base::Array<double> sampleMinutes;
  base::Array<base::Ref<BuildResult>> builds;
  base::Array<base::Ref<PairResult>> pairs;
  double matches;
  double unfinished;
  double gameMinutes;
  double wallSeconds;
  /** Shortest and longest match in minutes. */
  double shortest;
  double longest;
};
CL_FIELDS(CompareResult, mode, map, seeds, sampleMinutes, builds, pairs, matches, unfinished, gameMinutes, wallSeconds, shortest, longest);

base::Ref<CompareResult> compareBuilds(base::Ref<MatchContent> content, base::Ref<CompareOptions> options);

/** The comparison as text: one row per build, then the matrix of pairings. */
std::string formatComparison(base::Ref<CompareResult> r);

struct OutliersResult {
  std::string name;
  double winRate;
  std::string verdict;
};
CL_FIELDS(OutliersResult, name, winRate, verdict);

/**
 * Builds whose win rate is out of line with their price: more than `margin` away from one half. With equal
 * Credits every build spends about the same, so a build that wins far more than half of its matches gets more
 * for its Credits than the others; one that wins far fewer gets less.
 */
base::Array<base::Ref<OutliersResult>> outliers(base::Ref<CompareResult> r, double margin = 0.15);

}  // namespace cl::league
