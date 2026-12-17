// Jungler: clears camps by what they are worth for the time they take, and plays its lane while none is up.
// It learns the state of a camp only by looking: a camp it finds empty is assumed to return one respawn later.
//
// Worth (M5): the Credits of the camp plus, for a buff camp, a guess of what the buff is worth (the pickup falls
// at the camp's post and is collected by objectives.ts). Buff camps of the enemy half are on the list once the
// match is a few minutes old, while the bot is healthy and no enemy is near.
#pragma once

#include "base/base.h"
#include "bots/api.h"

namespace cl::bots {

base::Ref<Bot> createJungler(base::Ref<BotInit> init);

}  // namespace cl::bots
