// What a seat's input looks like in a match whose automation level leaves the orders to the hand. The server cannot tell
// a hand from a script and does not try to: whoever wants to hide a script can. It only notes, for whoever runs the
// server, input that no hand produces over that long: a pace nobody keeps up, or orders that all follow the views.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/systems/commands.h"

namespace cl::server {

class HandWatch {
 public:
  /** `windowMs`: from one view to the next on the match clock. */
  explicit HandWatch(double windowMs);
  /** A view went out to the player. */
  void seen(double now);
  /**
   * An order of the player was accepted. Returns what is odd about its input, the first time something is; else an
   * empty text. Counted are orders that take one press each (attack, attack-move, stop, cast, cancel): a held mouse
   * button sends moves on its own, and the shop asks for prices.
   */
  std::string ordered(const sim::Command& cmd, double now);

 private:
  double windowMs;
  double seenAt = -1;
  bool told = false;
  /** Views since the seat's last cast; before the first one there was none to wait for. */
  double sinceCast = base::Infinity;
  /** When the latest orders came, the oldest first. */
  base::Array<double> at;
  /** In which part of the window after a view they came, without those the game itself may have held (AFTER_CAST). */
  base::Array<double> part;

  double inOneQuarter();
};

}  // namespace cl::server
