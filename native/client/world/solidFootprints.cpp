#include "client/world/solidFootprints.h"
#include "sim/world/grid.h"

namespace cl::client {

static base::WeakMap<base::Ref<sim::MapData>, base::Ref<SurveyedGrid>> grids();

static base::WeakMap<base::Ref<sim::MapData>, base::Ref<SurveyedGrid>> grids() {
  static thread_local const base::WeakMap<base::Ref<sim::MapData>, base::Ref<SurveyedGrid>> value;
  return value;
}

base::Ref<SurveyedGrid> sceneryGrid(base::Ref<sim::MapData> map) {
  auto grid = grids().get(map);
  if (!grid) {
    // A destroyed tower must never become a loophole for permanent scenery on its plot.
    const auto buildGridResult = sim::buildGrid(map, {});
    const double cols = buildGridResult->cols;
    const double rows = buildGridResult->rows;
    const double cell = buildGridResult->cell;
    const base::Uint8Array open = buildGridResult->open;
    const base::Uint8Array nav = buildGridResult->nav;
    const base::Int16Array cover = buildGridResult->cover;
    grid = base::make<SurveyedGrid>({{.cell = cell, .cols = cols, .rows = rows, .open = open, .nav = nav}, cover});
    grids().set(map, *grid);
  }
  return *grid;
}

base::Ref<StreetVolume> kitVolume(base::Ref<WorldPlacement> p, base::Ref<KitDims> k) {
  const auto footprintResult = footprint(p, k);
  const auto a = footprintResult[0];
  const auto b = footprintResult[2];
  return base::make<StreetVolume>({
      .x = (std::get<0>(a) + std::get<0>(b)) / 2,
      .y = (std::get<1>(a) + std::get<1>(b)) / 2,
      .yaw = p->yaw,
      .width = (k->bbox_max[0] - k->bbox_min[0]) * p->sx,
      .depth = (k->bbox_max[2] - k->bbox_min[2]) * p->sz,
      .height = p->elev + k->bbox_max[1] * p->sy,
  });
}

/** Positive-area intersection of a rotated footprint with complete core grid squares, including thin edge slivers. */
base::Array<double> occupiedCells(base::Ref<SceneryGrid> grid, base::Ref<Volume> v, OccupiedCellsLayer layer) {
  const base::Array<double> cells = {};
  const double cell = grid->cell;
  const double cols = grid->cols;
  const double rows = grid->rows;
  const double c = base::inexact::cos(v->yaw), s = base::inexact::sin(v->yaw);
  const double w = v->width / 2, d = v->depth / 2;
  const double extentX = base::abs(c) * w + base::abs(s) * d;
  const double extentY = base::abs(s) * w + base::abs(c) * d;
  const double left = base::max(0, base::floor((v->x - extentX) / cell));
  const double right = base::min(cols, base::ceil((v->x + extentX) / cell));
  const double top = base::max(0, base::floor((v->y - extentY) / cell));
  const double bottom = base::min(rows, base::ceil((v->y + extentY) / cell));
  const double localPad = cell * 0.5 * (base::abs(c) + base::abs(s));
  // The index range tests the world axes. The remaining two tests are the box's local axes.
  for (double row = top; row < bottom; row++) {
    const double dy = (row + 0.5) * cell - v->y;
    for (double col = left; col < right; col++) {
      const double i = row * cols + col;
      if (!base::truthy(base::field<base::Uint8Array>(grid, base::str(layer))[i])) continue;
      const double dx = (col + 0.5) * cell - v->x;
      if (base::abs(c * dx - s * dy) < w + localPad - 1e-9 && base::abs(s * dx + c * dy) < d + localPad - 1e-9) cells.push(i);
    }
  }
  return cells;
}

/** Narrow peninsulas can taper to less than a navigation cell. Keep their coping on the blocked bank. */
base::Null<base::Ref<WorldPlacement>> fitWall(base::Ref<SceneryGrid> grid, base::Ref<WorldPlacement> p, base::Ref<KitDims> dims) {
  const auto v = kitVolume(p, dims);
  if (!base::truthy(occupiedCells(grid, base::make<Volume>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw}),
                                  OccupiedCellsLayer::nav)
                        .length()))
    return p;
  const double normal = p->yaw + (base::startsWith(p->part, "wall_corner") ? base::inexact::PI / 4 : 0);
  for (double step = 1; step <= 16; step++) {
    const double dx = -base::inexact::sin(normal) * step / 20, dy = -base::inexact::cos(normal) * step / 20;
    if (!base::truthy(occupiedCells(grid, base::make<Volume>({.x = v->x + dx, .y = v->y + dy, .width = v->width, .depth = v->depth, .yaw = v->yaw}),
                                    OccupiedCellsLayer::nav)
                          .length())) {
      const auto copy = base::make<WorldPlacement>(*p);
      copy->x = p->x + dx;
      copy->y = p->y + dy;
      return copy;
    }
  }
  return base::none;
}

}  // namespace cl::client
