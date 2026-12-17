// Neutral objectives (M5): the buffs of camps, the Relay and the Wrecker. The numbers are in content/balance.json
// under `buffs` and `objectives`; the rule decisions are listed in the README of this package ("M5").
//
// Buffs    A buff is a set of granted Programs with an end tick (programs/runtime.ts, grantPrograms). It is
//          collected from a pickup, ends on its tick, and drops as a pickup again when its holder dies.
// Relay    Held by standing at it. The holder's team sees the trench and earns Credits.
// Wrecker  A neutral machine in its pit. The team of the killing blow gets a mech that joins a lane as a Drone.

#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/programs/types.h"
#include "sim/types.h"

#include <string>

namespace cl::sim {

/**
 * Gives a player a buff until `until`. Decision: an Operative holds any number of different buffs; the same
 * buff again does not stack, the later end counts.
 */
void grantBuff(base::Ref<Rt> rt, base::Ref<Player> player, std::string name, double until);

/** Buffs end on their tick, wherever their holder is. */
void expireBuffs(base::Ref<Rt> rt);

/** Creates a pickup. `buffUntil` 0: a fresh drop of a camp that grants the full duration when it is collected. */
base::Ref<Entity> dropPickup(base::Ref<MatchContext> ctx, base::Ref<World> world, std::string buff, double x, double y, double buffUntil,
                             double originTeam);

/**
 * An Operative died: every buff it held falls where it died, as a pickup that carries the buff's end tick.
 * Anybody may collect it: the killer's team steals it, the holder's team saves it.
 */
void dropBuffs(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e);

/**
 * Pickups disappear when their time is up, and are collected by a living Operative that touches them. If several
 * touch one in the same tick the nearest gets it; at the same distance the lower seat on even ticks and the
 * higher seat on odd ticks, so that neither team keeps that edge.
 */
void updatePickups(base::Ref<Rt> rt);

/** True if the point lies in the area the Relay shows to its holder: the map's shapes with the Relay's tags. */
bool inRelaySight(base::Ref<MatchContext> ctx, double x, double y);

/**
 * The Relay is taken by standing at it. A team makes progress in a tick in which at least one of its living
 * Operatives stands within the capture radius and no enemy Operative does. With both teams there nothing moves;
 * with nobody there (or only the holder) the progress runs back at the same speed. At full progress the team
 * holds the Relay, and for the lock time nobody can make progress. Taking it from the other team is the same
 * capture: there is no neutral step in between.
 */
void updateRelay(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** While a team holds the Relay every one of its players earns the Relay's income, alive or dead, like passive income. */
void relayIncome(base::Ref<MatchContext> ctx, base::Ref<World> world);

/**
 * The lane the mech joins. Decision: the lane on which the taking team is furthest ahead, counted as the enemy
 * structures of the lane that do not stand (destroyed Nodes, Gates that are down); if the lanes are level, the
 * lane whose route passes nearest to the Wrecker's pit; then the first lane of the map. All of it is public.
 */
double wreckerLane(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double x, double y);

/** The mech: a Drone of the taking team that walks from the pit to its lane and then down the lane's route. */
base::Ref<Entity> spawnMech(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, double lane, double x, double y);

/** Timers of the Wrecker: the neutral machine returns to its pit, and a taken one sets off as a mech. */
void updateWrecker(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Damage to the neutral Wrecker is remembered per seat: it chooses its targets among those who fight it. */
void noteWreckerHit(base::Ref<World> world, base::Ref<Entity> victim, base::Ref<Entity> attacker);

/**
 * Target rule of the neutral Wrecker. Decision: every few seconds, and whenever it has no target, it turns on
 * the attacker with the most Integrity among the Operatives that damaged it within the last two such periods
 * and stand within its leash. A team therefore shares its fire, and one Operative alone takes all of it.
 * Ties: lower seat on even ticks, higher seat on odd ticks. Returns the target or undefined.
 */
base::Opt<base::Ref<Entity>> wreckerTarget(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e,
                                           base::Opt<base::Ref<Entity>> current);

/**
 * The neutral Wrecker was destroyed. The team of the killing blow takes it: every member is paid, the lane is
 * chosen, and after a short delay the mech sets off from the pit. The pit is empty until the respawn time.
 */
void wreckerTaken(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer);

}  // namespace cl::sim
