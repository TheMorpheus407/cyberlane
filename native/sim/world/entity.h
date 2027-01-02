// Entity construction and bookkeeping (ids, aliases, removal).
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/rules.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/types.h"

namespace cl::sim {

void applyUnitRules(base::Ref<Entity> e, base::Ref<UnitRules> u);

/** Creates an entity with the next id and appends it; ids therefore follow creation order. */
base::Ref<Entity> addEntity(base::Ref<World> world, EntityKind kind, std::string subtype, Team team, double x, double y, bool publiclyKnown = false);

/** Gives the entity a handle in a team's views. Handles count only what that team has seen. */
double grantAlias(base::Ref<World> world, base::Ref<Entity> e, double team);

/** Gives a disguised unit a fresh enemy-only Drone alias so its true Operative handle is never leaked. */
double grantDisguiseAlias(base::Ref<World> world, base::Ref<Entity> e, double team);

/**
 * Removes any active disguise aliases when vis.disguise ends or breaks. A body in sight whose public handle an illusion
 * carries (revealIllusion) goes on under the one it had as a Drone.
 */
void clearDisguiseAliases(base::Ref<World> world, base::Ref<Entity> e);

/** True when `e` is currently disguised as an allied Drone from `team`'s point of view (and not revealed). */
bool isDisguisedFrom(base::Ref<Entity> e, double team);

/** Handle under which `team` sees `e` right now (disguise alias while hidden as a Drone, otherwise real alias). */
double displayAlias(base::Ref<Entity> e, double team);

/** Resolves a client-supplied handle for `team`, refusing true-alias probes against an unrevealed disguised enemy. */
base::Opt<base::Ref<Entity>> resolveAlias(base::Ref<World> world, double team, double alias);

/**
 * Snapshots owner appearance onto a newly spawned `wld.decoy` or `wld.clone` so enemy views never live-read an unseen
 * owner's state from fog. The enemies get no handle for it before they see it (revealIllusion).
 */
void setupIllusion(base::Ref<World> world, base::Ref<Entity> owner, base::Ref<Entity> illusion, base::Ref<SummonObject> obj);

/** True if enemies are shown the entity as its owner's Operative (`setupIllusion`). */
bool isIllusion(base::Ref<Entity> e);

/** True if `team` sees the entity now, and not as the Drone it is disguised as. */
bool shownAsItself(base::Ref<Entity> e, double team);

/** The kind `team` is shown `e` as: an illusion is an Operative to its enemies, a disguised Operative a Drone. */
EntityKind shownKind(base::Ref<Entity> e, double team);

/**
 * The first time `team` sees an illusion of an enemy: hands out its handle so that no script can tell it from its owner
 * by it. `ownerWasShown`: the team saw the owner (shownAsItself) already before this tick. `drawn`: the illusions whose
 * handle was drawn together with their owner's at this same moment; the function adds to it, the caller begins it empty.
 */
void revealIllusion(base::Ref<World> world, base::Ref<Entity> illusion, double team, bool ownerWasShown, base::Array<base::Ref<Entity>> drawn);

/** The handle of a unit `team` sees as itself: an Operative without one takes its public handle if no illusion holds that. */
void grantOwnAlias(base::Ref<World> world, base::Ref<Entity> e, double team);

/** Gives an unseen Operative its public handle back once none of its illusions holds it any more. */
void restoreRosterAliases(base::Ref<World> world);

/** Drops entities marked as removed, keeping id order. */
void sweepRemoved(base::Ref<World> world);

base::Opt<base::Ref<Entity>> getEntity(base::Ref<World> world, double id);

double distSq(base::Ref<Entity> a, base::Ref<Entity> b);

/** Attack range is measured from the attacker's regulation centre (plus any grown chassis hull) to the target's edge. */
bool inAttackRange(base::Ref<Entity> a, base::Ref<Entity> target);

/** True if `team` currently sees the entity. */
bool seenByTeam(base::Ref<Entity> e, double team);

}  // namespace cl::sim
