#include "client/game/vfxShotContacts.h"

#include "base/inexact.h"
#include "sim/types.h"

namespace cl::client {

// Two consecutive snapshots bracket a disappearance. The damage tick can be anywhere
// between them, including several rendered frames before the empty snapshot takes over.
base::Map<double, base::Ref<Approach>> finalApproaches(base::Ref<ShotContactsSample> a, base::Ref<ShotContactsSample> b) {
  const base::Map<double, base::Ref<Approach>> approaches = {};
  for (const auto& event : b->events) {
    const auto damage = event.tryAs<sim::ViewEventDamage>();
    if (!damage || damage->attacker == base::none || damage->tick < a->tick) continue;
    if (damage->sourceKind != sim::SourceKind::program && damage->sourceKind != sim::SourceKind::basicAttack &&
        damage->sourceKind != sim::SourceKind::drone && damage->sourceKind != sim::SourceKind::structure)
      continue;
    const auto findEntity = [&](base::Array<base::Ref<SampleEntities>> entities) -> base::Opt<base::Ref<SampleStructures>> {
      const auto entity = entities.find([&](base::Ref<SampleEntities> e) { return e->id == damage->target; });
      if (!entity) return base::none;
      return base::make<SampleStructures>({.id = entity->id, .x = entity->x, .y = entity->y, .radius = entity->radius});
    };
    const auto entity = findEntity(b->entities);
    const auto target = entity ? entity : [&] {
      const auto structure = b->structures.find([&](base::Ref<SampleStructures> e) { return e->id == damage->target; });
      return structure ? structure : findEntity(a->entities);
    }();
    if (!target) continue;
    double closest = base::Infinity;
    base::Opt<base::Ref<SampleEntities>> shot;
    for (const auto& e : a->entities) {
      if (e->kind != sim::EntityViewKind::projectile || e->sourceId != damage->attacker ||
          (damage->sourceKind == sim::SourceKind::program
               ? !damage->program.has() || !damage->program->has() || (**damage->program).empty() || e->program != damage->program
               : e->subtype != "basic" || e->targetId != damage->target) ||
          approaches.has(e->id))
        continue;
      const double distance = base::inexact::hypot(target->x - e->x, target->y - e->y);
      if (distance >= closest || b->entities.some([&](base::Ref<SampleEntities> next) { return next->id == e->id; })) continue;
      closest = distance;
      shot = e;
    }
    if (!shot) continue;
    const double fraction = base::max(0, 1 - target->radius * 0.78 / base::max(closest, 0.001));
    approaches.set(shot->id, base::make<Approach>({.start = a->tick,
                                                   .end = damage->tick,
                                                   .x = shot->x,
                                                   .y = shot->y,
                                                   .dx = (target->x - shot->x) * fraction,
                                                   .dy = (target->y - shot->y) * fraction}));
  }
  return approaches;
}

void ShotContacts::observe(base::Null<base::Ref<sim::PlayerView>> previous, base::Ref<sim::PlayerView> view) {
  if (previous) {
    const auto toSample = [&](base::Ref<sim::PlayerView> snapshot) {
      return base::make<ShotContactsSample>({.tick = snapshot->tick,
                                             .entities = snapshot->entities.map([&](base::Ref<sim::EntityView> e) {
                                               return base::make<SampleEntities>({.id = e->id,
                                                                                  .kind = e->kind,
                                                                                  .subtype = e->subtype,
                                                                                  .sourceId = e->sourceId,
                                                                                  .targetId = e->targetId,
                                                                                  .x = e->x,
                                                                                  .y = e->y,
                                                                                  .radius = e->radius,
                                                                                  .program = e->program});
                                             }),
                                             .structures = snapshot->structures.map([&](base::Ref<sim::StructureView> e) {
                                               return base::make<SampleStructures>({.id = e->id, .x = e->x, .y = e->y, .radius = e->radius});
                                             }),
                                             .events = snapshot->events});
    };
    bySnapshot.set(view, finalApproaches(toSample(*previous), toSample(view)));
  }
}

base::Null<base::Ref<EntityState>> ShotContacts::sample(base::Ref<EntityState> state, base::Null<base::Ref<sim::PlayerView>> later, double tick) {
  const auto snapshot = later ? bySnapshot.get(*later) : base::Opt<base::Map<double, base::Ref<Approach>>>{};
  const auto path = snapshot ? snapshot->get(state->e->id) : base::Opt<base::Ref<Approach>>{};
  if (!path) return state;
  if (tick >= path->end) return base::none;
  const double t = base::max(0, (tick - path->start) / (path->end - path->start));
  const auto copy = base::make<EntityState>(*state);
  copy->x = path->x + path->dx * t;
  copy->y = path->y + path->dy * t;
  return copy;
}

}  // namespace cl::client
