// Navigation grid built from the map's walkable shapes. 0.5 m cells; a cell counts by its centre.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::sim {

inline constexpr double CELL = 0.5;

struct Footprint {
  double x;
  double y;
  double r;
};
CL_FIELDS(Footprint, x, y, r);

struct Grid {
  double cell;
  double cols;
  double rows;
  double width;
  double height;
  /** 1 = ground. Walls (0) block movement and line of sight. */
  base::Uint8Array open;
  /** 1 = ground without a structure on it. Bodies collide with everything else. */
  base::Uint8Array free;
  /** 1 = a unit centre may be routed through this cell (free, with one cell of clearance). */
  base::Uint8Array nav;
  /** Connected region of each nav cell, -1 elsewhere. */
  base::Int32Array region;
  double regionCount;
  /** Cleared nav layers for enlarged Operatives (chassis > 0.5 m): up to 1.0 m and up to 1.25 m radius. */
  base::Uint8Array navMid;
  base::Int32Array regionMid;
  base::Uint8Array navLarge;
  base::Int32Array regionLarge;
  /** Cover patch id per cell, -1 for none. */
  base::Int16Array cover;
};
CL_FIELDS(Grid, cell, cols, rows, width, height, open, free, nav, region, regionCount, navMid, regionMid, navLarge, regionLarge, cover);

struct NavMaskForResult {
  base::Uint8Array nav;
  base::Int32Array region;
};
CL_FIELDS(NavMaskForResult, nav, region);

/** Returns the nav mask and connected-region map cleared for a body of `radius` metres. */
base::Ref<NavMaskForResult> navMaskFor(base::Ref<Grid> g, double radius);

base::Ref<Grid> buildGrid(base::Ref<MapData> map, base::Array<base::Ref<Footprint>> footprints);

/** Cell index of a point, or -1 outside the map. */
double cellAt(base::Ref<Grid> g, double x, double y);

bool isOpen(base::Ref<Grid> g, double x, double y);

bool isNav(base::Ref<Grid> g, double x, double y, double radius = 0.5);

double coverAt(base::Ref<Grid> g, double x, double y);

/**
 * Nav cell near a point, searched in square rings. From the first ring that contains a nav cell and the two rings
 * after it, the cell closest to (refX, refY) wins; ties go to the lower index. The extra rings matter because the
 * grid is not centred on obstacles: the very first cell found may lie on the far side. Returns -1 if no nav cell
 * lies within maxRing cells.
 */
double nearestNavCell(base::Ref<Grid> g, double x, double y, double refX, double refY, double maxRing,
                      base::Opt<base::Uint8Array> maskArg = base::none);

/**
 * True if every cell the segment passes through has mask = 1 (grid traversal after Amanatides and Woo).
 * Used with `open` for line of sight and with `nav` for straight walking lines.
 */
bool lineClear(base::Ref<Grid> g, base::Uint8Array mask, double x0, double y0, double x1, double y1);

}  // namespace cl::sim
