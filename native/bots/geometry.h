// Small geometry helpers for bots. Same arithmetic restrictions as the rules core (no trigonometry).
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::bots {

double dist(double ax, double ay, double bx, double by);

/** A lane as a polyline from the own base to the enemy base, with arc lengths. */
struct LaneLine {
  std::string id;
  base::Array<base::Ref<sim::Point>> pts;
  /** Arc length at each point. */
  base::Array<double> cum;
  double length;
};
CL_FIELDS(LaneLine, id, pts, cum, length);

base::Ref<LaneLine> laneLine(base::Ref<sim::MapData> map, std::string laneId, sim::TeamName team);

/** Arc length of the point on the lane line closest to (x, y): "how far down the lane is this". */
double progressOf(base::Ref<LaneLine> line, double x, double y);

/** Distance from (x, y) to the lane line. */
double distanceToLane(base::Ref<LaneLine> line, double x, double y);

/** Point on the lane line at arc length s (clamped to the line). */
base::Ref<sim::Point> pointAt(base::Ref<LaneLine> line, double s);

}  // namespace cl::bots
