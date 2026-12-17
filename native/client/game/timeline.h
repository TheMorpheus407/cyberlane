// Server time on the client, the buffer of received views, and interpolation.
//
// The server tick "now" is estimated from view arrivals: a view for tick T arrives at the earliest when the
// server reached T, so the client keeps the largest offset seen (local clock to server tick) and lets it creep
// back slowly to follow clock drift. Everything except the own Operative is drawn `delay` ticks in the past
// (1.5 windows), between the two views around that time.

#pragma once

#include "base/base.h"
#include "sim/view/types.h"

namespace cl::client {

struct Interpolated {
  /** Earlier and later view around the render time; `b` is null past the newest view. */
  base::Ref<sim::PlayerView> a;
  base::Null<base::Ref<sim::PlayerView>> b;
  /** 0..1 between a and b. */
  double f;
};
CL_FIELDS(Interpolated, a, b, f);

class Timeline {
 public:
  const double tickRate;
  const double windowTicks;
  const double delay;
  const base::Array<base::Ref<sim::PlayerView>> views = {};

 private:
  base::Null<double> offset = base::none;
  double lastSampleMs = 0;

 public:
  Timeline(double tickRate, double windowTicks);

 private:
  double localTicks(double ms);

 public:
  void push(base::Ref<sim::PlayerView> view, double arrivalMs);

  /** No view has said it yet: the server's tick `tick` falls on `atMs` (the end of the start's countdown). */
  void anchor(double tick, double atMs);

  base::Opt<base::Ref<sim::PlayerView>> latest();

  /** Estimated server tick right now (fractional); 0 before the clock runs. */
  double now(double ms);

  double renderTick(double ms);

  /** The two views around tick `t`. Null until the first view arrived. */
  base::Null<base::Ref<Interpolated>> at(double t);
};

struct EntityState {
  base::Ref<sim::EntityView> e;
  double x;
  double y;
  /** Direction of travel (unit vector), or 0,0 when standing. */
  double dx;
  double dy;
};
CL_FIELDS(EntityState, e, x, y, dx, dy);

/**
 * Entities at render time: those in the earlier view, moved towards their place in the later one. Entities that
 * are gone in the later view stay where they were (a death event hides them at its tick); projectiles that hit
 * close in on their target.
 */
base::Array<base::Ref<EntityState>> interpolate(base::Ref<Interpolated> ip);

}  // namespace cl::client
