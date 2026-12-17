// A bot that plays one of the builds: it shops by the build's opening, plays its lane like the Laner, casts its
// Programs and, if the build says so, dodges. Casting follows the generic tactic (tactic.ts), which reads the
// definitions; a build with `tactic: "kit"` uses its hand-written kit instead (kit.ts), kept for comparison.
#pragma once

#include "base/base.h"
#include "bots/api.h"
#include "bots/builds.h"

namespace cl::bots {

BotFactory createBuildBot(base::Ref<BuildSpec> spec);

/**
 * A bot that does nothing but step out of what it sees coming. It is the dodging target of the reference model
 * on its own, without a lane to play: tests and tools use it to measure what can be dodged.
 */
base::Ref<Bot> createDodgeOnly(base::Ref<BotInit> init);

/**
 * One factory per build of the comparison, by name. `<name>.kit` is the same build cast by its hand-written kit
 * instead of the generic tactic: the league uses the pair to check that the generic tactic plays no worse.
 */
base::Record<BotFactory> BUILD_BOTS();

}  // namespace cl::bots
