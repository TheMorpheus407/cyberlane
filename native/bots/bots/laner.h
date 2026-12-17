// Laner: walks its lane, last-hits, fights, attacks structures behind its Drones, goes home when low, buys Augments.
#pragma once

#include "base/base.h"
#include "bots/api.h"

namespace cl::bots {

base::Ref<Bot> createLaner(base::Ref<BotInit> init);

}  // namespace cl::bots
