// QualityPreference, WorldQuality (with WORLD_QUALITIES) of packages/client/src/game/render/quality.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM_DECLARED(WorldQuality);
base::Array<WorldQuality> WORLD_QUALITIES();

CL_ENUM(WorldQuality, low, medium, high);

CL_ENUM(QualityPreference, low, medium, high, auto_);

}  // namespace cl::client
