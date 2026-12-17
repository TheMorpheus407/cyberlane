// Denier: plays like the Laner and additionally finishes its own low Drones (attack with allowOwn), so that the
// enemy receives only the reduced share for them.
#pragma once

#include "base/base.h"
#include "bots/api.h"

namespace cl::bots {

base::Ref<Bot> createDenier(base::Ref<BotInit> init);

}  // namespace cl::bots
