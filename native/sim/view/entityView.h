// Fog-filtered per-entity and per-zone view serialization, including disguise/illusion masking and attackCharge privacy.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/view/types.h"

namespace cl::sim {

/** Handle of entity `id` for `team`, or null if the team does not see it right now. */
base::Null<double> visibleAlias(base::Ref<World> world, double team, double id);

/**
 * Statuses on a unit as `team` may see them. A stack's name is given only if the stack belongs to the viewing
 * team or its owner is seen (decision taken in the M2/M3 merge).
 */
base::Array<base::Ref<EffectView>> effectsOf(base::Ref<World> world, base::Ref<Entity> e, double team);

base::Null<base::Ref<CastingView>> castingOf(base::Ref<World> world, base::Ref<Entity> e);

bool isDisabled(base::Ref<Entity> e);

/** M5: the buffs an Operative holds. They are seen with their holder, like statuses. */
base::Array<base::Ref<BuffView>> buffsOf(base::Ref<World> world, base::Ref<Entity> e);

/** Vision radius of a unit as a source, as `systems/vision.ts` uses it: living bodies with a vision range. */
double visionOf(base::Ref<Entity> e);

base::Ref<EntityView> entityView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> e);

base::Null<base::Ref<ZoneView>> zoneView(base::Ref<World> world, double team, base::Ref<Entity> e);

}  // namespace cl::sim
