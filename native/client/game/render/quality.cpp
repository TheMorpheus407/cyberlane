// QualityPreference, WorldQuality (with WORLD_QUALITIES) of packages/client/src/game/render/quality.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#include "client/game/render/quality.h"

namespace cl::client {

base::Array<WorldQuality> WORLD_QUALITIES() {
  static thread_local const base::Array<WorldQuality> value = {WorldQuality::low, WorldQuality::medium, WorldQuality::high};
  return value;
}

}  // namespace cl::client
