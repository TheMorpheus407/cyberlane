// Standing orders of Operatives. A move order walks a route; an attack order closes in and keeps attacking
// until the target stops being a legal target.
//
// An Operative without an order stands guard: it attacks by itself while it merely stands, and only the stop key
// ends that. The rule, chosen after the standard of the genre (an idle hero attacks by
// itself and only the stop key ends that), with the leash of a guarding unit so that nobody is led away:
//  - Whom it takes, in this order: the enemy Operative that damaged it within the last `answerSeconds`; the
//    enemy unit in attack range nearest to it (the attack-move's rule, without neutrals: a camp or the Wrecker is
//    not woken by standing near it); another unit that damaged it (a siege Drone from outside its range, a neutral
//    it provoked); a structure in attack range. Sensors and own Drones never.
//  - How far it follows: its place is where it stood when its last order ended. An attacker is answered if it
//    can be reached without going further than `leash` metres from that place, a target taken by itself is
//    followed that far and then let go, and the Operative stays where it then is; the place does not move with it,
//    so hit after hit leads it no further.
//  - While it fights a unit it took by itself, an enemy Operative that damages it becomes its target. A target
//    the player named is never changed.
//  - `stop` (S) ends it: the Operative holds until the next move, attack or attack-move order. A walk order is
//    carried out without looking left or right; guard begins again where it ends.
//  - It takes nothing by itself while it channels (the Uplink), while it is hidden (an attack would uncover it),
//    and for `pauseSeconds` after a gap closer of its own, in which hits on it are not noted either (it does not
//    turn round where it lands; a player who orders nothing and is still attacked after that is
//    defended like anybody standing).
// The three numbers are content (balance.json, `operative.guard`; leash 5 m, answer 3 s, pause 2 s as shipped);
// without them, or with a leash of 0, there is no guard and an Operative without an order does nothing.
// Attack mode (an attack-move, and an attack order with `keep` whose target is gone) is as it was: it takes what
// comes into attack range, follows without a leash and walks on to its point; it now answers an attacker too.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

void clearOrder(base::Ref<Entity> e);

/**
 * Starts attacking `target` (it must be a legal target); the chase route is planned in the next decision step.
 * `self` says that the Operative took the target by itself.
 */
void startAttack(base::Ref<Entity> e, base::Ref<Entity> target, bool allowOwn, bool self = false);

/**
 * The target an attack-move takes, or undefined: among the enemy units and neutrals the team sees that are in
 * attack range (centre to edge), the one nearest to the reference point; structures only if no unit qualifies.
 * Ties go to the lower id. Rule decision (M3 merge): this is the client's M2 attack-move rule moved into the core.
 * Standing guard asks without neutrals.
 */
base::Opt<base::Ref<Entity>> acquireTarget(base::Ref<World> world, base::Ref<Entity> e, double refX, double refY, bool neutrals = true);

/**
 * `attacker` damaged the Operative `victim`: it is the unit the victim answers for `answerSeconds`. A Drone or
 * a neutral does not take the place of an enemy Operative that is still being answered. Hits in the pause after a
 * gap closer of its own are not noted.
 */
void noteAttacker(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker);

void updateOperatives(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
