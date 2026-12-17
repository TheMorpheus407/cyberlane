// Damage: mitigation by type, and resolution of everything that hit within one tick.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::sim {

/** damage taken = damage * base / (base + defence * (1 - pen)). Kinetic meets Plating, Tech meets Firewall, Override neither. */
double mitigate(double base_, double amount, DamageType type, double plating, double firewall, double pen = 0);

/**
 * Applies every instance queued in this tick. All of them were launched from the state before this step, so two
 * units can kill each other in the same tick. The first lethal instance is the killing blow; to keep that from
 * always favouring the same side, the queue is read front to back on even ticks and back to front on odd ticks.
 */
void applyDamageQueue(base::Ref<MatchContext> ctx, base::Ref<World> world);

void applyDamage(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> target, base::Ref<DamageInstance> inst);

}  // namespace cl::sim
