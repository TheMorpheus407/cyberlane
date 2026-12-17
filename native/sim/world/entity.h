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

/** Removes any active disguise aliases when vis.disguise ends or breaks. */
void clearDisguiseAliases(base::Ref<World> world, base::Ref<Entity> e);

/** True when `e` is currently disguised as an allied Drone from `team`'s point of view (and not revealed). */
bool isDisguisedFrom(base::Ref<Entity> e, double team);

/** Handle under which `team` sees `e` right now (disguise alias while hidden as a Drone, otherwise real alias). */
double displayAlias(base::Ref<Entity> e, double team);

/** Resolves a client-supplied handle for `team`, refusing true-alias probes against an unrevealed disguised enemy. */
base::Opt<base::Ref<Entity>> resolveAlias(base::Ref<World> world, double team, double alias);

/**
 * Snapshots owner appearance onto a newly spawned `wld.decoy` or `wld.clone` so enemy views never live-read
 * an unseen owner's state from fog, and swaps the enemy-team alias (always from fog, 50/50 PRNG when in sight)
 * so scripts cannot filter illusions via `e.id !== view.players[seat].entityId`.
 */
void setupIllusion(base::Ref<World> world, base::Ref<Entity> owner, base::Ref<Entity> illusion, base::Ref<SummonObject> obj);

/** Drops entities marked as removed, keeping id order, and resyncs roster aliases once a player's illusions end. */
void sweepRemoved(base::Ref<World> world);

base::Opt<base::Ref<Entity>> getEntity(base::Ref<World> world, double id);

double distSq(base::Ref<Entity> a, base::Ref<Entity> b);

/** Attack range is measured from the attacker's regulation centre (plus any grown chassis hull) to the target's edge. */
bool inAttackRange(base::Ref<Entity> a, base::Ref<Entity> target);

/** True if `team` currently sees the entity. */
bool seenByTeam(base::Ref<Entity> e, double team);

}  // namespace cl::sim
