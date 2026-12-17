// Small geometry helpers for bots. Same arithmetic restrictions as the rules core (no trigonometry).
#include "bots/geometry.h"

namespace cl::bots {

double dist(double ax, double ay, double bx, double by) {
  const double dx = ax - bx;
  const double dy = ay - by;
  return base::sqrt(dx * dx + dy * dy);
}

base::Ref<LaneLine> laneLine(base::Ref<sim::MapData> map, std::string laneId, sim::TeamName team) {
  const auto lane = map->lanes.find([&](base::Ref<sim::MapLane> l) { return l->id == laneId; }).orElse(map->lanes[0]);
  const auto own = map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == team; });
  const auto enemy = map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team != team; });
  const auto mid = team == sim::TeamName::A ? lane->waypoints.slice() : lane->waypoints.slice().reverse();
  const base::Array<base::Ref<sim::Point>> pts{};
  if (own) pts.push(base::make<sim::Point>({.x = own->x, .y = own->y}));
  for (const auto& p : mid) pts.push(base::make<sim::Point>({.x = p->x, .y = p->y}));
  if (enemy) pts.push(base::make<sim::Point>({.x = enemy->x, .y = enemy->y}));
  const base::Array<double> cum{0};
  for (double i = 1; i < pts.length(); i++) {
    cum.push(cum[i - 1] + dist(pts[i - 1]->x, pts[i - 1]->y, pts[i]->x, pts[i]->y));
  }
  return base::make<LaneLine>({.id = lane->id, .pts = pts, .cum = cum, .length = cum[cum.length() - 1]});
}

/** Arc length of the point on the lane line closest to (x, y): "how far down the lane is this". */
double progressOf(base::Ref<LaneLine> line, double x, double y) {
  double best = 0;
  double bestD = base::Infinity;
  for (double i = 1; i < line->pts.length(); i++) {
    const auto a = line->pts[i - 1];
    const auto b = line->pts[i];
    const double vx = b->x - a->x;
    const double vy = b->y - a->y;
    const double len2 = vx * vx + vy * vy;
    double t = len2 > 0 ? ((x - a->x) * vx + (y - a->y) * vy) / len2 : 0;
    t = base::max(0, base::min(1, t));
    const double d = dist(x, y, a->x + vx * t, a->y + vy * t);
    if (d < bestD) {
      bestD = d;
      best = line->cum[i - 1] + t * (line->cum[i] - line->cum[i - 1]);
    }
  }
  return best;
}

/** Distance from (x, y) to the lane line. */
double distanceToLane(base::Ref<LaneLine> line, double x, double y) {
  const auto p = pointAt(line, progressOf(line, x, y));
  return dist(x, y, p->x, p->y);
}

/** Point on the lane line at arc length s (clamped to the line). */
base::Ref<sim::Point> pointAt(base::Ref<LaneLine> line, double s) {
  const double c = base::max(0, base::min(line->length, s));
  for (double i = 1; i < line->pts.length(); i++) {
    if (c <= line->cum[i]) {
      const double seg = line->cum[i] - line->cum[i - 1];
      const double t = seg > 0 ? (c - line->cum[i - 1]) / seg : 0;
      const auto a = line->pts[i - 1];
      const auto b = line->pts[i];
      return base::make<sim::Point>({.x = a->x + (b->x - a->x) * t, .y = a->y + (b->y - a->y) * t});
    }
  }
  const auto last = line->pts[line->pts.length() - 1];
  return base::make<sim::Point>({.x = last->x, .y = last->y});
}

}  // namespace cl::bots
