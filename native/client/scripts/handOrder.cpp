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
#include "client/scripts/handOrder.h"
#include "base/inexact.h"
#include "sim/systems/events.h"

namespace cl::client {

/** Distance to the destination below which a walk counts as done. */
constexpr double ARRIVED = 0.6;

/** `holdPosition`: the package's level is "No movement" (the script's attack is ended with a stop when the hand has no order). */
HandOrder::HandOrder(double tickRate, bool holdPosition) : waitTicks(base::round(0.7 * tickRate)), holdPosition(holdPosition) {}

/** The hand's order in force, or null. */
base::Null<StandingOrder> HandOrder::standing() {
  return this->order;
}

/** True while a script's attack waits for its shot. */
bool HandOrder::waiting() {
  return this->pending != base::none;
}

/** The hand gave a command. Casts and purchases leave the standing order as it is. */
void HandOrder::hand(sim::Command command) {
  if (const auto move = command.tryAs<sim::CommandMove>()) {
    this->order = base::make<StandingOrderMove>({.x = move->x, .y = move->y});
  } else if (const auto attackMove = command.tryAs<sim::CommandAttackMove>()) {
    this->order = attackMove->target.has()
                      ? base::make<StandingOrderAttackMove>({.x = attackMove->x, .y = attackMove->y, .target = attackMove->target})
                      : base::make<StandingOrderAttackMove>({.x = attackMove->x, .y = attackMove->y});
  } else if (const auto attack = command.tryAs<sim::CommandAttack>()) {
    this->order = base::make<StandingOrderAttack>({.target = attack->target, .allowOwn = attack->allowOwn, .keep = attack->keep});
  } else if (command.is<sim::CommandStop>()) {
    this->order = base::none;
  } else
    return;
  // The hand has the Operative again: nothing of the script's is waited for.
  this->pending = base::none;
}

/**
 * The hand cast a gap closer (a dash, leap or blink): the core ends every order given before it, and nothing
 * the hand ordered earlier may be given again after a script's next shot.
 */
void HandOrder::escaped() {
  this->order = base::none;
}

/**
 * The player pressed a key of the script: what the script does next is what the player asked for, so the hand's
 * earlier order is not given again after the script's next shot.
 */
void HandOrder::handOver() {
  this->order = base::none;
  this->pending = base::none;
}

/** A command of the script went out. */
void HandOrder::script(sim::Command command, double tick) {
  if (const auto attack = command.tryAs<sim::CommandAttack>()) {
    // An order repeated for the same target (scripts send it until the shot leaves) keeps its first tick.
    if (!this->pending || this->pending->target != attack->target)
      this->pending = base::make<HandOrderPending>({.target = attack->target, .sinceTick = tick});
  } else if (command.is<sim::CommandMove>() || command.is<sim::CommandStop>() || command.is<sim::CommandAttackMove>()) {
    // The script steers (level "Fully scripted"): the hand's order is over, and nothing is given again.
    this->order = base::none;
    this->pending = base::none;
  }
}

/**
 * Called with every view. Returns the command to send now, or null: the hand's order given again after the
 * script's shot, or a stop that ends the script's attack at "No movement".
 */
base::Null<sim::Command> HandOrder::onView(base::Ref<sim::PlayerView> view) {
  const auto self = view->self;
  if (!self->alive) {
    this->order = base::none;
    this->pending = base::none;
    return base::none;
  }
  const auto seen = [&](double id) {
    return view->entities.some([&](base::Ref<sim::EntityView> e) { return e->id == id; }) ||
           view->structures.some([&](base::Ref<sim::StructureView> s) { return s->id == id && s->status == sim::StructureViewStatus::up; });
  };
  // The hand's order ends by itself: arrived, or its target is gone.
  const auto o = this->order;
  if (o) {
    if (const auto attack = o->tryAs<StandingOrderAttack>(); attack && !seen(attack->target))
      this->order = base::none;
    else if (!o->is<StandingOrderAttack>() && this->pending == base::none) {
      const base::Union<StandingOrderMove, StandingOrderAttackMove> walk =
          o->is<StandingOrderMove>() ? base::Union<StandingOrderMove, StandingOrderAttackMove>(o->as<StandingOrderMove>())
                                     : o->as<StandingOrderAttackMove>();
      if (base::inexact::hypot(CL_GET(walk, x) - self->x, CL_GET(walk, y) - self->y) < ARRIVED) this->order = base::none;
    }
  }
  const auto p = this->pending;
  if (!p) return base::none;
  const bool fired = view->events.some([&](sim::ViewEvent e) {
    const auto attack = e.tryAs<sim::ViewEventAttack>();
    return attack && attack->attacker == self->id && attack->target == p->target;
  });
  if (!fired && !this->aboutToFire(view, *p) && seen(p->target) && view->tick - p->sinceTick < this->waitTicks) return base::none;
  this->pending = base::none;
  const auto back = this->order;
  if (back) {
    if (const auto move = back->tryAs<StandingOrderMove>(); move && base::inexact::hypot(move->x - self->x, move->y - self->y) < ARRIVED) {
      this->order = base::none;
      return this->holdPosition ? base::Null<sim::Command>(base::make<sim::CommandStop>({})) : base::none;
    }
    if (const auto move = back->tryAs<StandingOrderMove>()) return base::make<sim::CommandMove>({.x = move->x, .y = move->y});
    if (const auto attackMove = back->tryAs<StandingOrderAttackMove>()) {
      return base::make<sim::CommandAttackMove>({.x = attackMove->x, .y = attackMove->y, .target = attackMove->target});
    }
    const auto attack = back->as<StandingOrderAttack>();
    return base::make<sim::CommandAttack>({.target = attack->target, .allowOwn = attack->allowOwn, .keep = attack->keep});
  }
  return this->holdPosition ? base::Null<sim::Command>(base::make<sim::CommandStop>({})) : base::none;
}

/**
 * The view shows the script's attack order in force, the attack ready and the target in reach: the core fires
 * within the window that is open now, so an order sent now (it takes effect when this window ends) comes after
 * the shot. That saves the window it takes to see the attack event, which is what a script that walks by
 * itself does too ("send the move in the very next window", docs/scripting/tutorial.md).
 */
bool HandOrder::aboutToFire(base::Ref<sim::PlayerView> view, base::Ref<HandOrderPending> p) {
  const auto self = view->self;
  if (view->tick <= p->sinceTick || self->order != sim::SelfViewOrder::attack || self->targetId != p->target || self->attackReadyIn > 1) return false;
  const auto entity = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == p->target; });
  const base::Opt<base::Union<sim::EntityView, sim::StructureView>> t = [&]() -> base::Opt<base::Union<sim::EntityView, sim::StructureView>> {
    if (entity) return *entity;
    const auto structure = view->structures.find([&](base::Ref<sim::StructureView> s) { return s->id == p->target; });
    if (structure) return *structure;
    return base::none;
  }();
  return t != base::none && base::inexact::hypot(CL_GET(*t, x) - self->x, CL_GET(*t, y) - self->y) - CL_GET(*t, radius) <= self->attackRange;
}

}  // namespace cl::client
