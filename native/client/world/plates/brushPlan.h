#pragma once

#include <string>

#include "base/base.h"
#include "client/game/render/quality.h"
#include "sim/content/data.h"
#include "sim/world/grid.h"

namespace cl::client {

struct BrushGrid {
  decltype(sim::Grid::cell) cell;
  decltype(sim::Grid::cols) cols;
  decltype(sim::Grid::rows) rows;
  decltype(sim::Grid::cover) cover;
};
CL_FIELDS(BrushGrid, cell, cols, rows, cover);

CL_ENUM(Plant, iris, fern, rush);

struct Crown {
  double x;
  double z;
  Plant species;
  double radius;
  double height;
  double heading;
  double seed;
};
CL_FIELDS(Crown, x, z, species, radius, height, heading, seed);

std::string specimen(base::Ref<Crown> crown);

struct BrushPlanBed {
  double id;
  double left;
  double right;
  double top;
  double bottom;
  base::Array<base::Ref<Crown>> crowns;
};
CL_FIELDS(BrushPlanBed, id, left, right, top, bottom, crowns);

double brushCell(base::Ref<BrushGrid> grid, double x, double z);

/** Bit 0 is the exact cover mask. The other bits mark soil edges facing bare paving. */
base::Uint8Array soilEdges(base::Ref<BrushGrid> grid);

struct BrushBedsGrid : BrushGrid {
  decltype(sim::Grid::nav) nav;
};
CL_FIELDS_EXTENDS(BrushBedsGrid, BrushGrid, nav);

/** A colony follows its neighbours, giving the reed line and sprawling ferns different silhouettes within one bed. */
base::Array<base::Ref<BrushPlanBed>> brushBeds(base::Ref<sim::MapData> map, base::Ref<BrushBedsGrid> grid, WorldQuality quality);

}  // namespace cl::client
