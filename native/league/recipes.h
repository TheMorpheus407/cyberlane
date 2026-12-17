// The recipe probe: the example Programs in content/programs/examples are checked against the vocabulary and
// priced. Each file rebuilds one mechanic class from the forty recipes of docs/design/ability-survey.md,
// section 6, with own names and own numbers; it says how faithful it is and which blocks are missing.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"

namespace cl::league {

struct RecipeFile {
  std::string file;
  /** Number of the recipe in the survey, section 6.2. */
  base::Json recipe;
  /** The mechanic class, in own words. */
  base::Json class_;
  base::Json fidelity;
  /** Blocks or parameters that the rebuild had to do without. */
  base::Json missing;
  base::Json programs;
};
CL_FIELDS(RecipeFile, file, recipe, class_, fidelity, missing, programs);

struct RecipeResult {
  std::string file;
  base::Json recipe;
  base::Json class_;
  base::Json fidelity;
  base::Json missing;
  /** True if every Program compiles and the Programs form a legal build together. */
  bool valid;
  base::Array<std::string> errors;
  /** P(E) of the recipe's Programs as one build on the regulation Operative. */
  double price;
  base::Null<base::Ref<sim::PriceBreakdown>> breakdown;
};
CL_FIELDS(RecipeResult, file, recipe, class_, fidelity, missing, valid, errors, price, breakdown);

struct NotBuiltEntry {
  double recipe;
  std::string missing;
};
CL_FIELDS(NotBuiltEntry, recipe, missing);

/** Recipes of the survey for which no example exists, with the block that is missing first of all. */
base::Array<base::Ref<NotBuiltEntry>> NOT_BUILT();

base::Array<base::Ref<RecipeFile>> loadRecipes(std::string dir = base::contentPath("programs/examples"));

base::Array<base::Ref<RecipeResult>> probeRecipes(base::Ref<sim::BalanceData> balance, base::Ref<sim::PricingData> pricing, double windowTicks,
                                                  base::Array<base::Ref<RecipeFile>> recipes = loadRecipes());

/** The probe as text: one block per recipe with its price and the lines of its breakdown. */
std::string formatRecipes(base::Array<base::Ref<RecipeResult>> results, bool verbose);

}  // namespace cl::league
