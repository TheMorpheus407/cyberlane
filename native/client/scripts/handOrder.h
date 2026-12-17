// The hand's standing order next to a script that attacks. Pure.
//
// An Operative has one standing order. When the player walks somewhere and an assist script takes a last hit on
// the way, the script's attack replaces the walk in the rules core, and the Operative would stand at the Drone
// until the player clicks again: hand and script would fight over the figure. So the client remembers what the
// hand last ordered and gives that order again as soon as the script's shot has left (the attack event of the own
// Operative in a view), the target is gone, or 0.7 s have passed. The result is the stutter step of an orbwalker:
// walk, shoot, walk on, with the walk always the player's.
//
// At the level "No movement" a script must never move the Operative. An attack order that stays in force makes
// the core chase a target that walks away, so there the client ends the script's attack with a stop once its
// shot has left, if the hand has no order of its own to go back to.
//
// The order given again is the hand's own earlier command, sent by the client without a new input; it does not
// count as a new manual command (it gives the hand no fresh second of priority).
#pragma once

#include "base/base.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::client {

CL_ENUM(StandingOrderTag, move, attackMove, attack);

struct StandingOrderMove {
  StandingOrderTag type = StandingOrderTag::move;
  double x;
  double y;
};
CL_FIELDS(StandingOrderMove, type, x, y);
CL_TAG(StandingOrderMove, type);

struct StandingOrderAttackMove {
  StandingOrderTag type = StandingOrderTag::attackMove;
  double x;
  double y;
  base::Opt<double> target = base::none;
};
CL_FIELDS(StandingOrderAttackMove, type, x, y, target);
CL_TAG(StandingOrderAttackMove, type);

struct StandingOrderAttack {
  StandingOrderTag type = StandingOrderTag::attack;
  double target;
  base::Opt<bool> allowOwn = base::none;
  base::Opt<bool> keep = base::none;
};
CL_FIELDS(StandingOrderAttack, type, target, allowOwn, keep);
CL_TAG(StandingOrderAttack, type);

using StandingOrder = base::Union<StandingOrderMove, StandingOrderAttackMove, StandingOrderAttack>;

struct HandOrderPending {
  double target;
  double sinceTick;
};
CL_FIELDS(HandOrderPending, target, sinceTick);

class HandOrder {
 private:
  base::Null<StandingOrder> order = base::none;
  base::Null<base::Ref<HandOrderPending>> pending = base::none;
  const double waitTicks;
  const bool holdPosition;

 public:
  /** `holdPosition`: the package's level is "No movement" (the script's attack is ended with a stop when the hand has no order). */
  HandOrder(double tickRate, bool holdPosition);

  /** The hand's order in force, or null. */
  base::Null<StandingOrder> standing();

  /** True while a script's attack waits for its shot. */
  bool waiting();

  /** The hand gave a command. Casts and purchases leave the standing order as it is. */
  void hand(sim::Command command);

  /**
   * The hand cast a gap closer (a dash, leap or blink): the core ends every order given before it, and nothing
   * the hand ordered earlier may be given again after a script's next shot.
   */
  void escaped();

  /**
   * The player pressed a key of the script: what the script does next is what the player asked for, so the hand's
   * earlier order is not given again after the script's next shot.
   */
  void handOver();

  /** A command of the script went out. */
  void script(sim::Command command, double tick);

  /**
   * Called with every view. Returns the command to send now, or null: the hand's order given again after the
   * script's shot, or a stop that ends the script's attack at "No movement".
   */
  base::Null<sim::Command> onView(base::Ref<sim::PlayerView> view);

 private:
  /**
   * The view shows the script's attack order in force, the attack ready and the target in reach: the core fires
   * within the window that is open now, so an order sent now (it takes effect when this window ends) comes after
   * the shot. That saves the window it takes to see the attack event, which is what a script that walks by
   * itself does too ("send the move in the very next window", docs/scripting/tutorial.md).
   */
  bool aboutToFire(base::Ref<sim::PlayerView> view, base::Ref<HandOrderPending> p);
};

}  // namespace cl::client
