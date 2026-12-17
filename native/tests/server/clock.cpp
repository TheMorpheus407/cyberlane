// A match clock the test moves itself (the server's MatchClock seam). Nothing happens unless the test advances it,
// so a test checks what the tick loop does at a given time, independent of how busy the machine is.
#include "tests/server/clock.h"

namespace cl::server {

namespace {

struct ManualTimerHandle : net::Timer {
  bool waiting = true;
  void unref() override {}
  void ref() override {}
  bool active() override { return waiting; }
};

}  // namespace

struct ManualClock::Timer : ManualTimerHandle {
  double at;
  double seq;
  base::Fn<void()> fn;
};

/** Timers that fire in one call more than this are a loop that never catches up: an error, not a hang. */
constexpr double RUNAWAY = 1'000'000;

double ManualClock::now() {
  return this->t;
}

base::Ref<net::Timer> ManualClock::setTimeout(base::Fn<void()> fn, double ms) {
  const auto timer = base::create<Timer>();
  timer->at = this->t + base::max(0, ms);
  timer->seq = this->seq++;
  timer->fn = fn;
  this->timers.push(timer);
  return timer;
}

void ManualClock::clearTimeout(base::Ref<net::Timer> handle) {
  this->timers = this->timers.filter([&](base::Ref<Timer> t) {
    if (t == handle) t->waiting = false;
    return t != handle;
  });
}

/** Timers waiting to fire. */
double ManualClock::pending() {
  return this->timers.length();
}

base::Null<base::Ref<ManualClock::Timer>> ManualClock::next(double limit) {
  base::Null<base::Ref<Timer>> best = base::none;
  for (const auto& t : this->timers)
    if (t->at <= limit && (best == base::none || t->at < best->at || (t->at == best->at && t->seq < best->seq))) best = t;
  return best;
}

/**
 * A punctual event loop: the clock moves `ms` forward, and every timer that falls due on the way runs at its own
 * time, in order (also the ones those timers set).
 */
void ManualClock::advance(double ms) {
  const double end = this->t + ms;
  for (double fired = 0;; fired++) {
    if (fired > RUNAWAY) throw base::Error("ManualClock: timers keep falling due without the clock moving");
    const auto timer = this->next(end);
    if (!timer) break;
    this->timers = this->timers.filter([&](base::Ref<Timer> t) { return t != *timer; });
    timer->waiting = false;
    this->t = base::max(this->t, timer->at);
    timer->fn();
  }
  this->t = end;
}

/**
 * A stalled process: the clock jumps `ms` forward without anything running in between; then every overdue
 * timer runs at the new time, and so does every timer they set that is due by then.
 */
void ManualClock::stall(double ms) {
  this->t += ms;
  for (double fired = 0;; fired++) {
    if (fired > RUNAWAY) throw base::Error("ManualClock: timers keep falling due without the clock moving");
    const auto timer = this->next(this->t);
    if (!timer) break;
    this->timers = this->timers.filter([&](base::Ref<Timer> t) { return t != *timer; });
    timer->waiting = false;
    timer->fn();
  }
}

}  // namespace cl::server
