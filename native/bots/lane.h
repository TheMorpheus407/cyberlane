// Lane play: last hits, denies, fights, sieges, pushing, and holding a position behind the own Drones.
#pragma once

#include "base/base.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

/** Lane play: last hits, denies, fights, structures, pushing, and otherwise a place behind the own Drones. */
base::Array<sim::Command> laneField(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
