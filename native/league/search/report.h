// What a search found, in the terms of the price function.
//
//   expectation   With equal prices a build should win half of its matches. Builds do not spend exactly the
//                 same at every moment, so one slope is fitted over all matches: P(win) = sigmoid(slope x
//                 log(price ratio)). A build's expectation is the mean of that over its matches.
//   excess        win rate minus expectation. Far above zero: the build gets more than it pays for.
//   price terms   Every build is priced at a fixed budget (what its purchase order owns once that many Credits
//                 are spent) and its breakdown is turned into shares: how much of the price is the stun, the
//                 attack stat, the damage on Drones, and so on. Across all builds a term that goes with a
//                 positive excess looks too cheap, one that goes with a negative excess too dear.
//   blocks        For every block: in how many builds it sits, and how many of those are clearly above or
//                 clearly below their expectation.
#pragma once

#include <string>

#include "base/base.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "sim/pricing/preview.h"
#include "sim/pricing/stats.h"
#include "sim/programs/types.h"

namespace cl::league {

struct Entry {
  std::string id;
  double generation;
  /** How the genome came to be: random, mutation of <id>, cross of <id> and <id>, control, reference. */
  std::string origin;
  base::Ref<Genome> genome;
  base::Ref<SearchEvaluation> evaluation;
};
CL_FIELDS(Entry, id, generation, origin, genome, evaluation);

struct Suspect {
  std::string term;
  /** Share of the build's price. */
  double share;
  /** Excess that goes with this term across all builds (the regression coefficient). */
  double trend;
};
CL_FIELDS(Suspect, term, share, trend);

struct Finding {
  std::string id;
  std::string origin;
  double generation;
  double games;
  double rate;
  double low;
  double high;
  double expected;
  double excess;
  double excessLow;
  double excessHigh;
  /** P(E) at the budget, and the mean P(E) seen in its matches at the sample times. */
  double price;
  base::Array<double> priceAt;
  base::Record<double> shares;
  base::Array<std::string> blocks;
  /** Means per match: casts, kills, deaths, minutes. */
  double casts;
  double kills;
  double deaths;
  double minutes;
  /** The terms of this build's price that look too cheap (for a strong build) or too dear (for a weak one). */
  base::Array<base::Ref<Suspect>> suspects;
  std::string description;
};
CL_FIELDS(Finding, id, origin, generation, games, rate, low, high, expected, excess, excessLow, excessHigh, price, priceAt, shares, blocks, casts,
          kills, deaths, minutes, suspects, description);

CL_ENUM_NAMED(TermRowVerdict, (too_cheap, "too cheap"), (too_dear, "too dear"), (empty, ""));

struct TermRow {
  std::string term;
  double builds;
  double meanShare;
  /** Mean excess of the builds, weighted by the term's share of their price. */
  double weightedExcess;
  /** Excess per unit of share, from the ridge regression over all terms at once. */
  double coefficient;
  TermRowVerdict verdict;
};
CL_FIELDS(TermRow, term, builds, meanShare, weightedExcess, coefficient, verdict);

struct BlockRow {
  std::string block;
  double builds;
  double strong;
  double weak;
  double meanExcess;
};
CL_FIELDS(BlockRow, block, builds, strong, weak, meanExcess);

struct Report {
  double slope;
  double budget;
  double margin;
  double matches;
  base::Array<base::Ref<Finding>> findings;
  base::Array<base::Ref<TermRow>> terms;
  base::Array<base::Ref<BlockRow>> blocks;
};
CL_FIELDS(Report, slope, budget, margin, matches, findings, terms, blocks);

/**
 * Shares of a build's price by term. Program lines are named by block and term ("cc.stun", "dmg.direct on
 * Drones and camps", "wld.zone control synergy"); lines of the build as a whole by their term ("attack").
 * A second family names the delivery an effect is priced under ("via del.line"), because the price of an effect
 * is mostly its delivery weight.
 */
base::Record<double> termShares(base::Ref<sim::PriceBreakdown> b, base::Array<base::Ref<sim::ProgramDef>> programs);

struct AnalyseOptions {
  /** Credits at which every genome is priced for the breakdown. */
  double budget;
  /** Excess beyond which a build counts as clearly strong or weak, if its interval agrees. */
  double margin;
  /** Interval width for strong and weak. */
  double z;
};
CL_FIELDS(AnalyseOptions, budget, margin, z);

/** Turns evaluated genomes into the report. */
base::Ref<Report> analyseEntries(base::Array<base::Ref<Entry>> entries, base::Ref<sim::Preview> preview, base::Ref<AnalyseOptions> o);

/** The report as text: ranking from both ends, terms, blocks. */
std::string formatReport(base::Ref<Report> r, double top = 20);

}  // namespace cl::league
