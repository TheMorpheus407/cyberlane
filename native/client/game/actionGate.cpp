// The core takes one action per player and window (attack, cast or cancel), the latest one; earlier actions of the
// same window are dropped without a word (packages/sim/src/systems/commands.ts). A cast followed by a quick right
// click on an enemy, or two quick casts, would lose the cast. The gate keeps the player's actions apart on the wire:
// while an own cast still waits for its window boundary (not acknowledged yet, or acknowledged for a boundary the
// server clock has not reached), a further action is held by the game and sent once the boundary has passed. The
// acknowledgements say which window each action went into; an action that a later one replaced in the same window
// is reported, so that the game can take back its prediction or send it again.
//
// Pure, so that it runs in Node tests.

#include "client/game/actionGate.h"

namespace cl::client {

/** An acknowledgement that has not come after this many ticks no longer holds anything back. */
constexpr double ACK_TIMEOUT_TICKS = 30;

ActionGate::ActionGate(double windowTicks) : windowTicks{windowTicks} {}

/** True while an own cast waits for its window boundary: a further action now would replace it. */
bool ActionGate::castOpen(double est) {
  for (const auto& s : sent) {
    if (s->kind != ActionKind::cast) continue;
    if (s->applies == base::none ? est - s->sentAt < ACK_TIMEOUT_TICKS : est < *s->applies) return true;
  }
  return false;
}

/** An action command went out. */
void ActionGate::note(double n, ActionKind kind, double est) {
  sent.push(base::make<SentAction>({.n = n, .kind = kind, .sentAt = est, .window = base::none, .applies = base::none}));
  if (sent.length() > 32) sent.shift();
}

/**
 * The acknowledgement of command `n` (any command; only actions are tracked) for window `window`. Returns the
 * actions acknowledged earlier for the same window: the core drops them for this one.
 */
base::Array<base::Ref<AckResult>> ActionGate::ack(double n, double window) {
  const auto s = sent.find([&](base::Ref<SentAction> x) { return x->n == n; });
  if (!s) return {};
  (*s)->window = window;
  (*s)->applies = (window + 1) * windowTicks;
  const base::Array<base::Ref<AckResult>> dropped{};
  for (double i = sent.length() - 1; i >= 0; i--) {
    const auto o = sent[i];
    if (o == *s || o->window == base::none || *o->window != window) continue;
    dropped.push(base::make<AckResult>({.n = o->n, .kind = o->kind}));
    sent.splice(i, 1);
  }
  return dropped;
}

/** The command was refused before it reached the core: it holds nothing back. */
void ActionGate::forget(double n) {
  const double i = sent.findIndex([&](base::Ref<SentAction> x) { return x->n == n; });
  if (i >= 0) sent.splice(i, 1);
}

/** Drops what is long applied. */
void ActionGate::prune(double est) {
  for (double i = sent.length() - 1; i >= 0; i--) {
    const auto s = sent[i];
    if ((s->applies != base::none && *s->applies < est - 2 * windowTicks) || (s->applies == base::none && est - s->sentAt > ACK_TIMEOUT_TICKS * 4))
      sent.splice(i, 1);
  }
}

}  // namespace cl::client
