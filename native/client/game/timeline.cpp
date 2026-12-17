// Server time on the client, the buffer of received views, and interpolation.
//
// The server tick "now" is estimated from view arrivals: a view for tick T arrives at the earliest when the
// server reached T, so the client keeps the largest offset seen (local clock to server tick) and lets it creep
// back slowly to follow clock drift. Everything except the own Operative is drawn `delay` ticks in the past
// (1.5 windows), between the two views around that time.

#include "client/game/timeline.h"

#include "client/game/contactIntegrity.h"
#include "sim/view/types.h"

namespace cl::client {

constexpr double KEEP_TICKS = 150;

Timeline::Timeline(double tickRate, double windowTicks) : tickRate(tickRate), windowTicks(windowTicks), delay{windowTicks * 1.5} {}

double Timeline::localTicks(double ms) {
  return (ms * this->tickRate) / 1000;
}

void Timeline::push(base::Ref<sim::PlayerView> view, double arrivalMs) {
  const auto last = this->views.get(this->views.length() - 1);
  if (last && view->tick <= last->tick) {
    // A reconnect can repeat a tick; the newer message wins.
    if (view->tick == last->tick) this->views.set(this->views.length() - 1, view);
    return;
  }
  this->views.push(view);
  while (this->views.length() > 2 && this->views[1]->tick < view->tick - KEEP_TICKS) this->views.shift();
  const double sample = view->tick - this->localTicks(arrivalMs);
  if (this->offset == base::none || sample > *this->offset || sample < *this->offset - 3 * this->windowTicks) {
    // Forward at once; a large backward step (server restarted the clock) too.
    this->offset = sample;
  } else {
    // Creep back by at most 0.5 ticks per second, so that jitter does not shake the render time.
    const double dt = (arrivalMs - this->lastSampleMs) / 1000;
    this->offset = base::max(sample, *this->offset - 0.5 * base::max(0, dt));
  }
  this->lastSampleMs = arrivalMs;
}

/** No view has said it yet: the server's tick `tick` falls on `atMs` (the end of the start's countdown). */
void Timeline::anchor(double tick, double atMs) {
  this->offset = tick - this->localTicks(atMs);
  this->lastSampleMs = atMs;
}

base::Opt<base::Ref<sim::PlayerView>> Timeline::latest() {
  return this->views.get(this->views.length() - 1);
}

/** Estimated server tick right now (fractional); 0 before the clock runs. */
double Timeline::now(double ms) {
  return this->offset == base::none ? 0 : base::max(0, this->localTicks(ms) + *this->offset);
}

double Timeline::renderTick(double ms) {
  return this->now(ms) - this->delay;
}

/** The two views around tick `t`. Null until the first view arrived. */
base::Null<base::Ref<Interpolated>> Timeline::at(double t) {
  const auto v = this->views;
  if (v.length() == 0) return base::none;
  if (t <= v[0]->tick)
    return base::make<Interpolated>({.a = v[0], .b = v.length() > 1 ? base::Null<base::Ref<sim::PlayerView>>(v[1]) : base::none, .f = 0});
  for (double i = v.length() - 1; i >= 0; i--) {
    if (v[i]->tick <= t) {
      const base::Null<base::Ref<sim::PlayerView>> b = v.get(i + 1);
      const double f = b ? base::min(1, (t - v[i]->tick) / (b->tick - v[i]->tick)) : 0;
      return base::make<Interpolated>({.a = v[i], .b = b, .f = f});
    }
  }
  return base::make<Interpolated>({.a = v[0], .b = base::none, .f = 0});
}

/**
 * Entities at render time: those in the earlier view, moved towards their place in the later one. Entities that
 * are gone in the later view stay where they were (a death event hides them at its tick); projectiles that hit
 * close in on their target.
 */
base::Array<base::Ref<EntityState>> interpolate(base::Ref<Interpolated> ip) {
  const auto a = ip->a;
  const auto b = ip->b;
  const double f = ip->f;
  const base::Map<double, base::Ref<sim::EntityView>> later{};
  if (b)
    for (const auto& e : b->entities) later.set(e->id, e);
  const base::Array<base::Ref<EntityState>> out{};
  for (const auto& e : a->entities) {
    const auto n = later.get(e->id);
    if (n) {
      const double dx = n->x - e->x;
      const double dy = n->y - e->y;
      const double len = base::sqrt(dx * dx + dy * dy);
      auto shown = f > 0.5 ? *n : e;
      if (b && e->integrity != n->integrity) {
        const double integrity = contactIntegrity(e->integrity, n->integrity, e->id, b->events, a->tick + f * (b->tick - a->tick));
        if (shown->integrity != integrity) {
          shown = base::make<sim::EntityView>(*shown);
          shown->integrity = integrity;
        }
      }
      out.push(base::make<EntityState>(
          {.e = shown, .x = e->x + dx * f, .y = e->y + dy * f, .dx = len > 1e-4 ? dx / len : 0, .dy = len > 1e-4 ? dy / len : 0}));
    } else if (e->kind == sim::EntityViewKind::projectile && e->targetId != base::none) {
      const auto target = later.get(*e->targetId);
      const auto t = target.has() ? target : a->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == *e->targetId; });
      if (t) out.push(base::make<EntityState>({.e = e, .x = e->x + (t->x - e->x) * f, .y = e->y + (t->y - e->y) * f, .dx = 0, .dy = 0}));
    } else {
      out.push(base::make<EntityState>({.e = e, .x = e->x, .y = e->y, .dx = 0, .dy = 0}));
    }
  }
  return out;
}

}  // namespace cl::client
