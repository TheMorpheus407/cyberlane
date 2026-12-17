// The core takes one action per player and window (attack, cast or cancel), the latest one; earlier actions of the
// same window are dropped without a word (packages/sim/src/systems/commands.ts). A cast followed by a quick right
// click on an enemy, or two quick casts, would lose the cast. The gate keeps the player's actions apart on the wire:
// while an own cast still waits for its window boundary (not acknowledged yet, or acknowledged for a boundary the
// server clock has not reached), a further action is held by the game and sent once the boundary has passed. The
// acknowledgements say which window each action went into; an action that a later one replaced in the same window
// is reported, so that the game can take back its prediction or send it again.
//
// Pure, so that it runs in Node tests.

#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM(ActionKind, cast, attack);

struct SentAction {
  double n;
  ActionKind kind;
  /** Estimated server tick when it was sent. */
  double sentAt;
  base::Null<double> window;
  /** Tick at which the core applies it, from the acknowledgement. */
  base::Null<double> applies;
};
CL_FIELDS(SentAction, n, kind, sentAt, window, applies);

struct AckResult {
  double n;
  ActionKind kind;
};
CL_FIELDS(AckResult, n, kind);

class ActionGate {
 private:
  const double windowTicks;
  const base::Array<base::Ref<SentAction>> sent{};

 public:
  explicit ActionGate(double windowTicks);

  /** True while an own cast waits for its window boundary: a further action now would replace it. */
  bool castOpen(double est);

  /** An action command went out. */
  void note(double n, ActionKind kind, double est);

  /**
   * The acknowledgement of command `n` (any command; only actions are tracked) for window `window`. Returns the
   * actions acknowledged earlier for the same window: the core drops them for this one.
   */
  base::Array<base::Ref<AckResult>> ack(double n, double window);

  /** The command was refused before it reached the core: it holds nothing back. */
  void forget(double n);

  /** Drops what is long applied. */
  void prune(double est);
};

}  // namespace cl::client
