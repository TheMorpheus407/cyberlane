// What auto-buy would buy now. Pure: the build, the build order and the wallet go in, a plan comes out.
//
// The plan is the longest run of the order's next entries the wallet pays for, taken as one build: the client
// commits that build in a single transaction, so several entries are bought at once and in order. An entry the
// catalogue no longer offers for the build at hand (a stat at its top level, a Program that was removed, the
// Program limit reached) is passed over and named, so that the order never hangs on it.
//
// An order holds any step of the shop's catalogue, whatever its kind and whichever way its price goes: a switch
// to a cheaper shape, a condition that lowers the price, a level taken off a starter. Such an entry pays
// Credits back, and the plan counts it so. A Program purchase names its instance (entries.ts): an order replayed
// on a build that holds that Program buys nothing for it, so a Program is never bought twice by accident.
#pragma once

#include <string>

#include "base/base.h"
#include "client/presets/entries.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

struct PlannedStep {
  std::string id;
  std::string label;
  /** Negative for a switch that pays Credits back. */
  double cost;
};
CL_FIELDS(PlannedStep, id, label, cost);

struct AutoBuyPlan {
  /** The build after the bought entries (the build to commit). */
  base::Ref<sim::BuildRequest> build;
  base::Array<base::Ref<PlannedStep>> bought;
  /** Ids of the entries passed over because they do not fit (entries.ts says why). */
  base::Array<std::string> skipped;
  /** Index of the first entry not dealt with. */
  double pointer;
  /**
   * Sum of the bought entries, which is P(build) - P(build before). Negative when the entries together make the
   * build cheaper (a switch to a cheaper form pays Credits back).
   */
  double cost;
  /** Credits the wallet must hold for the next entry on top of this plan, or null when the order is through. */
  base::Null<double> needs;
};
CL_FIELDS(AutoBuyPlan, build, bought, skipped, pointer, cost, needs);

/** How many entries one plan takes at most (a commit stays one small transaction; the rest follows at once). */
inline constexpr double PLAN_LIMIT = 40;

base::Ref<AutoBuyPlan> planAutoBuy(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, base::Array<std::string> steps, double pointer,
                                   double credits);

/** How an entry reads in a list or a notice: what it is, and for Program steps on which Program. */
std::string stepTitle(base::Ref<sim::CatalogueStep> step);

/**
 * The pointer after the build changed from `before` to `after` without a known commit of auto-buy: if the change
 * is exactly the order's next entries, the order moves on past them; any other purchase leaves it where it was.
 * Entries are read as the plan reads them: a held Program is done, an entry that does not fit is passed over.
 */
double advanceByPurchase(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> before, base::Ref<sim::BuildRequest> after,
                         base::Array<std::string> steps, double pointer,
                         base::Fn<bool(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual)> same, double reach = PLAN_LIMIT);

/** The notice for a purchase auto-buy made: the entries by name, repeated ones counted. */
std::string purchaseNotice(base::Array<base::Ref<PlannedStep>> bought, double cost);

}  // namespace cl::client
