// Navigation grid built from the map's walkable shapes. 0.5 m cells; a cell counts by its centre.
import type { MapData, WalkShape } from "../content/data.ts";

export const CELL = 0.5;
/** Clearance, in cells, that the routing layer keeps from walls: one cell = the Operative radius. */
const NAV_EROSION = 1;

export interface Footprint {
  x: number;
  y: number;
  r: number;
}

export interface Grid {
  cell: number;
  cols: number;
  rows: number;
  width: number;
  height: number;
  /** 1 = ground. Walls (0) block movement and line of sight. */
  open: Uint8Array;
  /** 1 = ground without a structure on it. Bodies collide with everything else. */
  free: Uint8Array;
  /** 1 = a unit centre may be routed through this cell (free, with one cell of clearance). */
  nav: Uint8Array;
  /** Connected region of each nav cell, -1 elsewhere. */
  region: Int32Array;
  regionCount: number;
  /** Cleared nav layers for enlarged Operatives (chassis > 0.5 m): up to 1.0 m and up to 1.25 m radius. */
  navMid: Uint8Array;
  regionMid: Int32Array;
  navLarge: Uint8Array;
  regionLarge: Int32Array;
  /** Cover patch id per cell, -1 for none. */
  cover: Int16Array;
}

/** Exact Euclidean clearance check matching `resolveWalls`: true where a circle of `radius` fits cleanly. */
function buildClearNav(free: Uint8Array, cols: number, rows: number, radius: number): Uint8Array {
  const out = new Uint8Array(cols * rows);
  const pad = Math.ceil(radius / CELL);
  const r2 = radius * radius - 1e-9;
  for (let cy = 0; cy < rows; cy++) {
    const y = (cy + 0.5) * CELL;
    for (let cx = 0; cx < cols; cx++) {
      if (free[cy * cols + cx] === 0) continue;
      const x = (cx + 0.5) * CELL;
      let clear = 1;
      for (let yy = cy - pad; yy <= cy + pad && clear; yy++) {
        for (let xx = cx - pad; xx <= cx + pad; xx++) {
          if (xx >= 0 && yy >= 0 && xx < cols && yy < rows && free[yy * cols + xx] === 1) continue;
          const nx = Math.max(xx * CELL, Math.min((xx + 1) * CELL, x));
          const ny = Math.max(yy * CELL, Math.min((yy + 1) * CELL, y));
          const dx = x - nx;
          const dy = y - ny;
          if (dx * dx + dy * dy < r2) {
            clear = 0;
            break;
          }
        }
      }
      out[cy * cols + cx] = clear;
    }
  }
  return out;
}

/** Returns the nav mask and connected-region map cleared for a body of `radius` metres. */
export function navMaskFor(g: Grid, radius: number): { nav: Uint8Array; region: Int32Array } {
  if (radius <= 0.55) return { nav: g.nav, region: g.region };
  if (radius <= 1.0) return { nav: g.navMid, region: g.regionMid };
  return { nav: g.navLarge, region: g.regionLarge };
}

function insideShape(s: WalkShape, x: number, y: number): boolean {
  if (s.shape === "disc") {
    const dx = x - s.x;
    const dy = y - s.y;
    return dx * dx + dy * dy <= s.r * s.r;
  }
  const vx = s.bx - s.ax;
  const vy = s.by - s.ay;
  const len2 = vx * vx + vy * vy;
  let t = len2 > 0 ? ((x - s.ax) * vx + (y - s.ay) * vy) / len2 : 0;
  t = Math.max(0, Math.min(1, t));
  const dx = x - (s.ax + vx * t);
  const dy = y - (s.ay + vy * t);
  return dx * dx + dy * dy <= s.r * s.r;
}

function shapeBounds(s: WalkShape): [number, number, number, number] {
  if (s.shape === "disc") return [s.x - s.r, s.y - s.r, s.x + s.r, s.y + s.r];
  return [Math.min(s.ax, s.bx) - s.r, Math.min(s.ay, s.by) - s.r, Math.max(s.ax, s.bx) + s.r, Math.max(s.ay, s.by) + s.r];
}

function clampInt(v: number, lo: number, hi: number): number {
  return Math.max(lo, Math.min(hi, v));
}

export function buildGrid(map: MapData, footprints: Footprint[]): Grid {
  const cols = Math.round(map.width / CELL);
  const rows = Math.round(map.height / CELL);
  const n = cols * rows;
  const open = new Uint8Array(n);
  for (const s of map.walkable) {
    const [x0, y0, x1, y1] = shapeBounds(s);
    const cx0 = clampInt(Math.floor(x0 / CELL), 0, cols - 1);
    const cx1 = clampInt(Math.floor(x1 / CELL), 0, cols - 1);
    const cy0 = clampInt(Math.floor(y0 / CELL), 0, rows - 1);
    const cy1 = clampInt(Math.floor(y1 / CELL), 0, rows - 1);
    for (let cy = cy0; cy <= cy1; cy++) {
      for (let cx = cx0; cx <= cx1; cx++) {
        if (insideShape(s, (cx + 0.5) * CELL, (cy + 0.5) * CELL)) open[cy * cols + cx] = 1;
      }
    }
  }
  const free = new Uint8Array(open);
  for (const f of footprints) {
    const cx0 = clampInt(Math.floor((f.x - f.r) / CELL), 0, cols - 1);
    const cx1 = clampInt(Math.floor((f.x + f.r) / CELL), 0, cols - 1);
    const cy0 = clampInt(Math.floor((f.y - f.r) / CELL), 0, rows - 1);
    const cy1 = clampInt(Math.floor((f.y + f.r) / CELL), 0, rows - 1);
    for (let cy = cy0; cy <= cy1; cy++) {
      for (let cx = cx0; cx <= cx1; cx++) {
        const dx = (cx + 0.5) * CELL - f.x;
        const dy = (cy + 0.5) * CELL - f.y;
        if (dx * dx + dy * dy <= f.r * f.r) free[cy * cols + cx] = 0;
      }
    }
  }
  const nav = new Uint8Array(n);
  for (let cy = NAV_EROSION; cy < rows - NAV_EROSION; cy++) {
    for (let cx = NAV_EROSION; cx < cols - NAV_EROSION; cx++) {
      let ok = 1;
      for (let oy = -NAV_EROSION; oy <= NAV_EROSION && ok; oy++) {
        for (let ox = -NAV_EROSION; ox <= NAV_EROSION; ox++) {
          if (free[(cy + oy) * cols + cx + ox] === 0) {
            ok = 0;
            break;
          }
        }
      }
      nav[cy * cols + cx] = ok;
    }
  }
  const cover = new Int16Array(n).fill(-1);
  for (const c of map.cover) {
    const cx0 = clampInt(Math.floor((c.x - c.w / 2) / CELL), 0, cols - 1);
    const cx1 = clampInt(Math.floor((c.x + c.w / 2) / CELL), 0, cols - 1);
    const cy0 = clampInt(Math.floor((c.y - c.h / 2) / CELL), 0, rows - 1);
    const cy1 = clampInt(Math.floor((c.y + c.h / 2) / CELL), 0, rows - 1);
    for (let cy = cy0; cy <= cy1; cy++) {
      for (let cx = cx0; cx <= cx1; cx++) {
        const x = (cx + 0.5) * CELL;
        const y = (cy + 0.5) * CELL;
        if (Math.abs(x - c.x) <= c.w / 2 && Math.abs(y - c.y) <= c.h / 2 && open[cy * cols + cx] === 1) {
          cover[cy * cols + cx] = c.id;
        }
      }
    }
  }
  const { region, regionCount } = labelRegions(nav, cols, rows);
  const navMid = buildClearNav(free, cols, rows, 1.0);
  const regionMid = labelRegions(navMid, cols, rows).region;
  const navLarge = buildClearNav(free, cols, rows, 1.25);
  const regionLarge = labelRegions(navLarge, cols, rows).region;
  return { cell: CELL, cols, rows, width: map.width, height: map.height, open, free, nav, region, regionCount, navMid, regionMid, navLarge, regionLarge, cover };
}

/** Flood fill over 4-connected nav cells, in row order, so that labels are stable. */
function labelRegions(nav: Uint8Array, cols: number, rows: number): { region: Int32Array; regionCount: number } {
  const region = new Int32Array(cols * rows).fill(-1);
  let count = 0;
  const stack: number[] = [];
  for (let start = 0; start < nav.length; start++) {
    if (nav[start] === 0 || region[start] !== -1) continue;
    region[start] = count;
    stack.push(start);
    while (stack.length > 0) {
      const c = stack.pop() as number;
      const cx = c % cols;
      const cy = (c - cx) / cols;
      if (cx > 0) visit(c - 1);
      if (cx < cols - 1) visit(c + 1);
      if (cy > 0) visit(c - cols);
      if (cy < rows - 1) visit(c + cols);
    }
    count++;
  }
  function visit(c: number): void {
    if (nav[c] === 1 && region[c] === -1) {
      region[c] = count;
      stack.push(c);
    }
  }
  return { region, regionCount: count };
}

/** Cell index of a point, or -1 outside the map. */
export function cellAt(g: Grid, x: number, y: number): number {
  const cx = Math.floor(x / g.cell);
  const cy = Math.floor(y / g.cell);
  if (cx < 0 || cy < 0 || cx >= g.cols || cy >= g.rows) return -1;
  return cy * g.cols + cx;
}

export function isOpen(g: Grid, x: number, y: number): boolean {
  const c = cellAt(g, x, y);
  return c >= 0 && g.open[c] === 1;
}

export function isNav(g: Grid, x: number, y: number, radius = 0.5): boolean {
  const c = cellAt(g, x, y);
  return c >= 0 && navMaskFor(g, radius).nav[c] === 1;
}

export function coverAt(g: Grid, x: number, y: number): number {
  const c = cellAt(g, x, y);
  return c >= 0 ? g.cover[c] : -1;
}

/** Rings searched beyond the first one that contains a nav cell, so that the side facing the reference wins. */
const SNAP_EXTRA_RINGS = 2;

/**
 * Nav cell near a point, searched in square rings. From the first ring that contains a nav cell and the two rings
 * after it, the cell closest to (refX, refY) wins; ties go to the lower index. The extra rings matter because the
 * grid is not centred on obstacles: the very first cell found may lie on the far side. Returns -1 if no nav cell
 * lies within maxRing cells.
 */
export function nearestNavCell(g: Grid, x: number, y: number, refX: number, refY: number, maxRing: number, mask: Uint8Array = g.nav): number {
  const cx = clampInt(Math.floor(x / g.cell), 0, g.cols - 1);
  const cy = clampInt(Math.floor(y / g.cell), 0, g.rows - 1);
  if (mask[cy * g.cols + cx] === 1) return cy * g.cols + cx;
  let best = -1;
  let bestD = 0;
  let lastRing = maxRing;
  for (let ring = 1; ring <= lastRing; ring++) {
    for (let oy = -ring; oy <= ring; oy++) {
      const yy = cy + oy;
      if (yy < 0 || yy >= g.rows) continue;
      const edgeRow = oy === -ring || oy === ring;
      for (let ox = -ring; ox <= ring; ox += edgeRow ? 1 : 2 * ring) {
        const xx = cx + ox;
        if (xx < 0 || xx >= g.cols) continue;
        const c = yy * g.cols + xx;
        if (mask[c] === 0) continue;
        const dx = (xx + 0.5) * g.cell - refX;
        const dy = (yy + 0.5) * g.cell - refY;
        const d = dx * dx + dy * dy;
        if (best === -1 || d < bestD) {
          if (best === -1) lastRing = Math.min(maxRing, ring + SNAP_EXTRA_RINGS);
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
export function lineClear(g: Grid, mask: Uint8Array, x0: number, y0: number, x1: number, y1: number): boolean {
  const cell = g.cell;
  let cx = Math.floor(x0 / cell);
  let cy = Math.floor(y0 / cell);
  const ex = Math.floor(x1 / cell);
  const ey = Math.floor(y1 / cell);
  if (cx < 0 || cy < 0 || cx >= g.cols || cy >= g.rows) return false;
  if (ex < 0 || ey < 0 || ex >= g.cols || ey >= g.rows) return false;
  const dx = x1 - x0;
  const dy = y1 - y0;
  const stepX = dx > 0 ? 1 : dx < 0 ? -1 : 0;
  const stepY = dy > 0 ? 1 : dy < 0 ? -1 : 0;
  let tMaxX = dx !== 0 ? ((cx + (stepX > 0 ? 1 : 0)) * cell - x0) / dx : Infinity;
  let tMaxY = dy !== 0 ? ((cy + (stepY > 0 ? 1 : 0)) * cell - y0) / dy : Infinity;
  const tDeltaX = dx !== 0 ? cell / Math.abs(dx) : Infinity;
  const tDeltaY = dy !== 0 ? cell / Math.abs(dy) : Infinity;
  // The number of cell transitions is known up front, which also bounds the loop against rounding.
  let steps = Math.abs(ex - cx) + Math.abs(ey - cy);
  const cols = g.cols;
  if (mask[cy * cols + cx] === 0) return false;
  while (steps > 0) {
    if (cx === ex) {
      cy += stepY;
    } else if (cy === ey) {
      cx += stepX;
    } else if (tMaxX < tMaxY) {
      cx += stepX;
      tMaxX += tDeltaX;
    } else {
      cy += stepY;
      tMaxY += tDeltaY;
    }
    if (mask[cy * cols + cx] === 0) return false;
    steps--;
  }
  return true;
}
