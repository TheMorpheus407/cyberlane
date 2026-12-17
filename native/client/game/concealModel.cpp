// Whether the own figure is shown as hidden from the enemy, and what the interface says about it. The core tells
// it in every view (`self.hidden`, spec v3 section 7, concealment), a window and a round trip after the fact. An
// own attack or cast is known here in the frame it is given: from then the figure shows as seen for the time the
// core keeps it visible, so that the display flips with the act and not a quarter second later. Pure.

#include "client/game/concealModel.h"

namespace cl::client {

/** An own attack left, or an own cast went out, at estimated server tick `est` (a cast adds its wind-up). */
void ConcealDisplay::acted(double est, double revealTicks, double windupTicks) {
  exposedUntil = base::max(exposedUntil, est + windupTicks + revealTicks);
}

/** The own figure after death or a new match: nothing of the last act holds. */
void ConcealDisplay::reset() {
  exposedUntil = -base::Infinity;
}

/** What the own figure shows at estimated server tick `est`, given the latest view's flag. */
bool ConcealDisplay::hidden(bool serverHidden, double est) {
  return serverHidden && est > exposedUntil;
}

/** The line under the own Operative's meters: offline first, then hidden, then cover that does not hide it. */
std::string concealStatus(bool alive, bool hidden, bool inCover) {
  if (!alive) return "";
  if (hidden) return "Hidden";
  return inCover ? "Revealed" : "";
}

/**
 * Moves a shown amount (0: in plain sight, 1: fully concealed) towards its target by at most `rate` per second, so
 * that the look fades within about an eighth of a second instead of popping, and never overshoots.
 */
double approach(double current, double target, double seconds, double rate) {
  const double step = base::max(0, seconds) * rate;
  return current < target ? base::min(target, current + step) : base::max(target, current - step);
}

}  // namespace cl::client
