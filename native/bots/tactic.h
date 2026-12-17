// The generic casting tactic: plays any legal build from what its definitions say (analyse.ts). Once per window
// it picks at most one cast, in this order:
//
//   1. stay alive   heal and shield when hurt, flee with dashes, blinks and haste, peel with control
//   2. finish       executes and conditional damage on a target that is low enough
//   3. combine      control first, then everything dodgeable while the target is held, then the rest;
//                   a second control only when the first is about to end (a chain, not an overlap)
//   4. poke         sure hits always, dodgeable ones while resources are above half
//   5. commit       gap closers and pulls into a fight the bot expects to win; attack buffs while attacking
//   6. farm, siege  areas and piercing shots on Drone waves, structure damage on structures, with resources
//                   kept back for the next fight
//
// It reads charges, costs, ranges and shapes from the definitions and the view. It is not a clever player; it is
// meant to show what a build can do, so that the league measures the build and not a hand-written script.

#pragma once

#include <string>

#include "base/base.h"
#include "bots/analyse.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

struct TacticState {
  base::Array<base::Ref<Play>> plays;
  double revision;
  /** Fingerprint of any currently borrowed (`frm.copy`) definitions so `plays` refreshes when a copy lands or expires. */
  std::string borrowedSig;
  /** Tick of the last cast per Program: the view shows the spent charge one window later. */
  base::Record<double> castAt;
  /** A target the bot has just put a sure control on, until the view shows it. */
  double lockId;
  double lockUntil;
  /** Program that is not an attack and takes the bot home (cast by home.ts). */
  base::Null<std::string> uplink;
  /**
   * Per Program, how its dodgeable casts at Operatives have fared lately (a running share between 0 and 1) and
   * whether the last one is still waiting for its hit: against an opponent who does not step aside, a shot that
   * could be dodged is worth firing anyway.
   */
  base::Record<double> landed;
  base::Record<double> waiting;
};
CL_FIELDS(TacticState, plays, revision, borrowedSig, castAt, lockId, lockUntil, uplink, landed, waiting);

base::Ref<TacticState> createTacticState(base::Null<std::string> uplink);

/** The cast the bot wants to make in this window, or null. */
base::Null<sim::Command> tacticCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st);

}  // namespace cl::bots
