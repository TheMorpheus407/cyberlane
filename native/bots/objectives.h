// Neutral objectives for the default bots: buff pickups, the Relay, the Wrecker and its mech (M5). The same
// rules as the script packages use (content/scripts/common/objectives.lua).
//
// A team of bots does not talk, but every member reads the same team view. Each question is answered from what
// the whole team sees (positions and Integrity of allies, the public state of the objectives, the kill feed),
// so every member reaches the same answer about who goes:
//
//   pickups  the ally nearest to a pickup takes it, if it is close enough for its role and the place is safe;
//   Relay    the nearest fit ally captures it when it is free or the enemy's and not locked; while the team
//            holds it and the mast shows an enemy capture, as many allies as there are enemies go to defend;
//   Wrecker  up to three fit allies near enough go when the team outnumbers the enemy by two (after a won
//            fight) and can afford its fire, or when the enemy has it low; they gather outside its leash,
//            start together, and leave when they are outnumbered at the pit or too hurt;
//   mech     when a Wrecker is taken (the lane is announced) the jungler plays that lane for a while.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

CL_ENUM(Role, lane, jungle);

/**
 * One window of objective play, or null if the window belongs to the role. Called after the walk home was
 * decided and before the lane or the jungle.
 */
base::Null<base::Array<sim::Command>> objectiveField(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, Role role);

/** The lane the jungler should play right now because a Wrecker's mech walks it, or null. */
base::Null<std::string> mechLane(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
