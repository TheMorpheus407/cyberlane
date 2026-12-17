// Death, retreat and shopping trips: when a bot leaves the field and when it comes back.
#pragma once

#include "base/base.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

/**
 * Handles death, retreat and shopping trips. Returns the commands for this window, or null if the bot is in the
 * field and free to play.
 */
base::Null<base::Array<sim::Command>> homeLogic(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
