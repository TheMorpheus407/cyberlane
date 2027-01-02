// The match between `start` and its clock: a loading screen, so that all players start in step and the world can be
// built in full. Every human loads the match and says when it is ready; bots are ready
// at once. When all are, a short countdown runs and then the clock starts, the same moment for everybody. A player
// whose loading moves on is waited for however large the download (with a loading screen its size does not
// matter); one that makes no progress for a while, or takes longer than the cap, is not, and joins
// when done, as after a reconnect. The progress is the client's own word: what counts is only more than it ever said
// before, so that nobody holds the others with a bar that goes up and down.
#include "server/loading.h"

namespace cl::server {

base::Ref<LoadingTimes> DEFAULT_LOADING() {
  static thread_local const auto value = base::make<LoadingTimes>({.stallMs = 60000, .capMs = 600000, .countdownMs = 3000});
  return value;
}

/**
 * `humans`: by seat, true for a human. `changed` is called whenever the status changed (to send it), `go` once,
 * when the clock is to start.
 */
LoadingGate::~LoadingGate() {
  live.set(false);
  if (timer) clock->clearTimeout(timer);
}

LoadingGate::LoadingGate(base::Array<bool> humans, base::Ref<LoadingTimes> times, base::Ref<MatchClock> clock, base::Fn<void()> changed,
                         base::Fn<void()> go) {
  this->times = times;
  this->clock = clock;
  this->changed = changed;
  this->go = go;
  this->progress = humans.map([](bool h) { return h ? 0.0 : 1.0; });
  this->ready = humans.map([](bool h) { return !h; });
  this->awaited = humans.slice();
  this->startedAt = clock->now();
  this->movedAt = humans.map([this](bool) { return this->startedAt; });
  this->movedTo = humans.map([](bool) { return 0.0; });
  this->reloaded = humans.map([](bool) { return false; });
  this->schedule();
}

bool LoadingGate::running() {
  return this->phase == protocol::MatchLoadingPhase::running;
}

base::Ref<protocol::MatchLoading> LoadingGate::status() {
  const double now = this->clock->now();
  const double until = this->phase == protocol::MatchLoadingPhase::loading     ? this->latestStart()
                       : this->phase == protocol::MatchLoadingPhase::countdown ? this->endsAt
                                                                               : now;
  return base::make<protocol::MatchLoading>(
      {.phase = this->phase, .ms = base::max(0, base::round(until - now)), .progress = this->progress.slice(), .ready = this->ready.slice()});
}

/** A player's own report of how far it has loaded; more than ever before keeps the match waiting for it. */
void LoadingGate::report(double seat, double progress) {
  const double p = base::round(base::min(1, base::max(0, progress)) * 100) / 100;
  // Loading never goes backwards.
  if (this->ready[seat] || p <= this->progress[seat]) return;
  // Both are whole percents; a step of 5 % is not lost to 0.15 - 0.1.
  if (p > this->movedTo[seat] && base::round((p - this->movedTo[seat]) * 100) >= base::round(this->times->step * 100)) {
    this->movedAt.set(seat, this->clock->now());
    this->movedTo.set(seat, p);
  }
  this->progress.set(seat, p);
  if (this->phase == protocol::MatchLoadingPhase::loading) this->schedule();
  this->changed();
}

void LoadingGate::markReady(double seat) {
  if (this->ready[seat]) return;
  this->ready.set(seat, true);
  this->progress.set(seat, 1);
  this->awaited.set(seat, false);
  this->changed();
  this->checkAll();
}

/**
 * The player reconnected while the others still load: its new page loads again and is waited for, once. Later
 * reconnects start no new wait: a client that reconnects all the time would hold everybody.
 */
void LoadingGate::reload(double seat) {
  if (this->phase != protocol::MatchLoadingPhase::loading) return;
  this->ready.set(seat, false);
  this->progress.set(seat, 0);
  if (!this->reloaded[seat]) {
    this->reloaded.set(seat, true);
    this->movedAt.set(seat, this->clock->now());
    this->movedTo.set(seat, 0);
  }
  // Ready before, or not waited for any more: what is left of the last wait decides.
  this->awaited.set(seat, this->deadline(seat) > this->clock->now());
  this->schedule();
  this->changed();
  this->checkAll();
}

/** The player left the room: nobody waits for it any more. */
void LoadingGate::drop(double seat) {
  this->awaited.set(seat, false);
  this->checkAll();
}

/** The moment the gate stops waiting for a seat that is still loading. */
double LoadingGate::deadline(double seat) {
  return base::min(this->movedAt[seat] + this->times->stallMs, this->startedAt + this->times->capMs);
}

/** When the match starts at the latest: once the last seat still awaited is no longer waited for. */
double LoadingGate::latestStart() {
  double latest = this->clock->now();
  for (double seat = 0; seat < this->awaited.length(); seat++)
    if (this->awaited[seat]) latest = base::max(latest, this->deadline(seat));
  return latest;
}

/** The timer for the next seat whose wait runs out. */
void LoadingGate::schedule() {
  this->stop();
  double next = base::Infinity;
  for (double seat = 0; seat < this->awaited.length(); seat++)
    if (this->awaited[seat]) next = base::min(next, this->deadline(seat));
  if (next == base::Infinity) return;
  this->timer = this->clock->setTimeout(
      [this, live = this->live] {
        if (live.get()) this->expire();
      },
      base::max(0, next - this->clock->now()));
}

void LoadingGate::expire() {
  this->timer = nullptr;
  const double now = this->clock->now();
  for (double seat = 0; seat < this->awaited.length(); seat++)
    if (this->awaited[seat] && this->deadline(seat) <= now) this->awaited.set(seat, false);
  if (this->awaited.includes(true))
    this->schedule();
  else
    this->countdown();
}

void LoadingGate::stop() {
  if (this->timer != nullptr) this->clock->clearTimeout(this->timer);
  this->timer = nullptr;
}

void LoadingGate::checkAll() {
  if (this->phase == protocol::MatchLoadingPhase::loading && !this->awaited.includes(true)) this->countdown();
}

void LoadingGate::countdown() {
  if (this->phase != protocol::MatchLoadingPhase::loading) return;
  this->stop();
  if (this->times->countdownMs <= 0) {
    this->start();
    return;
  }
  this->phase = protocol::MatchLoadingPhase::countdown;
  this->endsAt = this->clock->now() + this->times->countdownMs;
  this->timer = this->clock->setTimeout(
      [this, live = this->live] {
        if (live.get()) this->start();
      },
      this->times->countdownMs);
  this->changed();
}

void LoadingGate::start() {
  this->timer = nullptr;
  this->phase = protocol::MatchLoadingPhase::running;
  this->go();
  this->changed();
}

}  // namespace cl::server
