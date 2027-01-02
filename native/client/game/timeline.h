// Server time on the client, the buffer of received views, and interpolation.
//
// The server tick "now" is estimated from view arrivals: a view for tick T arrives at the earliest when the
// server reached T, so the largest offset (local clock to server tick) of the last seconds counts. The clock that is
// shown glides towards that estimate, so that no arrival makes it jump, but it is never behind a view that is here.
// Everything except the own Operative is drawn `delay` ticks in the past, between the two views around that time: a
// little more than a window where every view comes in time, 1.5 windows where some do not.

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
  const base::Array<base::Ref<sim::PlayerView>> views = {};

 private:
  /** The estimate: server tick minus local clock. */
  base::Null<double> offset = base::none;
  /** What each view of the last seconds said by itself, oldest first. */
  const base::Array<double> samples = {};
  /** How many ticks behind the shown clock the views of the last minute came, oldest first. */
  const base::Array<double> lateness = {};
  /** The shown clock's offset and the delay, both gliding, and how far they have glided (ms). */
  double shownOffset = 0;
  double shownDelay;
  double wantedDelay;
  double glidedMs = 0;
  /** The first of the far too late views in a row: when it came and what it said. */
  base::Null<double> stoodSince = base::none;
  double stoodSample = 0;
  /** When the first of the views in a row came that were more than a window late. */
  base::Null<double> lateSince = base::none;

 public:
  Timeline(double tickRate, double windowTicks);

 private:
  double localTicks(double ms);

  /** Whether one more view makes it certain that the server's clock stood still and is now far behind the estimate. */
  bool serverStood(double sample, double arrivalMs);

  /** Takes what one more view said into the estimate. */
  void estimate(double sample, double arrivalMs);

  /** Puts the shown clock on the estimate at once. */
  void jump();

  /** Moves the shown clock and the delay on to `ms`. */
  void glide(double ms);

 public:
  void push(base::Ref<sim::PlayerView> view, double arrivalMs);

  /** No view has said it yet: the server's tick `tick` falls on `atMs` (the end of the start's countdown). */
  void anchor(double tick, double atMs);

  base::Opt<base::Ref<sim::PlayerView>> latest();

  /** Estimated server tick right now (fractional); 0 before the clock runs. */
  double now(double ms);

  /** How many ticks in the past everything but the own Operative is drawn at `ms`. */
  double delay(double ms);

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
