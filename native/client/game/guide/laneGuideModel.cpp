#include "client/game/guide/laneGuideModel.h"

#include "base/inexact.h"
#include "client/world/fields.h"

namespace cl::client {

static base::Array<base::Ref<LaneMark>> sampleRoute(base::Ref<sim::Point> start, base::Array<double> path);

constexpr double SPACING = 7;

static base::Array<base::Ref<LaneMark>> sampleRoute(base::Ref<sim::Point> start, base::Array<double> path) {
  const base::Array<base::Ref<LaneMark>> marks = {};
  auto previous = start;
  double remaining = SPACING;
  for (double i = 0; i < path.length(); i += 2) {
    const auto end = base::make<sim::Point>({.x = path[i], .y = path[i + 1]});
    const double dx = end->x - previous->x;
    const double dy = end->y - previous->y;
    const double length = base::inexact::hypot(dx, dy);
    if (!base::truthy(length)) continue;
    const auto direction = base::make<sim::Point>({.x = dx / length, .y = dy / length});
    while (remaining < length) {
      marks.push(base::make<LaneMark>({{.x = previous->x + direction->x * remaining, .y = previous->y + direction->y * remaining}, direction}));
      remaining += SPACING;
    }
    remaining -= length;
    if (i + 2 == path.length()) marks.push(base::make<LaneMark>({*end, direction}));
    previous = end;
  }
  return marks;
}

LaneGuideModel::LaneGuideModel(base::Ref<sim::MapData> map, sim::TeamName team, base::Ref<Nav> nav)
    : laneFloors(map->walkable.filter([&](sim::WalkShape s) { return CL_GET(s, tag) == "lane"; })), exit(base::make<sim::Point>({})), nav(nav) {
  const auto base_ = *map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == team; });
  const auto points = map->lanes[0]->waypoints;
  const auto entrance = team == sim::TeamName::A ? points[0] : points[points.length() - 1];
  const double dx = entrance->x - base_->x;
  const double dy = entrance->y - base_->y;
  // The lane and plaza overlap. Aim far enough past their seam to finish the walk.
  const double scale = (base_->r + 3) / base::inexact::hypot(dx, dy);
  *this->exit = {.x = base_->x + dx * scale, .y = base_->y + dy * scale};
}

void LaneGuideModel::ordered(base::Ref<Walker> self) {
  if (this->finished || this->origin || !self->inBase) return;
  this->origin = base::make<sim::Point>({.x = self->x, .y = self->y});
  // Backstreet's centreline runs through the Core and Gate. Use the near shoulder of the lane.
  this->exit->y += self->y <= this->exit->y ? -6 : 6;
}

void LaneGuideModel::observe(base::Ref<Walker> self) {
  if (this->finished || !self->alive) return;
  if (!self->inBase && this->laneFloors.some([&](sim::WalkShape s) { return shapeDistance(s, self->x, self->y) <= 0; })) {
    this->finished = true;
    this->marks = {};
    return;
  }
  if (!this->origin) return;
  const auto next = this->marks.get(0);
  if (next) {
    const double distance = base::inexact::hypot(self->x - next->x, self->y - next->y);
    // Keep the target steady while the player aims. Rejoin the route after a detour.
    const double ahead = (next->x - self->x) * next->direction->x + (next->y - self->y) * next->direction->y;
    if (ahead > 0 && distance > 2.3 && distance < SPACING + 3) return;
  } else if (base::inexact::hypot(self->x - this->origin->x, self->y - this->origin->y) < 0.02)
    return;
  const auto path = this->nav->path(self->x, self->y, this->exit->x, this->exit->y);
  this->marks = path ? sampleRoute(self, *path) : base::Array<base::Ref<LaneMark>>{};
}

}  // namespace cl::client
