// The Program runtime: lifecycle hooks and the per-tick queue phase.
// Casting/equipping live in casting.ts; triggered Daemons live in triggers.ts; execution helpers live in exec.ts.
#pragma once

#include "base/base.h"
#include "sim/programs/casting.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/triggers.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** An Operative died: its casts end, its always-on effects end, its statuses are gone. Charges stay as they are. */
void ownerDied(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e);

void ownerRespawned(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e);

/** A Drone or neutral died: its statuses go with it. */
void unitDied(base::Ref<Rt> rt, base::Ref<Entity> e);

/** Resolves everything in the queue, in order, enforcing an isolated per-seat tick budget so one player's flood never drops another's effects. */
void drain(base::Ref<Rt> rt);

/**
 * The Program phase of a tick, after movement, shots and new attacks, before damage is applied:
 *  1. per player in seat order: wind-ups and channels, toggles, periodic triggers;
 *  2. recharge by time, standing still, cover and distance;
 *  3. statuses: expiry, pulses of damage and healing over time;
 *  4. zones, telegraphs and traps in id order;
 *  5. delayed effects that are due;
 *  6. the queue is resolved front to back; changed stats are derived uniformly after each node.
 */
void updatePrograms(base::Ref<Rt> rt);

/** Queues a node of a Program outside a cast, for tests and tools. */
void queueNode(base::Ref<Rt> rt, base::Ref<Exec> x, double node, base::Ref<FxCtx> c);

}  // namespace cl::sim
