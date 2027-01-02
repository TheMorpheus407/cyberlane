// Price previews outside a match: the same validation and the same P(E) the rules core charges, from the public
// content alone. A client shows prices with it while a player edits a build; a bot plans its purchases with it.
// A preview knows nothing about a running match, so it cannot include reservations; the authoritative figure
// for a transaction is the answer to a `quote` command.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/validate.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"

#include <string>

namespace cl::sim {

class Preview {
 public:
  virtual ~Preview() = default;
  /** P(E) of a build in Credits, or -1 if the build is not legal. */
  virtual double price(base::Json build) = 0;
  /** The breakdown of a build, or the reasons why it is not legal. */
  virtual base::Union<PriceBreakdown, BuildProblem> explain(base::Json build) = 0;
  /** Checks one Program definition. */
  virtual base::Ref<CompileResult> validate(base::Json program) = 0;
  /** Reference reaction time in seconds that prices assume in this mode. */
  double reaction;
  /** A coefficient of content/pricing.json by name. */
  virtual double coefficient(std::string name) = 0;
  /** Coefficient names marked provisional in the pricing data (awaiting balancing round fit). */
  virtual base::Array<std::string> provisional() = 0;
  /** Standing stats for a build's Augment levels (for scaling readouts). */
  virtual base::Ref<Standing> standing(base::Opt<base::Record<double>> augments = base::none) = 0;
  /** Resolves an Amount against `augments` into a live breakdown such as "20 + 50% Weapon power = 45". */
  virtual base::Ref<AmountBreakdown> describeAmount(base::Json raw, base::Opt<base::Record<double>> augments = base::none) = 0;
  /** Resolves any valued parameter (Amount or scaled numeric parameter) on a block against `augments`. */
  virtual base::Ref<ValueBreakdown> describeValue(std::string blockId, std::string param, base::Record<base::Json> node,
                                                  base::Opt<base::Record<double>> augments = base::none) = 0;
  /** Full shop catalogue for `build` (stats, equipped Programs, additions, all steps). */
  virtual base::Ref<BuildCatalogue> catalogue(base::Ref<BuildRequest> build, base::Opt<base::Ref<CatalogueData>> data = base::none,
                                              base::Opt<base::Ref<CatalogueOptions>> options = base::none) = 0;
  /** All body stats with step up and step down for `build`. */
  virtual base::Array<base::Ref<StatEntry>> statEntries(base::Ref<BuildRequest> build, base::Opt<base::Ref<CatalogueData>> data = base::none) = 0;
  /** All valid steps for one equipped Program of `build`. */
  virtual base::Null<base::Ref<ProgramCatalogue>> programCatalogue(base::Ref<BuildRequest> build, std::string programId,
                                                                   base::Opt<base::Ref<CatalogueData>> data = base::none,
                                                                   base::Opt<base::Ref<CatalogueOptions>> options = base::none) = 0;
  /** All active starters and attack passives that can be added to `build`. */
  virtual base::Array<base::Ref<CatalogueStep>> additionSteps(base::Ref<BuildRequest> build,
                                                              base::Opt<base::Ref<CatalogueData>> data = base::none) = 0;
  /** Finds and validates one catalogue step by stable id. */
  virtual base::Null<base::Ref<CatalogueStep>> findStep(base::Ref<BuildRequest> build, std::string stepId,
                                                        base::Opt<base::Ref<CatalogueData>> data = base::none,
                                                        base::Opt<base::Ref<CatalogueOptions>> options = base::none) = 0;
};

/**
 * `balance` is the balance in effect for the match (with the mode's overrides), `windowTicks` the length of the
 * mode's command window: both shape prices.
 */
base::Ref<Preview> createPreview(base::Ref<BalanceData> balance, base::Ref<PricingData> pricing, double windowTicks, double teamSize = 1);

/**
 * The same preview for several who ask the same questions, as the bots of a match do when they plan their first purchase
 * together: it remembers its latest answers to `price` and to `findStep` in the default catalogue. An answer depends on
 * the question alone, so nobody can tell; but the steps it hands out are shared and must be treated as immutable.
 */
base::Ref<Preview> createSharedPreview(base::Ref<BalanceData> balance, base::Ref<PricingData> pricing, double windowTicks, double teamSize = 1);

}  // namespace cl::sim
