// Navigation grid built from the map's walkable shapes. 0.5 m cells; a cell counts by its centre.
#include "sim/world/grid.h"

#include <tuple>

namespace cl::sim {

namespace {

struct LabelRegionsResult {
  base::Int32Array region;
  double regionCount;
};
CL_FIELDS(LabelRegionsResult, region, regionCount);

}  // namespace

static base::Uint8Array buildClearNav(base::Uint8Array free, double cols, double rows, double radius);
static bool insideShape(WalkShape s, double x, double y);
static std::tuple<double, double, double, double> shapeBounds(WalkShape s);
static double clampInt(double v, double lo, double hi);
static base::Ref<LabelRegionsResult> labelRegions(base::Uint8Array nav, double cols, double rows);

/** Clearance, in cells, that the routing layer keeps from walls: one cell = the Operative radius. */
constexpr double NAV_EROSION = 1;

/** Exact Euclidean clearance check matching `resolveWalls`: true where a circle of `radius` fits cleanly. */
static base::Uint8Array buildClearNav(base::Uint8Array free, double cols, double rows, double radius) {
  const base::Uint8Array out(cols * rows);
  const double pad = base::ceil(radius / CELL);
  const double r2 = radius * radius - 1e-9;
  for (double cy = 0; cy < rows; cy++) {
    const double y = (cy + 0.5) * CELL;
    for (double cx = 0; cx < cols; cx++) {
      if (free[cy * cols + cx] == 0) continue;
      const double x = (cx + 0.5) * CELL;
      double clear = 1;
      for (double yy = cy - pad; yy <= cy + pad && base::truthy(clear); yy++) {
        for (double xx = cx - pad; xx <= cx + pad; xx++) {
          if (xx >= 0 && yy >= 0 && xx < cols && yy < rows && free[yy * cols + xx] == 1) continue;
          const double nx = base::max(xx * CELL, base::min((xx + 1) * CELL, x));
          const double ny = base::max(yy * CELL, base::min((yy + 1) * CELL, y));
          const double dx = x - nx;
          const double dy = y - ny;
          if (dx * dx + dy * dy < r2) {
            clear = 0;
            break;
          }
        }
      }
      out.set(cy * cols + cx, clear);
    }
  }
  return out;
}

/** Returns the nav mask and connected-region map cleared for a body of `radius` metres. */
base::Ref<NavMaskForResult> navMaskFor(base::Ref<Grid> g, double radius) {
  if (radius <= 0.55) return base::make<NavMaskForResult>({.nav = g->nav, .region = g->region});
  if (radius <= 1.0) return base::make<NavMaskForResult>({.nav = g->navMid, .region = g->regionMid});
  return base::make<NavMaskForResult>({.nav = g->navLarge, .region = g->regionLarge});
}

static bool insideShape(WalkShape s, double x, double y) {
  if (const auto sDisc = s.tryAs<DiscShape>()) {
    const double dx = x - sDisc->x;
    const double dy = y - sDisc->y;
    return dx * dx + dy * dy <= sDisc->r * sDisc->r;
  }
  const auto sCapsule = s.as<CapsuleShape>();
  const double vx = sCapsule->bx - sCapsule->ax;
  const double vy = sCapsule->by - sCapsule->ay;
  const double len2 = vx * vx + vy * vy;
  double t = len2 > 0 ? ((x - sCapsule->ax) * vx + (y - sCapsule->ay) * vy) / len2 : 0;
  t = base::max(0, base::min(1, t));
  const double dx = x - (sCapsule->ax + vx * t);
  const double dy = y - (sCapsule->ay + vy * t);
  return dx * dx + dy * dy <= sCapsule->r * sCapsule->r;
}

static std::tuple<double, double, double, double> shapeBounds(WalkShape s) {
  if (const auto sDisc = s.tryAs<DiscShape>()) return {sDisc->x - sDisc->r, sDisc->y - sDisc->r, sDisc->x + sDisc->r, sDisc->y + sDisc->r};
  const auto sCapsule = s.as<CapsuleShape>();
  return {base::min(sCapsule->ax, sCapsule->bx) - sCapsule->r, base::min(sCapsule->ay, sCapsule->by) - sCapsule->r,
          base::max(sCapsule->ax, sCapsule->bx) + sCapsule->r, base::max(sCapsule->ay, sCapsule->by) + sCapsule->r};
}

static double clampInt(double v, double lo, double hi) {
  return base::max(lo, base::min(hi, v));
}

base::Ref<Grid> buildGrid(base::Ref<MapData> map, base::Array<base::Ref<Footprint>> footprints) {
  const double cols = base::round(map->width / CELL);
  const double rows = base::round(map->height / CELL);
  const double n = cols * rows;
  const base::Uint8Array open(n);
  for (const auto& s : map->walkable) {
    const auto [x0, y0, x1, y1] = shapeBounds(s);
    const double cx0 = clampInt(base::floor(x0 / CELL), 0, cols - 1);
    const double cx1 = clampInt(base::floor(x1 / CELL), 0, cols - 1);
    const double cy0 = clampInt(base::floor(y0 / CELL), 0, rows - 1);
    const double cy1 = clampInt(base::floor(y1 / CELL), 0, rows - 1);
    for (double cy = cy0; cy <= cy1; cy++) {
      for (double cx = cx0; cx <= cx1; cx++) {
        if (insideShape(s, (cx + 0.5) * CELL, (cy + 0.5) * CELL)) open.set(cy * cols + cx, 1);
      }
    }
  }
  const base::Uint8Array free = base::Uint8Array::from(open);
  for (const auto& f : footprints) {
    const double cx0 = clampInt(base::floor((f->x - f->r) / CELL), 0, cols - 1);
    const double cx1 = clampInt(base::floor((f->x + f->r) / CELL), 0, cols - 1);
    const double cy0 = clampInt(base::floor((f->y - f->r) / CELL), 0, rows - 1);
    const double cy1 = clampInt(base::floor((f->y + f->r) / CELL), 0, rows - 1);
    for (double cy = cy0; cy <= cy1; cy++) {
      for (double cx = cx0; cx <= cx1; cx++) {
        const double dx = (cx + 0.5) * CELL - f->x;
        const double dy = (cy + 0.5) * CELL - f->y;
        if (dx * dx + dy * dy <= f->r * f->r) free.set(cy * cols + cx, 0);
      }
    }
  }
  const base::Uint8Array nav(n);
  for (double cy = NAV_EROSION; cy < rows - NAV_EROSION; cy++) {
    for (double cx = NAV_EROSION; cx < cols - NAV_EROSION; cx++) {
      double ok = 1;
      for (double oy = -NAV_EROSION; oy <= NAV_EROSION && base::truthy(ok); oy++) {
        for (double ox = -NAV_EROSION; ox <= NAV_EROSION; ox++) {
          if (free[(cy + oy) * cols + cx + ox] == 0) {
            ok = 0;
            break;
          }
        }
      }
      nav.set(cy * cols + cx, ok);
    }
  }
  const base::Int16Array cover = base::Int16Array(n).fill(-1);
  for (const auto& c : map->cover) {
    const double cx0 = clampInt(base::floor((c->x - c->w / 2) / CELL), 0, cols - 1);
    const double cx1 = clampInt(base::floor((c->x + c->w / 2) / CELL), 0, cols - 1);
    const double cy0 = clampInt(base::floor((c->y - c->h / 2) / CELL), 0, rows - 1);
    const double cy1 = clampInt(base::floor((c->y + c->h / 2) / CELL), 0, rows - 1);
    for (double cy = cy0; cy <= cy1; cy++) {
      for (double cx = cx0; cx <= cx1; cx++) {
        const double x = (cx + 0.5) * CELL;
        const double y = (cy + 0.5) * CELL;
        if (base::abs(x - c->x) <= c->w / 2 && base::abs(y - c->y) <= c->h / 2 && open[cy * cols + cx] == 1) {
          cover.set(cy * cols + cx, c->id);
        }
      }
    }
  }
  const auto labelRegionsResult = labelRegions(nav, cols, rows);
  const base::Int32Array region = labelRegionsResult->region;
  const double regionCount = labelRegionsResult->regionCount;
  const base::Uint8Array navMid = buildClearNav(free, cols, rows, 1.0);
  const base::Int32Array regionMid = labelRegions(navMid, cols, rows)->region;
  const base::Uint8Array navLarge = buildClearNav(free, cols, rows, 1.25);
  const base::Int32Array regionLarge = labelRegions(navLarge, cols, rows)->region;
  return base::make<Grid>({.cell = CELL,
                           .cols = cols,
                           .rows = rows,
                           .width = map->width,
                           .height = map->height,
                           .open = open,
                           .free = free,
                           .nav = nav,
                           .region = region,
                           .regionCount = regionCount,
                           .navMid = navMid,
                           .regionMid = regionMid,
                           .navLarge = navLarge,
                           .regionLarge = regionLarge,
                           .cover = cover});
}

/** Flood fill over 4-connected nav cells, in row order, so that labels are stable. */
static base::Ref<LabelRegionsResult> labelRegions(base::Uint8Array nav, double cols, double rows) {
  const base::Int32Array region = base::Int32Array(cols * rows).fill(-1);
  double count = 0;
  const base::Array<double> stack;
  const auto visit = [&](double c) {
    if (nav[c] == 1 && region[c] == -1) {
      region.set(c, count);
      stack.push(c);
    }
  };
  for (double start = 0; start < nav.length(); start++) {
    if (nav[start] == 0 || region[start] != -1) continue;
    region.set(start, count);
    stack.push(start);
    while (stack.length() > 0) {
      const double c = *stack.pop();
      const double cx = base::mod(c, cols);
      const double cy = (c - cx) / cols;
      if (cx > 0) visit(c - 1);
      if (cx < cols - 1) visit(c + 1);
      if (cy > 0) visit(c - cols);
      if (cy < rows - 1) visit(c + cols);
    }
    count++;
  }
  return base::make<LabelRegionsResult>({.region = region, .regionCount = count});
}

/** Cell index of a point, or -1 outside the map. */
double cellAt(base::Ref<Grid> g, double x, double y) {
  const double cx = base::floor(x / g->cell);
  const double cy = base::floor(y / g->cell);
  if (cx < 0 || cy < 0 || cx >= g->cols || cy >= g->rows) return -1;
  return cy * g->cols + cx;
}

bool isOpen(base::Ref<Grid> g, double x, double y) {
  const double c = cellAt(g, x, y);
  return c >= 0 && g->open[c] == 1;
}

bool isNav(base::Ref<Grid> g, double x, double y, double radius) {
  const double c = cellAt(g, x, y);
  return c >= 0 && navMaskFor(g, radius)->nav[c] == 1;
}

double coverAt(base::Ref<Grid> g, double x, double y) {
  const double c = cellAt(g, x, y);
  return c >= 0 ? g->cover[c] : -1;
}

/** Rings searched beyond the first one that contains a nav cell, so that the side facing the reference wins. */
constexpr double SNAP_EXTRA_RINGS = 2;

/**
 * Nav cell near a point, searched in square rings. From the first ring that contains a nav cell and the two rings
 * after it, the cell closest to (refX, refY) wins; ties go to the lower index. The extra rings matter because the
 * grid is not centred on obstacles: the very first cell found may lie on the far side. Returns -1 if no nav cell
 * lies within maxRing cells.
 */
double nearestNavCell(base::Ref<Grid> g, double x, double y, double refX, double refY, double maxRing, base::Opt<base::Uint8Array> maskArg) {
  const base::Uint8Array mask = maskArg.has() ? *maskArg : g->nav;
  const double cx = clampInt(base::floor(x / g->cell), 0, g->cols - 1);
  const double cy = clampInt(base::floor(y / g->cell), 0, g->rows - 1);
  if (mask[cy * g->cols + cx] == 1) return cy * g->cols + cx;
  double best = -1;
  double bestD = 0;
  double lastRing = maxRing;
  for (double ring = 1; ring <= lastRing; ring++) {
    for (double oy = -ring; oy <= ring; oy++) {
      const double yy = cy + oy;
      if (yy < 0 || yy >= g->rows) continue;
      const bool edgeRow = oy == -ring || oy == ring;
      for (double ox = -ring; ox <= ring; ox += edgeRow ? 1 : 2 * ring) {
        const double xx = cx + ox;
        if (xx < 0 || xx >= g->cols) continue;
        const double c = yy * g->cols + xx;
        if (mask[c] == 0) continue;
        const double dx = (xx + 0.5) * g->cell - refX;
        const double dy = (yy + 0.5) * g->cell - refY;
        const double d = dx * dx + dy * dy;
        if (best == -1 || d < bestD) {
          if (best == -1) lastRing = base::min(maxRing, ring + SNAP_EXTRA_RINGS);
          best = c;
          bestD = d;
        }
      }
    }
  }
  return best;
}

/**
 * True if every cell the segment passes through has mask = 1 (grid traversal after Amanatides and Woo).
 * Used with `open` for line of sight and with `nav` for straight walking lines.
 */
bool lineClear(base::Ref<Grid> g, base::Uint8Array mask, double x0, double y0, double x1, double y1) {
  const double cell = g->cell;
  double cx = base::floor(x0 / cell);
  double cy = base::floor(y0 / cell);
  const double ex = base::floor(x1 / cell);
  const double ey = base::floor(y1 / cell);
  if (cx < 0 || cy < 0 || cx >= g->cols || cy >= g->rows) return false;
  if (ex < 0 || ey < 0 || ex >= g->cols || ey >= g->rows) return false;
  const double dx = x1 - x0;
  const double dy = y1 - y0;
  const double stepX = dx > 0 ? 1 : dx < 0 ? -1 : 0;
  const double stepY = dy > 0 ? 1 : dy < 0 ? -1 : 0;
  double tMaxX = dx != 0 ? ((cx + (stepX > 0 ? 1 : 0)) * cell - x0) / dx : base::Infinity;
  double tMaxY = dy != 0 ? ((cy + (stepY > 0 ? 1 : 0)) * cell - y0) / dy : base::Infinity;
  const double tDeltaX = dx != 0 ? cell / base::abs(dx) : base::Infinity;
  const double tDeltaY = dy != 0 ? cell / base::abs(dy) : base::Infinity;
  // The number of cell transitions is known up front, which also bounds the loop against rounding.
  double steps = base::abs(ex - cx) + base::abs(ey - cy);
  const double cols = g->cols;
  if (mask[cy * cols + cx] == 0) return false;
  while (steps > 0) {
    if (cx == ex) {
      cy += stepY;
    } else if (cy == ey) {
      cx += stepX;
    } else if (tMaxX < tMaxY) {
      cx += stepX;
      tMaxX += tDeltaX;
    } else {
      cy += stepY;
      tMaxY += tDeltaY;
    }
    if (mask[cy * cols + cx] == 0) return false;
    steps--;
  }
  return true;
}

}  // namespace cl::sim
