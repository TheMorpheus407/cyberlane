// Server time on the client, the buffer of received views, and interpolation.
//
// The server tick "now" is estimated from view arrivals: a view for tick T arrives at the earliest when the
// server reached T, so the largest offset (local clock to server tick) of the last seconds counts. The clock that is
// shown glides towards that estimate, so that no arrival makes it jump, but it is never behind a view that is here.
// Everything except the own Operative is drawn `delay` ticks in the past, between the two views around that time: a
// little more than a window where every view comes in time, 1.5 windows where some do not.

#include "client/game/timeline.h"

#include "client/game/contactIntegrity.h"
#include "sim/view/types.h"

namespace cl::client {

constexpr double KEEP_TICKS = 150;
/** The estimate is the best sample of this long: both clocks drift far less than that in seconds. */
constexpr double ESTIMATE_TICKS = 150;
/** Every view of this long came more than a window late: the server's clock or the way to it has changed. */
constexpr double CHANGED_TICKS = 30;
/** And they came over this long: what the line held back and let go at once says nothing about the way. */
constexpr double CHANGED_FOR = CHANGED_TICKS / 2;
/** Later than this many windows, and after STOOD_FOR windows still as late: the server stood still. */
constexpr double STOOD_WINDOWS = 3;
constexpr double STOOD_FOR = 1.5;
/** Share of the clock's pace by which the shown clock may run faster and slower to follow the estimate. */
constexpr double GAIN = 0.1;
constexpr double LOSE = 0.01;
/** The same for the delay. */
constexpr double DELAY_GROWS = 0.03;
constexpr double DELAY_SHRINKS = 0.01;
constexpr double DELAY_RETURNS = 0.04;
/** The delay in windows at the start and on a line with late views; none is worth a longer one. */
constexpr double LONGEST_DELAY = 1.5;
/** So many ticks longer it may be for a moment, where the clock was behind a view; it returns at DELAY_RETURNS. */
constexpr double DELAY_ROOM = 1;
/** The delay covers the latest view of the last minute and a little more, in ticks. */
constexpr double LATENESS_TICKS = 1800;
constexpr double DELAY_MARGIN = 0.35;
constexpr double DELAY_LEAST_MARGIN = 0.5;
/** Fewer views say nothing about the line. */
constexpr double VIEWS_TO_JUDGE = 20;

Timeline::Timeline(double tickRate, double windowTicks)
    : tickRate(tickRate), windowTicks(windowTicks), shownDelay(windowTicks * LONGEST_DELAY), wantedDelay(windowTicks * LONGEST_DELAY) {}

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
  this->estimate(sample, arrivalMs);
  this->lateness.push(this->shownOffset - sample);
  if (this->lateness.length() > LATENESS_TICKS / this->windowTicks) this->lateness.shift();
  if (this->lateness.length() >= VIEWS_TO_JUDGE) {
    const double margin = base::max(DELAY_LEAST_MARGIN, base::max(this->lateness) + DELAY_MARGIN);
    this->wantedDelay = base::min(this->windowTicks * LONGEST_DELAY, this->windowTicks + margin);
  }
}

bool Timeline::serverStood(double sample, double arrivalMs) {
  const double half = this->windowTicks / 2;
  if (this->offset == base::none || sample >= *this->offset - STOOD_WINDOWS * this->windowTicks) {
    this->stoodSince = base::none;
    return false;
  }
  if (this->stoodSince == base::none || base::abs(sample - this->stoodSample) > half) {
    this->stoodSince = arrivalMs;
    this->stoodSample = sample;
  }
  // What only the line held back comes at once, or the first views one by one, a way there and back apart and each as
  // late as the one before (TCP sends again like this); two of them prove nothing.
  if (this->localTicks(arrivalMs - *this->stoodSince) < STOOD_FOR * this->windowTicks) return false;
  this->stoodSince = base::none;
  return true;
}

void Timeline::estimate(double sample, double arrivalMs) {
  const bool first = this->offset == base::none;
  if (this->serverStood(sample, arrivalMs)) this->samples.setLength(0);
  this->samples.push(sample);
  if (this->samples.length() > ESTIMATE_TICKS / this->windowTicks) this->samples.shift();
  this->offset = base::max(this->samples);
  const double enough = base::ceil(CHANGED_TICKS / this->windowTicks);
  if (sample >= *this->offset - this->windowTicks)
    this->lateSince = base::none;
  else if (this->lateSince == base::none)
    this->lateSince = arrivalMs;
  if (this->samples.length() > enough && this->lateSince != base::none && this->localTicks(arrivalMs - *this->lateSince) >= CHANGED_FOR) {
    const auto lately = this->samples.slice(-enough);
    if (base::max(lately) < *this->offset - this->windowTicks) {
      this->samples.splice(0, this->samples.length() - enough);
      this->offset = base::max(lately);
    }
  }
  if (first || base::abs(*this->offset - this->shownOffset) > this->windowTicks) this->jump();
  // A view that is here says that the server's clock has come so far. What is drawn in the past goes on evenly all the
  // same, unless it would fall back for good: the client hears of 100 ms a frame at most, so that every longer frame
  // leaves its clock behind.
  const double behind = base::max(0, sample - this->shownOffset);
  this->shownOffset += behind;
  this->shownDelay = base::min(this->windowTicks * LONGEST_DELAY + DELAY_ROOM, this->shownDelay + behind);
}

void Timeline::jump() {
  this->shownOffset = *this->offset;
}

void Timeline::glide(double ms) {
  if (this->offset == base::none || ms <= this->glidedMs) return;
  const double ticks = this->localTicks(ms - this->glidedMs);
  this->glidedMs = ms;
  this->shownOffset += base::max(-LOSE * ticks, base::min(GAIN * ticks, *this->offset - this->shownOffset));
  const double shrinks = this->shownDelay > this->windowTicks * LONGEST_DELAY ? DELAY_RETURNS : DELAY_SHRINKS;
  this->shownDelay += base::max(-shrinks * ticks, base::min(DELAY_GROWS * ticks, this->wantedDelay - this->shownDelay));
}

/** No view has said it yet: the server's tick `tick` falls on `atMs` (the end of the start's countdown). */
void Timeline::anchor(double tick, double atMs) {
  this->offset = tick - this->localTicks(atMs);
  // What came before the clock ran says nothing about the line.
  this->samples.setLength(0);
  this->samples.push(*this->offset);
  this->lateness.setLength(0);
  this->jump();
}

base::Opt<base::Ref<sim::PlayerView>> Timeline::latest() {
  return this->views.get(this->views.length() - 1);
}

/** Estimated server tick right now (fractional); 0 before the clock runs. */
double Timeline::now(double ms) {
  this->glide(ms);
  return this->offset == base::none ? 0 : base::max(0, this->localTicks(ms) + this->shownOffset);
}

double Timeline::delay(double ms) {
  this->glide(ms);
  return this->shownDelay;
}

double Timeline::renderTick(double ms) {
  return this->now(ms) - this->delay(ms);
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
