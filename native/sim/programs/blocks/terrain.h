// Wave 7 Terrain & World Object blocks: wld.wall, wld.enclosure, wld.pickup, wld.smoke, ter.brush.
// Temporary walls stop what their two blocking properties say (programs/blocking.ts) without mutating the static
// nav grid; smoke and brush integrate directly with server-side fog in systems/vision.ts.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> wldWall();

base::Ref<BlockSpec> wldEnclosure();

base::Ref<BlockSpec> wldPickup();

base::Ref<BlockSpec> wldSmoke();

base::Ref<BlockSpec> terBrush();

}  // namespace cl::sim
