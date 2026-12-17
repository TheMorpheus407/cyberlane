// Jungle: camps of neutrals that stand, hit back, pay Credits and return after a while, and the neutral Wrecker,
// which behaves like a camp of one with its own target rule. What the camps' buffs, the Relay and the Wrecker do
// is in systems/objectives.ts (M5).
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

void updateCamps(base::Ref<MatchContext> /*ctx*/, base::Ref<World> world);

/** Neutrals attack whoever hit their camp, as long as that unit stays within the leash around their post. */
void updateNeutrals(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Every living neutral member of the camp turns on the attacker, unless it is already fighting someone. */
void noteCampAttacked(base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker);

/**
 * Bookkeeping after a camp member died: when the last one is gone the respawn timer starts and the camp's buff
 * falls as a pickup at the camp's post. Decision: at the post, not into the killer's hands, so that it can be
 * taken by whoever gets there first.
 */
void noteNeutralDeath(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> victim, double killerSeat);

}  // namespace cl::sim
