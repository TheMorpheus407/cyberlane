// A match clock the test moves itself (the server's MatchClock seam). Nothing happens unless the test advances it,
// so a test checks what the tick loop does at a given time, independent of how busy the machine is.
#pragma once

#include "base/base.h"
#include "net/loop.h"
#include "server/match.h"

namespace cl::server {

class ManualClock : public MatchClock {
 private:
  struct Timer;
  double t = 0;
  double seq = 0;
  base::Array<base::Ref<Timer>> timers;

 public:
  double now() override;
  base::Ref<net::Timer> setTimeout(base::Fn<void()> fn, double ms) override;
  void clearTimeout(base::Ref<net::Timer> handle) override;

  /** Timers waiting to fire. */
  double pending();

 private:
  base::Null<base::Ref<Timer>> next(double limit);

 public:
  /**
   * A punctual event loop: the clock moves `ms` forward, and every timer that falls due on the way runs at its own
   * time, in order (also the ones those timers set).
   */
  void advance(double ms);

  /**
   * A stalled process: the clock jumps `ms` forward without anything running in between; then every overdue
   * timer runs at the new time, and so does every timer they set that is due by then.
   */
  void stall(double ms);
};

}  // namespace cl::server
