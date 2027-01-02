// What a seat's input looks like in a match whose automation level leaves the orders to the hand (hands.h).
#include "server/hands.h"

namespace cl::server {

/**
 * A fast player presses four to six times a second for moments, and no one eight times a second for a whole minute.
 */
constexpr double PACE_ORDERS = 480;
constexpr double PACE_MS = 60000;
/**
 * A hand does not know when the server sends: its orders are spread over the window, a quarter of them in any quarter.
 * A script answers each view as soon as it has it. Of 200 orders by hand, 190 in one quarter will never happen, if the
 * moment they come at is the hand's own (AFTER_CAST).
 */
constexpr double TIMED_ORDERS = 200;
constexpr double TIMED_SHARE = 0.95;
/**
 * The game holds an attack or a cast while an own cast still waits for the end of its window, and sends it in the first
 * frame after that (client/game/actionGate.h). Such an order comes at the same moment after a view whoever gave it: after
 * the first view since the cast or, over a long line, after the second. Only from the third on these two count again.
 * Stop, attack-move and cancel are never held, so they always count: their moment is the hand's own. Only a few the game
 * sends by itself: a stop before a queued cast, and a stop or an attack-move after a script's attack.
 */
constexpr double AFTER_CAST = 3;
/** Parts of a window; a quarter is three of them in a row, wherever they begin. */
constexpr double PARTS = 12;

HandWatch::HandWatch(double windowMs) : windowMs(windowMs) {}

void HandWatch::seen(double now) {
  seenAt = now;
  sinceCast++;
}

std::string HandWatch::ordered(const sim::Command& cmd, double now) {
  if (told || seenAt < 0) return "";
  if (!(cmd.is<sim::CommandAttack>() || cmd.is<sim::CommandAttackMove>() || cmd.is<sim::CommandStop>() || cmd.is<sim::CommandCast>() ||
        cmd.is<sim::CommandCancel>()))
    return "";
  at.push(now);
  if (at.length() > PACE_ORDERS) at.shift();
  const bool mayBeHeld = cmd.is<sim::CommandAttack>() || cmd.is<sim::CommandCast>();
  const bool ownMoment = !mayBeHeld || sinceCast >= AFTER_CAST;
  if (cmd.is<sim::CommandCast>()) sinceCast = 0;
  if (ownMoment) {
    part.push(base::min(PARTS - 1, base::floor((base::max(0, now - seenAt) / windowMs) * PARTS)));
    if (part.length() > TIMED_ORDERS) part.shift();
  }
  if (at.length() == PACE_ORDERS && now - at[0] <= PACE_MS) {
    told = true;
    return base::cat(PACE_ORDERS, " orders in ", base::max(1, base::round((now - at[0]) / 1000)), " s");
  }
  const double timed = inOneQuarter();
  if (timed < TIMED_ORDERS * TIMED_SHARE) return "";
  told = true;
  return base::cat(timed, " of the last ", TIMED_ORDERS, " orders came in the same quarter of the time between two views");
}

/**
 * Of the latest TIMED_ORDERS orders that came at a moment of their own, how many fell into the quarter of the window with
 * the most; 0 if there are fewer.
 */
double HandWatch::inOneQuarter() {
  if (part.length() < TIMED_ORDERS) return 0;
  const auto counts = base::Array<double>::filled(PARTS, 0);
  for (double i = 0; i < part.length(); i++) counts.set(part[i], counts[part[i]] + 1);
  double most = 0;
  for (double i = 0; i < PARTS; i++) most = base::max(most, counts[i] + counts[base::mod(i + 1, PARTS)] + counts[base::mod(i + 2, PARTS)]);
  return most;
}

}  // namespace cl::server
