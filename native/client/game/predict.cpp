// Prediction of the own Operative. A command moves the predicted body at once; the server applies the same
// command at the next window boundary. So the server's body follows the predicted one with a lead of
// (tick the command takes effect - tick it was issued), which the acknowledgement tells exactly. Each view is
// compared with the predicted position one lead earlier; a real difference (a push, a refused command, a
// different route) is applied to the prediction at once and faded out on screen within about 100 ms.
#include "client/game/predict.h"

#include "base/inexact.h"
#include "client/game/vfxAttackFlight.h"
#include "sim/systems/swing.h"

namespace cl::client {

/** Copied from the core (systems/orders.ts) so the predicted chase plans when the server's does. */
constexpr double CHASE_REPLAN = 6;
constexpr double CHASE_TOLERANCE = 0.75;
/** Differences below this are rounding and are left alone. */
constexpr double DEAD_ZONE = 0.04;
/** Above this a correction is shown as a jump (respawn, a long refused move). */
constexpr double SNAP_DISTANCE = 4;
constexpr double SMOOTH_HALF_LIFE_MS = 60;
constexpr double HISTORY_TICKS = 150;

// A view precedes its tick. The core tests for a new swing after movement in that tick.
static double movementTicks(double now, double tick) {
  return base::max(0, base::floor(now) + 1 - tick);
}

base::Ref<TargetInfo> Predictor::targetInfo(base::Ref<sim::EntityView> e, base::Ref<sim::PlayerView> view, double now, double tickRate,
                                            base::Ref<AttackFlights> flights) const {
  const auto order = flights->currentOrder();
  const auto self = view->self;
  // A guard standing under a server-selected order has no local command lead.
  // Keep the guard in place until the server leads it out, still allowing drift for the shot.
  if (order < 0 && !self->moving)
    return base::make<TargetInfo>({.x = e->x, .y = e->y, .radius = e->radius, .drift = e->moveSpeed / tickRate * base::max(0, now - view->tick)});
  // Inside the wind-up window we can also test the last completed tick. If the
  // core was already standing in range then, later movement cannot undo that swing.
  const bool windingUp = self->order == sim::SelfViewOrder::attack && self->targetId == e->id && !self->moving && self->attackReadyIn > 0 &&
                         self->attackReadyIn < sim::ATTACK_WINDUP_TICKS;
  // The opening swing cannot start before the command takes effect. Until the
  // acknowledgement gives that tick, allow the target the full confirmation window.
  const auto command = commands.get(commands.length() - 1);
  if (command && command->n == order && command->kind == PendingCommandKind::attack) {
    const auto applies = command->applies.orElse(command->issued + flights->confirmationTicks());
    if (view->tick <= applies) now = applies;
  }
  const double drift = windingUp ? 0 : e->moveSpeed * movementTicks(now, view->tick) / tickRate;
  return base::make<TargetInfo>({.x = e->x, .y = e->y, .radius = e->radius, .drift = drift, .chase = e->moveSpeed > 0});
}

base::Ref<AttackPrediction> Predictor::attackPrediction() {
  const auto from = chaseOrigin.orElse({x, y});
  return base::make<AttackPrediction>(
      {{.x = visualX(), .y = visualY()}, base::str(mode), target, range + base::max(0, radius - 0.5), from.x, from.y});
}

Predictor::Predictor(base::Ref<Nav> nav) : nav{nav} {}

double Predictor::visualX() {
  return this->x + this->offX;
}

double Predictor::visualY() {
  return this->y + this->offY;
}

/** The remaining route, for drawing the path line. */
base::Array<double> Predictor::route() {
  return this->path.slice(this->idx);
}

void Predictor::record(double n, PendingCommandKind kind, double now) {
  this->commands.push(base::make<PendingCommand>({.n = n, .kind = kind, .issued = now, .applies = base::none, .seq = base::none}));
}

/** Returns false if the server will refuse the move (no route), in which case nothing moves. */
bool Predictor::issueMove(double n, double gx, double gy, double now) {
  if (!this->alive) return false;
  this->record(n, PendingCommandKind::move, now);
  const auto bent = this->idx < this->path.length() ? this->nav->retarget(this->path, this->idx, this->x, this->y, gx, gy, this->radius) : base::none;
  if (bent) {
    this->path = *bent;
  } else {
    const auto p = this->nav->path(this->x, this->y, gx, gy, this->radius);
    if (!p) {
      this->halt();
      return false;
    }
    this->path = *p;
    this->idx = 0;
  }
  this->mode = PredictorMode::move;
  this->target = base::none;
  return true;
}

void Predictor::issueAttack(double n, double target, double now) {
  if (!this->alive) return;
  this->record(n, PendingCommandKind::attack, now);
  this->mode = PredictorMode::attack;
  this->target = target;
  this->chaseAt = 0;
  this->chaseX = -1e9;
  this->chaseY = -1e9;
}

/** Turns the drawn Operative towards a point (a cast aims there). */
void Predictor::face(double x, double y) {
  const auto dx = x - this->x;
  const auto dy = y - this->y;
  const auto d = base::sqrt(dx * dx + dy * dy);
  if (d > 1e-3) {
    this->facingX = dx / d;
    this->facingY = dy / d;
  }
}

/** Follows an attack the server's Operative took by itself (attack-move): no command of its own. */
void Predictor::adoptAttack(double target) {
  if (!this->alive) return;
  this->mode = PredictorMode::attack;
  this->target = target;
  this->chaseAt = 0;
  this->chaseX = -1e9;
  this->chaseY = -1e9;
}

/** Walks on to a point the server's Operative walks to by itself (an attack-move after its target fell). */
void Predictor::adoptMove(double gx, double gy) {
  if (!this->alive) return;
  const auto p = this->nav->path(this->x, this->y, gx, gy, this->radius);
  if (!p) return;
  this->path = *p;
  this->idx = 0;
  this->mode = PredictorMode::move;
  this->target = base::none;
}

/**
 * An own gap closer (dash, leap, blink): the core ends every order given before the cast with it (sim
 * programs/move.ts), so the prediction stops chasing and walking in the same frame; the figure stands where the
 * gap closer ends until the player orders something.
 */
void Predictor::endOrder() {
  this->halt();
}

void Predictor::issueStop(double n, double now) {
  if (!this->alive) return;
  this->record(n, PendingCommandKind::stop, now);
  this->halt();
}

/**
 * The server put the Operative somewhere else (Uplink, a blink): the route planned from the old place leads
 * back there, and walking it would pull the drawn figure away from the server's until the next view.
 * An order the server ended with the jump ends here too; one that goes on is planned again from here.
 */
void Predictor::replanAfterJump(bool orderEnded) {
  if (orderEnded || this->mode == PredictorMode::idle) {
    this->halt();
  } else if (this->mode == PredictorMode::attack) {
    this->path = {};
    this->idx = 0;
    this->chaseAt = 0;
    this->chaseX = -1e9;
    this->chaseY = -1e9;
  } else {
    const auto n = this->path.length();
    const auto route = n >= 2 ? this->nav->path(this->x, this->y, this->path[n - 2], this->path[n - 1], this->radius) : base::none;
    if (!route) {
      this->halt();
      return;
    }
    this->path = *route;
    this->idx = 0;
  }
}

void Predictor::halt() {
  this->mode = PredictorMode::idle;
  this->target = base::none;
  this->path = {};
  this->idx = 0;
}

void Predictor::ack(double n, double applies, double seq) {
  const auto c = this->commands.find([&](base::Ref<PendingCommand> x) { return x->n == n; });
  if (c) {
    c->applies = applies;
    c->seq = seq;
  }
}

/** Command `from` is sent again (or for the first time) as `to`: it waits for its acknowledgement again. */
void Predictor::renumber(double from, double to) {
  for (const auto& c : this->commands) {
    if (c->n != from) continue;
    c->n = to;
    c->applies = base::none;
    c->seq = base::none;
  }
}

/** The server refused command `n` before the core saw it: it never takes effect. */
void Predictor::refused(double n) {
  this->commands = this->commands.filter([&](base::Ref<PendingCommand> x) { return x->n != n; });
}

/** The core refused the command with sequence number `seq` when applying it. */
void Predictor::rejected(double seq) {
  const auto c = this->commands.find([&](base::Ref<PendingCommand> x) { return x->seq == seq; });
  if (!c) return;
  // A refused move stops the server's Operative; a refused attack leaves it doing what it did. Either way the
  // prediction stops chasing and lets the next views pull it to where the server is.
  if (c->kind == PendingCommandKind::move || (c->kind == PendingCommandKind::attack && this->mode == PredictorMode::attack)) this->halt();
}

// Only count the part of the predicted movement that was possible since the last view.
Point Predictor::chasePosition(double now) const {
  const double dx = x - viewX;
  const double dy = y - viewY;
  const double distance = base::inexact::hypot(dx, dy);
  const double travel = movingTowards == target ? speed * movementTicks(now, viewTick) : 0;
  const double fraction = distance > travel ? travel / distance : 1;
  return {viewX + dx * fraction, viewY + dy * fraction};
}

/** Advances the prediction to estimated server tick `now`. */
void Predictor::update(double now, double frameMs, base::Fn<base::Null<base::Ref<TargetInfo>>(double handle)> lookup) {
  const auto decay = base::inexact::pow(0.5, frameMs / SMOOTH_HALF_LIFE_MS);
  this->offX *= decay;
  this->offY *= decay;
  if (base::abs(this->offX) < 1e-3) this->offX = 0;
  if (base::abs(this->offY) < 1e-3) this->offY = 0;
  const auto dt = this->lastTick == base::none ? 0 : base::max(0, base::min(10, now - *this->lastTick));
  this->lastTick = now;
  chaseOrigin = base::none;
  if (!this->alive) return;
  if (this->mode == PredictorMode::attack && this->target != base::none) {
    const auto t = lookup(*this->target);
    if (!t) {
      this->halt();
    } else {
      // Share the pre-step position for a moving target. Against a fixed target the
      // predicted step itself can put us in range and launch the attack this frame.
      if (t->chase) chaseOrigin = chasePosition(now);
      const auto from = chaseOrigin.orElse({x, y});
      const auto reach = this->range + base::max(0, this->radius - 0.5) + t->radius;
      const auto dx = t->x - this->x;
      const auto dy = t->y - this->y;
      if (this->swing == this->target || inChaseRange(from.x, from.y, t->x, t->y, t->chase ? t->drift : 0, reach)) {
        this->path = {};
        this->idx = 0;
        const auto d = base::sqrt(dx * dx + dy * dy);
        if (d > 1e-3) {
          this->facingX = dx / d;
          this->facingY = dy / d;
        }
      } else if (this->idx >= this->path.length() || (now >= this->chaseAt && this->movedSince(*t))) {
        this->chaseAt = now + CHASE_REPLAN;
        this->chaseX = t->x;
        this->chaseY = t->y;
        const auto bent =
            this->idx < this->path.length() ? this->nav->retarget(this->path, this->idx, this->x, this->y, t->x, t->y, this->radius) : base::none;
        const auto p = bent.has() ? *bent : this->nav->path(this->x, this->y, t->x, t->y, this->radius);
        if (!p)
          this->halt();
        else {
          this->path = *p;
          if (!bent) this->idx = 0;
        }
      }
    }
  }
  const auto x0 = this->x;
  const auto y0 = this->y;
  // During the own wind-up or channel the order stays, but the Operative does not walk.
  if (now >= this->holdUntil) this->follow(this->speed * base::min(dt, now - base::max(this->holdUntil, now - dt)));
  const auto mx = this->x - x0;
  const auto my = this->y - y0;
  const auto m = base::sqrt(mx * mx + my * my);
  this->moving = m > 1e-5;
  if (this->moving) {
    this->facingX = mx / m;
    this->facingY = my / m;
  }
  if (this->mode == PredictorMode::move && this->idx >= this->path.length()) this->mode = PredictorMode::idle;
  this->history.push(base::make<Sample>({.t = now, .x = this->x, .y = this->y}));
  while (this->history.length() > 2 && this->history[0]->t < now - HISTORY_TICKS) this->history.shift();
}

bool Predictor::movedSince(base::Ref<TargetInfo> t) {
  const auto dx = t->x - this->chaseX;
  const auto dy = t->y - this->chaseY;
  return dx * dx + dy * dy > CHASE_TOLERANCE * CHASE_TOLERANCE;
}

void Predictor::follow(double budgetIn) {
  double budget = budgetIn;
  while (budget > 0 && this->idx < this->path.length()) {
    const auto dx = this->path[this->idx] - this->x;
    const auto dy = this->path[this->idx + 1] - this->y;
    const auto d = base::sqrt(dx * dx + dy * dy);
    if (d <= budget) {
      this->x = this->path[this->idx];
      this->y = this->path[this->idx + 1];
      this->idx += 2;
      budget -= d;
    } else {
      this->x += (dx / d) * budget;
      this->y += (dy / d) * budget;
      budget = 0;
    }
  }
}

base::Null<base::Ref<Sample>> Predictor::historyAt(double t) {
  const auto h = this->history;
  if (h.length() == 0 || t < h[0]->t) return base::none;
  if (t >= h[h.length() - 1]->t) return h[h.length() - 1];
  double lo = 0;
  double hi = h.length() - 1;
  while (hi - lo > 1) {
    const auto mid = base::shr(lo + hi, 1);
    if (h[mid]->t <= t)
      lo = mid;
    else
      hi = mid;
  }
  const auto a = h[lo];
  const auto b = h[hi];
  const auto f = b->t > a->t ? (t - a->t) / (b->t - a->t) : 0;
  return base::make<Sample>({.t = t, .x = a->x + (b->x - a->x) * f, .y = a->y + (b->y - a->y) * f});
}

/** Reconciles with the server's view of the own Operative. */
void Predictor::onView(base::Ref<sim::PlayerView> view) {
  const auto s = view->self;
  // The prediction can be a whole command round trip ahead of the body that has to reach the target.
  viewTick = view->tick;
  viewX = s->x;
  viewY = s->y;
  movingTowards = s->moving ? s->targetId : base::none;
  this->speed = s->moveSpeed / 30;
  this->range = s->attackRange;
  this->radius = s->radius;
  if (!s->alive) {
    this->alive = false;
    this->halt();
    this->history = {};
    this->commands = {};
    this->x = s->x;
    this->y = s->y;
    this->offX = 0;
    this->offY = 0;
    return;
  }
  if (!this->alive) {
    // First view or a respawn: start where the server says.
    this->alive = true;
    this->halt();
    this->history = {};
    this->x = s->x;
    this->y = s->y;
    this->offX = 0;
    this->offY = 0;
    return;
  }
  const auto T = view->tick;
  // The command in force at T is the last one the server applied at or before T.
  double k = -1;
  for (double i = 0; i < this->commands.length(); i++) {
    const auto a = this->commands[i]->applies;
    if (a != base::none && *a <= T) k = i;
  }
  if (k > 0) this->commands.splice(0, k);
  const auto inForce = k >= 0 ? base::Null<base::Ref<PendingCommand>>(this->commands[0]) : base::none;
  if (inForce && inForce->applies != base::none && *inForce->applies < T && s->order == sim::SelfViewOrder::none && !s->moving &&
      this->mode != PredictorMode::idle) {
    // The server ended the order before the prediction noticed: an attack whose target died or went out of
    // sight, a walk that an Uplink's arrival cut short.
    const auto later = this->commands.slice(1).some([&](base::Ref<PendingCommand> c) { return c->applies == base::none || *c->applies > T; });
    if (!later) this->halt();
  }
  const auto lead = inForce && inForce->applies != base::none ? *inForce->applies - inForce->issued : 0;
  const auto tau = T - lead;
  const auto next = this->commands.get(inForce ? 1 : 0);
  if (next && next->issued <= tau) return;  // at tau the prediction already ran a command the server had not
  const auto p = this->historyAt(tau);
  if (!p) return;
  const auto ex = s->x - p->x;
  const auto ey = s->y - p->y;
  const auto d = base::sqrt(ex * ex + ey * ey);
  if (d < DEAD_ZONE) return;
  if (d <= SNAP_DISTANCE) {
    this->x += ex;
    this->y += ey;
    // Include history.back() when tau lies at or past the newest sample (e.g. multiple views in one slow frame)
    // so the next view does not compare against an unshifted sample and apply the same correction twice.
    const auto clamped = base::min(tau, this->history[this->history.length() - 1]->t);
    for (const auto& h : this->history) {
      if (h->t >= clamped) {
        h->x += ex;
        h->y += ey;
      }
    }
    this->offX -= ex;
    this->offY -= ey;
  } else {
    // A large server jump (Uplink arrival, blink): snap directly to the server's position and reset pre-jump
    // history so subsequent views cannot interpolate across the discontinuity or double-apply the jump vector.
    this->x = s->x;
    this->y = s->y;
    this->offX = 0;
    this->offY = 0;
    this->history = {base::make<Sample>({.t = tau, .x = s->x, .y = s->y})};
    const auto later = this->commands.length() > (inForce ? 1 : 0);
    this->replanAfterJump(s->order == sim::SelfViewOrder::none && !s->moving && !later);
  }
  this->stats->corrections++;
  this->stats->total += d;
  if (d > this->stats->largest) this->stats->largest = d;
}

}  // namespace cl::client
