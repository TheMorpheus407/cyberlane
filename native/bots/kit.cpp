// Casting: when a bot uses which of its Programs. A build lists its Programs with a tactic each; once per window
// the first tactic that applies becomes a cast command. Everything is decided from the filtered view.
#include "bots/kit.h"
#include "bots/geometry.h"

namespace cl::bots {

namespace {
struct LeadResult;
}  // namespace

static bool ready(base::Ref<sim::PlayerView> view, base::Ref<KitEntry> k);
static base::Ref<LeadResult> lead(base::Ref<Brain> b, base::Ref<sim::EntityView> e, double seconds);
static base::Null<base::Ref<sim::EntityView>> nearestEnemy(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range);
static base::Null<base::Ref<sim::EntityView>> waveCentre(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range);
static bool underFire(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

/** Remembers where enemy Operatives were, to estimate their velocity. Call once per window. */
void track(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  for (const auto& e : view->entities) {
    if (e->kind != sim::EntityViewKind::operative || base::str(e->team) == base::str(b->init->team)) continue;
    const auto last = b->seen.get(e->id);
    if (last && view->tick > last->tick && view->tick - last->tick <= 6) {
      const auto dt = (view->tick - last->tick) / b->init->tickRate;
      last->vx = (e->x - last->x) / dt;
      last->vy = (e->y - last->y) / dt;
    } else if (!last || view->tick - last->tick > 6) {
      b->seen.set(e->id, base::make<BrainSeen>({.x = e->x, .y = e->y, .tick = view->tick, .vx = 0, .vy = 0}));
      continue;
    }
    last->x = e->x;
    last->y = e->y;
    last->tick = view->tick;
  }
}

static bool ready(base::Ref<sim::PlayerView> view, base::Ref<KitEntry> k) {
  const auto me = view->self;
  if (k->bandwidth.orElse(0) > me->bandwidth || k->energy.orElse(0) > me->energy) return false;
  for (const auto& p : me->programs)
    if (p->id == k->id) return p->charges >= 1;
  return false;
}

namespace {
struct LeadResult {
  double x;
  double y;
};
CL_FIELDS(LeadResult, x, y);
}  // namespace

/** Where a unit will be after `seconds`, if it keeps walking as it did during the last window. */
static base::Ref<LeadResult> lead(base::Ref<Brain> b, base::Ref<sim::EntityView> e, double seconds) {
  const auto s = b->seen.get(e->id);
  // A stunned or rooted target stays where it is.
  if (!s || e->disabled || e->rooted) return base::make<LeadResult>({.x = e->x, .y = e->y});
  return base::make<LeadResult>({.x = e->x + s->vx * seconds, .y = e->y + s->vy * seconds});
}

static base::Null<base::Ref<sim::EntityView>> nearestEnemy(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range) {
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  double bestD = base::Infinity;
  for (const auto& e : view->entities) {
    if (e->kind != sim::EntityViewKind::operative || base::str(e->team) == base::str(b->init->team)) continue;
    const auto d = dist(e->x, e->y, view->self->x, view->self->y) - e->radius;
    if (d <= range && (d < bestD || (d == bestD && best != base::none && e->id < best->id))) {
      best = e;
      bestD = d;
    }
  }
  return best;
}

/** The Drone of an enemy wave around which most others stand, if there are at least three in range. */
static base::Null<base::Ref<sim::EntityView>> waveCentre(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range) {
  const auto drones = view->entities.filter([&](base::Ref<sim::EntityView> e) {
    return e->kind == sim::EntityViewKind::drone && base::str(e->team) != base::str(b->init->team) &&
           dist(e->x, e->y, view->self->x, view->self->y) <= range;
  });
  if (drones.length() < 3) return base::none;
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  double bestN = 0;
  for (const auto& d : drones) {
    double n = 0;
    for (const auto& o : drones)
      if (dist(d->x, d->y, o->x, o->y) <= 3) n++;
    if (n > bestN || (n == bestN && best != base::none && d->id < best->id)) {
      best = d;
      bestN = n;
    }
  }
  return best;
}

static bool underFire(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  return view->tick - b->attackedTick <= b->init->tickRate || nearestEnemy(b, view, 8) != base::none;
}

/**
 * The cast the bot wants to make in this window, or null. At most one: a cast shares the action of the window
 * with an attack command.
 */
base::Null<sim::Command> castCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Array<base::Ref<KitEntry>> kit) {
  const auto me = view->self;
  if (!me->alive || me->disabled || me->casting != base::none) return base::none;
  // One decision per command window: the answer to the last cast is not in this view yet.
  if (view->tick - b->castTick < 2 * b->init->windowTicks) return base::none;
  const auto share = me->integrity / me->maxIntegrity;
  for (const auto& k : kit) {
    if (!ready(view, k)) continue;
    base::Null<sim::Command> cmd = base::none;
    if (k->use == Tactic::shot || k->use == Tactic::circle) {
      const auto foe = nearestEnemy(b, view, k->range * 0.92);
      if (foe) {
        const auto d = dist(foe->x, foe->y, me->x, me->y);
        const auto t = k->windup.orElse(0) + (k->use == Tactic::shot ? d / k->speed.orElse(20) : k->delay.orElse(0)) + 0.1;
        const auto p = lead(b, *foe, t);
        cmd = base::make<sim::CommandCast>({.program = k->id, .x = p->x, .y = p->y});
      } else if (k->farm.orElse(false) && me->bandwidth > me->maxBandwidth * 0.6) {
        const auto wave = waveCentre(b, view, k->range * 0.9);
        if (wave) cmd = base::make<sim::CommandCast>({.program = k->id, .x = wave->x, .y = wave->y});
      }
    } else if (k->use == Tactic::target || k->use == Tactic::gapclose) {
      const auto foe = nearestEnemy(b, view, k->range - 0.2);
      if (foe && (k->below == base::none || foe->integrity <= *k->below * foe->maxIntegrity)) {
        // A gap closer commits the bot to the fight: only onto a target that is weaker, and not from a retreat.
        const auto wants = k->use == Tactic::target || (b->mode == BrainMode::field && foe->integrity / foe->maxIntegrity <= share + 0.15 &&
                                                        share > b->persona->retreatAt + 0.15);
        if (wants) cmd = base::make<sim::CommandCast>({.program = k->id, .target = foe->id});
      }
    } else if (k->use == Tactic::nova) {
      if (nearestEnemy(b, view, k->range * 0.85)) cmd = base::make<sim::CommandCast>({.program = k->id});
    } else if (k->use == Tactic::shield) {
      if (share < k->below.orElse(0.8) && underFire(b, view)) cmd = base::make<sim::CommandCast>({.program = k->id});
    } else if (k->use == Tactic::heal) {
      if (share < k->below.orElse(0.6)) cmd = base::make<sim::CommandCast>({.program = k->id});
    } else if (k->use == Tactic::buff) {
      if (me->order == sim::SelfViewOrder::attack && me->targetId != base::none && me->attackReadyIn <= 6) {
        const auto t = [&]() -> base::Opt<base::Union<sim::EntityView, sim::StructureView>> {
          const auto entity = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == me->targetId; });
          if (entity) return *entity;
          const auto structure = view->structures.find([&](base::Ref<sim::StructureView> s) { return s->id == me->targetId; });
          if (structure) return *structure;
          return base::none;
        }();
        // Worth it against Operatives, structures and camps, not against a Drone.
        if (t != base::none && t->visit([](const auto& target) { return base::str(target->kind); }) != "drone" &&
            dist(CL_GET(*t, x), CL_GET(*t, y), me->x, me->y) <= me->attackRange + CL_GET(*t, radius) + 0.5)
          cmd = base::make<sim::CommandCast>({.program = k->id});
      }
    } else if (k->use == Tactic::escape) {
      if (b->mode == BrainMode::home && !me->inBase && !me->rooted && nearestEnemy(b, view, 8))
        cmd = base::make<sim::CommandCast>({.program = k->id, .x = b->spawn->x, .y = b->spawn->y});
    }
    if (cmd) {
      b->castTick = view->tick;
      return cmd;
    }
  }
  return base::none;
}

/** Puts a cast into the commands of a window: it takes the place of an attack command, which shares its slot. */
base::Array<sim::Command> withCast(base::Array<sim::Command> commands, base::Null<sim::Command> cast) {
  if (cast == base::none) return commands;
  const base::Array<sim::Command> out{};
  for (const auto& c : commands)
    if (CL_GET(c, type) != sim::CommandTag::attack && CL_GET(c, type) != sim::CommandTag::cast && CL_GET(c, type) != sim::CommandTag::cancel)
      out.push(c);
  out.push(*cast);
  return out;
}

}  // namespace cl::bots
