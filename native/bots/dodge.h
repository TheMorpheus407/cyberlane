// Dodging. The bot steps out of everything it can see coming and that geometry lets it leave: travelling shots,
// areas that are being wound up, telegraphed ground hits, and hostile zones. It reads only its own view: shots
// are entities with a velocity, wind-ups are part of the caster with their aim point, and what a Program does is
// in the caster's public build.
//
// This is the reference opponent of the price function: P(E) prices a delivery by the share of it that such a
// player cannot leave in time (docs/architecture.md, section 6).
#pragma once

#include "base/base.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

/**
 * The move that takes the bot out of the most urgent threat it stands in, or null if it stands in none (or in
 * one it cannot leave).
 */
base::Null<sim::Command> dodgeCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
