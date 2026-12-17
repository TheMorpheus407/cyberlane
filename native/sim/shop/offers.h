// Top-level shop catalogue views: all body stats, addable Programs/Daemons, full build catalogue, and step lookup.
#pragma once

#include "base/base.h"
#include "sim/pricing/stats.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

#include <string>

namespace cl::sim {

/** Stat entries for every Augment defined in `pc.rules`, each with its step up and step down. */
base::Array<base::Ref<StatEntry>> statEntries(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data);

/** All active starters and attack passives that can be added to `build`. */
base::Array<base::Ref<CatalogueStep>> additionSteps(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data);

/** Full catalogue for a build: all stats, all equipped Programs with their steps, and all addable Programs/Daemons. */
base::Ref<BuildCatalogue> buildCatalogue(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data,
                                         base::Opt<base::Ref<CatalogueOptions>> options = base::none);

/** Finds and validates one step by its stable id (compiles base once, prices only the requested candidate). */
base::Null<base::Ref<CatalogueStep>> findStep(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, std::string stepId,
                                              base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options = base::none);

}  // namespace cl::sim
