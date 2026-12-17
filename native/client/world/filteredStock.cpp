#include "client/world/filteredStock.h"
#include "client/world/buildings/plots.h"
#include "client/world/kitDelivery.h"
#include "client/world/solidFootprints.h"

namespace cl::client {

/** Flat service decks and their original surveys share street space with streamed architecture. */
base::Set<base::Ref<WorldPlacement>> filteredStock(base::Array<base::Ref<WorldPlacement>> plan, base::Array<base::Ref<StreetVolume>> buildings,
                                                   base::Record<base::Ref<KitDims>> dimensions) {
  const auto occupied = base::create<Plots>();
  const base::Set<base::Ref<WorldPlacement>> accepted{};
  for (const auto& building : buildings) occupied->add(building);
  for (const auto& p : plan) {
    if (p->layer != Layer::scenery || !p->solid || !hasKitModel(p->part) || !dimensions.has(p->part)) continue;
    const auto volume = kitVolume(p, dimensions[p->part]);
    if (occupied->available(volume, bayBounds(volume))) {
      accepted.add(p);
      occupied->add(volume);
    }
  }
  return accepted;
}

}  // namespace cl::client
