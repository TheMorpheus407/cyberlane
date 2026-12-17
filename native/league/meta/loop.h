// The yardstick of balance round 2: a population, its table in script play, the stable mixture of that table,
// and a search that tries to beat the mixture. One pass:
//
//   1. table     every member against every other, played by scripts (the ten example scripts with their
//                current purchase orders; builds a search found, played by the generic script)
//   2. mixture   the equilibrium of the table, with its uncertainty from tables drawn again
//   3. search    builds that beat the mixture, found with the fast TypeScript tactic
//   4. confirm   the best of each family of what was found, played by the generic script against the members
//                that carry the mixture
//   5. decide    the best confirmed build joins the population if it beats the mixture clearly; then the next
//                pass. Otherwise, or after the last pass, the procedure ends.
//
// Everything is deterministic and every match is in a journal, so the same command run again continues where
// it stopped and, once finished, prints the same report from the journals alone.

#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/meta/family.h"
#include "league/meta/luaPool.h"
#include "league/meta/matrix.h"
#include "league/meta/search.h"
#include "league/scripts.h"
#include "league/search/pool.h"
#include "league/search/stats.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"

namespace cl::league {

struct Member {
  std::string name;
  /** Who plays it in the table: `lua:bot-<script>` or `gen:<name>`. */
  std::string type;
  /** The same member for the TypeScript tactic, and for reading what it buys. */
  base::Ref<bots::BuildSpec> build;
  std::string origin;
  base::Ref<Family> family;
};
CL_FIELDS(Member, name, type, build, origin, family);

struct MetaOptions {
  std::string map;
  std::string mode;
  /** Seeds of the table (each with the sides swapped). */
  base::Array<double> seeds;
  /** Seeds of a confirmation. */
  base::Array<double> confirmSeeds;
  /** Fresh seeds for the build that leads a confirmation (none: the confirmation's own rate decides). */
  base::Array<double> verifySeeds;
  double passes;
  /** A confirmed build joins the population if its rate against the mixture is above this and its interval above one half. */
  double join;
  /** Families confirmed per pass. */
  double candidates;
  /** Credits at which builds are read (family, what every build owns). */
  double budget;
  /** Weight below which a member is not part of the search's field. */
  double fieldWeight;
  base::Ref<MixtureSearchOptions> search;
  double searchSeed;
  double bootstrapRounds;
  /** Table and mixture only: no search, no confirmation. */
  base::Opt<bool> tableOnly = base::none;
};
CL_FIELDS(MetaOptions, map, mode, seeds, confirmSeeds, verifySeeds, passes, join, candidates, budget, fieldWeight, search, searchSeed,
          bootstrapRounds, tableOnly);

base::Ref<MetaOptions> metaDefaults(std::string map, std::string mode, base::Ref<MixtureSearchOptions> search);

struct OwnedAtResult {
  base::Record<double> augments;
  base::Array<base::Ref<sim::ProgramDef>> programs;
  double price;
};
CL_FIELDS(OwnedAtResult, augments, programs, price);

/** What a build owns once `budget` Credits are spent in its order (upgrades left out: they come late). */
base::Ref<OwnedAtResult> ownedAt(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double budget);

base::Ref<Family> familyAt(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double budget);

struct CommonPurchasesResult {
  base::Record<double> augments;
  base::Array<Kind> kinds;
};
CL_FIELDS(CommonPurchasesResult, augments, kinds);

/** What every one of the given builds owns at the budget: Augments (lowest level among them) and kinds of Programs. */
base::Ref<CommonPurchasesResult> commonPurchases(base::Ref<sim::Preview> preview, base::Array<base::Ref<bots::BuildSpec>> specs, double budget);

struct ConfirmationVerified : Interval {
  double rate;
  double games;
};
CL_FIELDS_EXTENDS(ConfirmationVerified, Interval, rate, games);

struct Confirmation {
  std::string id;
  std::string family;
  std::string origin;
  /** Rate against the field in the search (TypeScript tactic). */
  double searchRate;
  /** Rate against the mixture in script play, with its 95 % interval. */
  double rate;
  double low;
  double high;
  double games;
  /** For the build that led the confirmation: its rate on seeds no selection has seen. */
  base::Opt<base::Ref<ConfirmationVerified>> verified = base::none;
  base::Ref<bots::BuildSpec> build;
};
CL_FIELDS(Confirmation, id, family, origin, searchRate, rate, low, high, games, verified, build);

struct PassReportMembers {
  std::string name;
  std::string type;
  std::string origin;
  std::string family;
  base::Array<Kind> kinds;
};
CL_FIELDS(PassReportMembers, name, type, origin, family, kinds);

struct PassReportFamilies {
  std::string key;
  double weight;
};
CL_FIELDS(PassReportFamilies, key, weight);

struct PassReportCommon {
  base::Record<double> augments;
  base::Array<Kind> kinds;
};
CL_FIELDS(PassReportCommon, augments, kinds);

struct PassReport {
  double pass;
  base::Array<base::Ref<PassReportMembers>> members;
  base::Array<base::Array<base::Ref<Cell>>> cells;
  base::Ref<MixtureReport> mixture;
  /** Members and families with a weight of 5 % or more. */
  base::Array<std::string> carriers;
  base::Array<base::Ref<PassReportFamilies>> families;
  base::Ref<PassReportCommon> common;
  double matches;
  std::string lengthLine;
  base::Array<std::string> problems;
  double searched;
  base::Array<base::Ref<Confirmation>> confirmations;
  /** The confirmed build that joined the population after this pass, or null. */
  base::Null<std::string> joined;
  std::string verdict;
};
CL_FIELDS(PassReport, pass, members, cells, mixture, carriers, families, common, matches, lengthLine, problems, searched, confirmations, joined,
          verdict);

struct MetaResult {
  base::Ref<MetaOptions> options;
  base::Array<base::Ref<PassReport>> passes;
  base::Array<base::Ref<Member>> members;
  BuildBook book;
};
CL_FIELDS(MetaResult, options, passes, members, book);

struct FamilyWeightsResult {
  std::string key;
  double weight;
};
CL_FIELDS(FamilyWeightsResult, key, weight);

/** Sum of the weights per family, largest first. */
base::Array<base::Ref<FamilyWeightsResult>> familyWeights(base::Array<base::Ref<Member>> members, base::Array<double> weights);

base::Ref<MetaResult> runMeta(base::Ref<LuaPool> lua, base::Ref<Pool> ts, base::Ref<sim::Preview> preview, base::Array<base::Ref<Member>> start,
                              base::Ref<MetaOptions> o, base::Fn<void(std::string line)> log);

std::string formatPass(base::Ref<PassReport> p);

/** The table of rates of one pass: rows against columns, in percent. */
std::string formatTableOf(base::Ref<PassReport> p);

std::string formatMeta(base::Ref<MetaResult> r);

}  // namespace cl::league
