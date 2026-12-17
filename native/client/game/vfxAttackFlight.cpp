#include "client/game/vfxAttackFlight.h"

#include "base/host.h"
#include "base/inexact.h"
#include "sim/systems/swing.h"

namespace cl::client {

constexpr double CONFIRM_SLACK = 9;
constexpr double FADE_MS = 120;

// Allow the target its full travel since the newest view, even when it is drawn closer.
bool inChaseRange(double x, double y, double targetX, double targetY, double drift, double reach) {
  return base::inexact::hypot(targetX - x, targetY - y) + drift <= reach;
}

static bool surelyInRange(base::Ref<AttackPrediction> p, base::Ref<Target> target) {
  return inChaseRange(p->coreX.orElse(p->x), p->coreY.orElse(p->y), target->serverX.orElse(target->x), target->serverY.orElse(target->y),
                      target->drift.orElse(0), p->range + target->radius);
}

AttackFlights::AttackFlights(double speed, double windowTicks, double tickRate) : speed{speed}, windowTicks{windowTicks}, tickRate{tickRate} {}

double AttackFlights::confirmationTicks() const {
  return 2 * windowTicks + CONFIRM_SLACK;
}

double AttackFlights::currentOrder() {
  return this->order;
}
void AttackFlights::setOrder(double n) {
  this->order = n;
}

void AttackFlights::renumber(double from, double to) {
  if (this->order == from) this->order = to;
  for (const auto& s : this->shots)
    if (s->order == from) s->order = to;
}

void AttackFlights::onView(base::Ref<ShotView> view) {
  latestTick = view->tick;
  this->cooldown = base::max(1, view->self->attackCooldown);
  this->readyTick = base::max(this->readyTick, view->tick + view->self->attackReadyIn);
  if (!view->self->alive) this->takeBackAll(base::nowMs());
  const base::Set<double> present;
  for (const auto& e : view->entities) {
    if (e->kind != sim::EntityViewKind::projectile || e->subtype != "basic" || e->sourceId != view->self->id) continue;
    present.add(e->id);
    if (this->coveredUntil.has(e->id)) continue;
    const auto shot = this->shots.find([&](base::Ref<Flight> s) {
      return s->target == e->targetId && s->launchTick != base::none && s->withdrawn == base::none && s->projectile == base::none &&
             (s->hitTick == base::none || *s->hitTick >= view->tick - 2);
    });
    if (shot) {
      shot->projectile = e->id;
      this->coveredUntil.set(e->id, base::Infinity);
    }
  }
  for (const auto& [id, end] : this->coveredUntil) {
    if (end == base::Infinity && !present.has(id)) this->coveredUntil.set(id, view->tick);
  }
}

bool AttackFlights::covers(base::Null<double> target, base::Opt<double> projectileId) {
  if (projectileId.has()) return this->coveredUntil.has(*projectileId);
  return this->shots.some([&](base::Ref<Flight> s) { return s->target == target && s->withdrawn == base::none; });
}

bool AttackFlights::confirm(base::Null<double> target, base::Opt<double> tick) {
  const auto shot = this->shots.find([&](base::Ref<Flight> s) {
    return s->launchTick == base::none && s->withdrawn == base::none && (target == base::none || s->target == target);
  });
  if (!shot) return false;
  shot->launchTick = tick.orElse(shot->firedTick + this->windowTicks);
  shot->estimateHit += *shot->launchTick - shot->firedTick - this->windowTicks;
  this->stats->confirmed++;
  return true;
}

void AttackFlights::scheduleHit(double target, double tick) {
  const auto shot = this->shots.find([&](base::Ref<Flight> s) {
    return s->target == target && s->launchTick != base::none && s->hitTick == base::none && s->withdrawn == base::none;
  });
  if (shot) shot->hitTick = tick;
}

void AttackFlights::refused(double order, double now) {
  for (const auto& s : this->shots)
    if (s->order == order && s->launchTick == base::none) this->withdraw(s, now);
}

void AttackFlights::takeBackAll(double now) {
  for (const auto& s : this->shots)
    if (s->launchTick == base::none) this->withdraw(s, now);
}

bool AttackFlights::inFlight(base::Ref<Flight> s) {
  return s->projectile != base::none && this->coveredUntil.get(*s->projectile) == base::Infinity;
}

void AttackFlights::withdraw(base::Ref<Flight> s, double now) {
  if (s->withdrawn != base::none) return;
  s->withdrawn = now;
  this->stats->takenBack++;
}

/** Seconds until the next foreseen basic shot when locked onto a target in range, or null if not imminent. */
base::Null<double> AttackFlights::nextReadySeconds(double est, base::Ref<AttackPrediction> p, base::Fn<base::Null<base::Ref<Target>>(double id)> at,
                                                   bool alive) {
  if (!alive || p->mode != "attack" || p->target == base::none) return base::none;
  const auto target = at(*p->target);
  if (!target) return base::none;
  if (this->swing != p->target && !surelyInRange(p, *target)) return base::none;
  const double waitTicks = base::max(this->readyTick, this->holdUntil) - est;
  if (waitTicks <= 0) return base::none;
  return waitTicks / this->tickRate;
}

bool AttackFlights::update(double now, double est, base::Ref<AttackPrediction> p, base::Fn<base::Null<base::Ref<Target>>(double id)> at, bool alive,
                           base::Opt<double> renderArg) {
  const double render = renderArg.has() ? *renderArg : est - this->windowTicks * 1.5;
  for (const auto& [id, end] : this->coveredUntil)
    if (render >= end) this->coveredUntil.del(id);
  bool fired = false;
  const auto target = p->target == base::none ? base::none : at(*p->target);
  // A new order, another target, the target's loss or the own wind-up end a started attack unreleased.
  if (!alive || p->mode != "attack" || !target || this->swing != p->target || est < this->holdUntil) this->swing = base::none;
  if (alive && p->mode == "attack" && p->target != base::none && target && est >= this->holdUntil) {
    const double dx = target->x - p->x;
    const double dy = target->y - p->y;
    const double distance = base::inexact::hypot(dx, dy);
    if (this->swing == base::none && est >= this->readyTick - sim::ATTACK_WINDUP_TICKS && surelyInRange(p, *target)) this->swing = p->target;
    if (this->swing != base::none && est >= this->readyTick) {
      this->swing = base::none;
      const double ux = dx / base::truthyOr(distance, 1);
      const double uy = dy / base::truthyOr(distance, 1);
      const double offset = base::min(distance, 0.65);
      this->shots.push(
          base::make<Flight>({{.x = p->x + ux * offset, .y = p->y + uy * offset},
                              *p->target,
                              this->order,
                              est,
                              base::none,
                              base::none,
                              est + this->windowTicks + base::max(1, base::ceil((distance - target->radius) / this->speed * this->tickRate) - 1),
                              now,
                              base::none,
                              ux,
                              uy,
                              0,
                              1.25,
                              1,
                              this->burning,
                              base::none,
                              base::none}));
      this->readyTick = est + this->cooldown;
      this->stats->fired++;
      this->lastFiredMs = now;
      fired = true;
    }
  }
  for (double i = this->shots.length() - 1; i >= 0; i--) {
    const auto s = this->shots[i];
    if (s->hitTick != base::none && render >= *s->hitTick) {
      this->shots.splice(i, 1);
      continue;
    }
    const auto t = at(s->target);
    // A launch can still be in the next view. Bound the wait if views stop arriving.
    const double observed = base::max(latestTick.orElse(est), est - 2 * windowTicks);
    const bool expired = s->launchTick == base::none ? observed > s->firedTick + confirmationTicks()
                                                     : render > s->estimateHit + this->tickRate * 2 && s->hitTick == base::none && !this->inFlight(s);
    if (!t || expired) this->withdraw(s, now);
    if (s->withdrawn != base::none) {
      s->opacity = base::max(0, 1 - (now - *s->withdrawn) / FADE_MS);
      if (!base::truthy(s->opacity)) this->shots.splice(i, 1);
    } else if (s->awaitingMuzzle.orElse(false)) {
      s->lastMs = now;
    } else if (t) {
      const double elapsed = base::max(0, now - s->lastMs) * this->tickRate / 1000;
      const double remaining = s->hitTick.orElse(s->estimateHit) - render;
      const double dx = t->x - s->x;
      const double dy = t->y - s->y;
      const double distance = base::inexact::hypot(dx, dy);
      if (distance > 0.001) {
        s->dx = dx / distance;
        s->dy = dy / distance;
      }
      const double remEff = s->syncedArrival.orElse(false)
                                ? (s->hitTick == base::none ? base::max(0.5, remaining) : base::max(0.01, remaining))
                                : (s->hitTick == base::none ? base::max(1.5, remaining) : base::max(0.01, remaining - 0.35));
      const double fraction = elapsed / (remEff + elapsed);
      const double step = base::max(0, distance - t->radius * 0.78) * fraction;
      s->x += s->dx * step;
      s->y += s->dy * step;
      s->travel += step;
      s->h += (t->height.orElse(0.6) - s->h) * fraction;
      s->lastMs = now;
    }
  }
  return fired;
}

}  // namespace cl::client
