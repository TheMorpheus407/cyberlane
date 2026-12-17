// The match between `start` and its clock: a loading screen, so that all players start in step and the world can be
// built in full. Every human loads the match and says when it is ready; bots are ready
// at once. When all are, a short countdown runs and then the clock starts, the same moment for everybody. A player
// whose loading moves on is waited for however large the download (with a loading screen its size does not
// matter); one that makes no progress for a while, or takes longer than the cap, is not, and joins
// when done, as after a reconnect.
#pragma once

#include "base/base.h"
#include "net/loop.h"
#include "protocol/messages.h"
#include "server/match.h"

namespace cl::server {

struct LoadingTimes {
  /** How long the match waits for a player whose loading makes no progress before it starts without it. */
  double stallMs;
  /** The longest the match waits for anybody, progress or not (a client could report a crawl for ever). */
  double capMs;
  /** From "everybody is in" to the clock, in match time (a faster match clock shortens it). */
  double countdownMs;
};
CL_FIELDS(LoadingTimes, stallMs, capMs, countdownMs);

/**
 * Why these values: a client reports every percent it loads, and at the quality Meshy delivers a
 * percent is a few megabytes, so a minute without one means a client that hangs, not a slow line; ten minutes bound
 * the wait even for a large map on a slow line; three seconds of countdown are read at a glance and short enough not
 * to feel like more waiting.
 */
base::Ref<LoadingTimes> DEFAULT_LOADING();

class LoadingGate {
 private:
  // Set while the gate exists: a timer that fires after the gate is gone does nothing (a timer's function cannot
  // hold the gate itself, the first timer is set inside the constructor).
  base::Cell<bool> live = base::Cell<bool>(true);
  protocol::MatchLoadingPhase phase = protocol::MatchLoadingPhase::loading;
  base::Array<double> progress;
  base::Array<bool> ready;
  /** Seats the gate still waits for: humans that have not said ready, stalled or left. */
  base::Array<bool> awaited;
  /** When each seat's loading last moved on (match clock). */
  base::Array<double> movedAt;
  double startedAt;
  /** The end of the countdown. */
  double endsAt = 0;
  base::Ref<net::Timer> timer = nullptr;
  base::Ref<LoadingTimes> times;
  base::Ref<MatchClock> clock;
  base::Fn<void()> changed;
  base::Fn<void()> go;

 public:
  /**
   * `humans`: by seat, true for a human. `changed` is called whenever the status changed (to send it), `go` once,
   * when the clock is to start.
   */
  LoadingGate(base::Array<bool> humans, base::Ref<LoadingTimes> times, base::Ref<MatchClock> clock, base::Fn<void()> changed, base::Fn<void()> go);
  ~LoadingGate();
  bool running();
  base::Ref<protocol::MatchLoading> status();
  /** A player's own report of how far it has loaded; more than before keeps the match waiting for it. */
  void report(double seat, double progress);
  void markReady(double seat);
  /** The player reconnected while the others still load: its new page loads again and is waited for. */
  void reload(double seat);
  /** The player left the room: nobody waits for it any more. */
  void drop(double seat);

 private:
  /** The moment the gate stops waiting for a seat that is still loading. */
  double deadline(double seat);
  /** When the match starts at the latest: once the last seat still awaited is no longer waited for. */
  double latestStart();
  /** The timer for the next seat whose wait runs out. */
  void schedule();
  void expire();

 public:
  void stop();

 private:
  void checkAll();
  void countdown();
  void start();
};

}  // namespace cl::server
