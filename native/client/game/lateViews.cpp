#include "client/game/lateViews.h"

#include "sim/world/grid.h"

namespace cl::client {

/** Ticks that are bridged: at full pace first, then slowing down to a stand at the end. */
constexpr double BRIDGED_TICKS = 3;
constexpr double FULL_PACE_TICKS = 2;
/** So far a unit goes on at most, in ticks of its last step. */
constexpr double FARTHEST = FULL_PACE_TICKS + (BRIDGED_TICKS - FULL_PACE_TICKS) / 2;
/** A unit that did less than this share of its pace in the last step has just stopped or started. */
constexpr double WALKS = 0.5;
/** More than its pace: it dashed, was pushed or was put somewhere else. */
constexpr double DASHED = 1.15;
/** The step before is no guide when the two views lie further apart than this many windows. */
constexpr double STEP_WINDOWS = 2;
/** The difference fades out within this many ticks; a larger one is no error of the bridging, the unit jumped. */
constexpr double FADE_TICKS = 3;
constexpr double FADES_AT_MOST = 1.5;
/** Metres per second of a basic shot of which one view is all there is: as the Drones' fly, an Operative's is faster. */
constexpr double FRESH_SHOT_SPEED = 20;
/** A basic shot ends this far into its target (as in vfxShotContacts.cpp). */
constexpr double INTO_TARGET = 0.78;

namespace {

double ticksOn(double past) {
  const double slow = base::max(0, base::min(past, BRIDGED_TICKS) - FULL_PACE_TICKS);
  return base::min(past, FULL_PACE_TICKS) + slow - (slow * slow) / (2 * (BRIDGED_TICKS - FULL_PACE_TICKS));
}

bool walks(base::Ref<sim::EntityView> e) {
  return e->kind == sim::EntityViewKind::operative || e->kind == sim::EntityViewKind::drone || e->kind == sim::EntityViewKind::neutral;
}

/** The share of a way that is free in `mask`, up to the wall at most. */
double freeShare(base::Ref<sim::Grid> grid, base::Uint8Array mask, double x, double y, double dx, double dy) {
  const auto clear = [&](double share) {
    return sim::lineClear(grid, mask, x, y, x + dx * share, y + dy * share);
  };
  if (clear(1)) return 1;
  double free = 0;
  for (double part = 0.5; part > 0.05; part /= 2)
    if (clear(free + part)) free += part;
  return free;
}

base::Opt<base::Ref<sim::EntityView>> unitOf(base::Ref<sim::PlayerView> view, double id) {
  return view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == id; });
}

}  // namespace

LateViews::LateViews(base::Ref<Nav> nav, double tickRate) : nav(nav), rate(tickRate) {}

base::Null<base::Ref<LateViews::Way>> LateViews::wayOn(base::Ref<sim::EntityView> e, base::Ref<sim::PlayerView> view,
                                                       base::Null<base::Ref<sim::PlayerView>> before) {
  const bool shot = e->kind == sim::EntityViewKind::projectile;
  if (shot && (e->vx != 0 || e->vy != 0)) {
    // It flies straight on, as far as it flies at all: to a wall, unless it is bouncing to the unit it has chosen.
    const double share = base::min(1, e->rangeLeft / (base::sqrt(e->vx * e->vx + e->vy * e->vy) / this->rate * FARTHEST));
    const double x = e->vx / this->rate * share;
    const double y = e->vy / this->rate * share;
    const double free = e->targetId != base::none ? 1 : freeShare(this->nav->grid, this->nav->grid->open, e->x, e->y, x * FARTHEST, y * FARTHEST);
    return base::make<Way>({.x = x * free, .y = y * free});
  }
  const auto last = before ? unitOf(*before, e->id) : base::Opt<base::Ref<sim::EntityView>>{};
  if (shot) {
    const auto target = e->targetId != base::none ? unitOf(view, *e->targetId) : base::Opt<base::Ref<sim::EntityView>>{};
    if (!target) return base::none;
    const double dx = target->x - e->x;
    const double dy = target->y - e->y;
    const double distance = base::sqrt(dx * dx + dy * dy);
    const double left = distance - target->radius * INTO_TARGET;
    if (left <= 0) return base::none;
    const double flown = last ? base::sqrt((e->x - last->x) * (e->x - last->x) + (e->y - last->y) * (e->y - last->y)) : 0;
    const double pace = last ? flown / (view->tick - before->tick) : FRESH_SHOT_SPEED / this->rate;
    const double share = base::min(pace, left / FARTHEST) / distance;
    return base::make<Way>({.x = dx * share, .y = dy * share});
  }
  if (!walks(e) || e->inert || e->disabled || e->rooted || e->casting != base::none || !last) return base::none;
  const double ticks = view->tick - before->tick;
  const double x = (e->x - last->x) / ticks;
  const double y = (e->y - last->y) / ticks;
  const double length = base::sqrt(x * x + y * y);
  const double pace = e->moveSpeed / this->rate;
  if (length < pace * WALKS || length == 0 || length > pace * DASHED) return base::none;
  const double free = freeShare(this->nav->grid, this->nav->grid->nav, e->x, e->y, x * FARTHEST, y * FARTHEST);
  if (free == 0) return base::none;
  return base::make<Way>({.x = x * free, .y = y * free});
}

void LateViews::carryFrom(base::Ref<sim::PlayerView> view, base::Null<base::Ref<sim::PlayerView>> before, double self) {
  this->carriedFrom = view;
  this->carried.clear();
  // After the decision nothing moves any more.
  if (view->winner.has()) return;
  for (const auto& e : view->entities) {
    if (e->id == self) continue;
    // A speed or a place without end in what the server sent gives no way at all.
    if (const auto way = this->wayOn(e, view, before); way && base::isFinite(way->x) && base::isFinite(way->y)) this->carried.set(e->id, *way);
  }
}

base::Array<base::Ref<EntityState>> LateViews::places(base::Ref<Timeline> timeline, double tick, double self) {
  const auto ip = timeline->at(tick);
  if (!ip) return {};
  const auto states = interpolate(*ip);
  const double past = tick - ip->a->tick;
  if (ip->b || past <= 0) return states;
  if (this->carriedFrom != ip->a) {
    const auto before = timeline->views.get(timeline->views.length() - 2);
    const bool guide = before && ip->a->tick - before->tick <= STEP_WINDOWS * timeline->windowTicks;
    this->carryFrom(ip->a, guide ? base::Null<base::Ref<sim::PlayerView>>(*before) : base::none, self);
  }
  const double ticks = ticksOn(past);
  for (const auto& s : states) {
    const auto way = this->carried.get(s->e->id);
    if (!way) continue;
    s->x += way->x * ticks;
    s->y += way->y * ticks;
    const double length = base::sqrt(way->x * way->x + way->y * way->y);
    if (past < BRIDGED_TICKS && length > 0) {
      s->dx = way->x / length;
      s->dy = way->y / length;
    }
  }
  return states;
}

base::Array<base::Ref<EntityState>> LateViews::draw(base::Ref<Timeline> timeline, double tick, double self) {
  const auto newest = timeline->latest();
  if (tick < base::max(this->fadesFrom, this->waitedAt)) {
    // The clock went back: what was drawn later than now is no measure for what is drawn now.
    this->faded.clear();
    this->waitedAfter = base::none;
    this->fadesFrom = this->waitedAt = tick;
  }
  if (this->waitedAfter && newest && *this->waitedAfter != *newest) {
    // The view came: what was drawn in the last frame against what would have been drawn with it.
    this->faded.clear();
    this->fadesFrom = this->waitedAt;
    for (const auto& s : this->places(timeline, this->waitedAt, self)) {
      const auto at = this->drawn.get(s->e->id);
      if (!at || s->e->id == self) continue;
      const double x = at->x - s->x;
      const double y = at->y - s->y;
      const double off = base::sqrt(x * x + y * y);
      if (off > 1e-3 && off <= FADES_AT_MOST) this->faded.set(s->e->id, base::make<Way>({.x = x, .y = y}));
    }
    this->waitedAfter = base::none;
  }
  const auto states = this->places(timeline, tick, self);
  const double left = base::max(0, base::min(1, 1 - (tick - this->fadesFrom) / FADE_TICKS));
  if (left == 0) this->faded.clear();
  if (this->faded.size() > 0) {
    const double share = left * left * (3 - 2 * left);
    for (const auto& s : states) {
      const auto off = this->faded.get(s->e->id);
      if (!off) continue;
      s->x += off->x * share;
      s->y += off->y * share;
    }
  }
  if (newest && tick > newest->tick) {
    this->waitedAfter = *newest;
    this->waitedAt = tick;
    this->drawn.clear();
    for (const auto& s : states) this->drawn.set(s->e->id, base::make<Way>({.x = s->x, .y = s->y}));
  }
  return states;
}

}  // namespace cl::client
