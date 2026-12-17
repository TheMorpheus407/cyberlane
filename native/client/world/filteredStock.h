#pragma once

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"

namespace cl::client {

/** Flat service decks and their original surveys share street space with streamed architecture. */
base::Set<base::Ref<WorldPlacement>> filteredStock(base::Array<base::Ref<WorldPlacement>> plan, base::Array<base::Ref<StreetVolume>> buildings,
                                                   base::Record<base::Ref<KitDims>> dimensions);

}  // namespace cl::client
