#pragma once

#include "base/base.h"
#include "base/inexact.h"
#include "client/world/placements.h"
#include "client/world/shopPlan.h"
#include "sim/content/data.h"

namespace cl::client {

struct SceneryGrid {
  double cell;
  double cols;
  double rows;
  base::Uint8Array open;
  base::Uint8Array nav;
};
CL_FIELDS(SceneryGrid, cell, cols, rows, open, nav);

struct Volume {
  double x;
  double y;
  double width;
  double depth;
  double yaw;
};
CL_FIELDS(Volume, x, y, width, depth, yaw);

struct SurveyedGrid : SceneryGrid {
  base::Int16Array cover;
};
CL_FIELDS_EXTENDS(SurveyedGrid, SceneryGrid, cover);

base::Ref<SurveyedGrid> sceneryGrid(base::Ref<sim::MapData> map);

base::Ref<StreetVolume> kitVolume(base::Ref<WorldPlacement> p, base::Ref<KitDims> k);

CL_ENUM(OccupiedCellsLayer, open, nav);

/** Positive-area intersection of a rotated footprint with complete core grid squares, including thin edge slivers. */
base::Array<double> occupiedCells(base::Ref<SceneryGrid> grid, base::Ref<Volume> v, OccupiedCellsLayer layer = OccupiedCellsLayer::open);

/** Preserve proportions and heading. Prefer the original plot, then nearby sites in increasing radius. */
template <class T>
base::Null<base::Ref<T>> fitSolid(
    base::Ref<SceneryGrid> grid, base::Ref<T> v, double maxTravel,
    base::Fn<bool(base::Ref<std::type_identity_t<T>>)> permitted = [](base::Ref<T>) { return true; }) {
  const auto fits = [&](base::Ref<T> b) {
    return permitted(b) &&
           occupiedCells(grid, base::make<Volume>({.x = b->x, .y = b->y, .width = b->width, .depth = b->depth, .yaw = b->yaw})).length() == 0;
  };
  if (fits(v)) return v;
  for (double r = grid->cell; r <= maxTravel; r += grid->cell) {
    const double steps = base::ceil(2 * base::inexact::PI * r / grid->cell);
    for (double k = 0; k < steps; k++) {
      const double angle = v->yaw + base::inexact::PI + k * 2 * base::inexact::PI / steps;
      const auto moved = base::make<T>(*v);
      moved->x = v->x + r * base::inexact::sin(angle);
      moved->y = v->y + r * base::inexact::cos(angle);
      if (fits(moved)) return moved;
    }
  }
  return base::none;
}

/** Narrow peninsulas can taper to less than a navigation cell. Keep their coping on the blocked bank. */
base::Null<base::Ref<WorldPlacement>> fitWall(base::Ref<SceneryGrid> grid, base::Ref<WorldPlacement> p, base::Ref<KitDims> dims);

}  // namespace cl::client
