import { buildGrid, type Grid, type MapData } from "@cyberlane/sim";
import { footprint, type KitDims, type Placement } from "./placements.ts";
import type { StreetVolume } from "./shopPlan.ts";

export type SceneryGrid = Pick<Grid, "cell" | "cols" | "rows" | "open" | "nav">;
type Volume = Pick<StreetVolume, "x" | "y" | "width" | "depth" | "yaw">;

type SurveyedGrid = SceneryGrid & Pick<Grid, "cover">;
const grids = new WeakMap<MapData, SurveyedGrid>();
export function sceneryGrid(map: MapData): SurveyedGrid {
  let grid = grids.get(map);
  if (!grid) {
    // A destroyed tower must never become a loophole for permanent scenery on its plot.
    const { cols, rows, cell, open, nav, cover } = buildGrid(map, []);
    grid = { cols, rows, cell, open, nav, cover };
    grids.set(map, grid);
  }
  return grid;
}

export function kitVolume(p: Placement, k: KitDims): StreetVolume {
  const [a, , b] = footprint(p, k);
  return {
    x: (a[0] + b[0]) / 2, y: (a[1] + b[1]) / 2, yaw: p.yaw,
    width: (k.bbox_max[0] - k.bbox_min[0]) * p.sx, depth: (k.bbox_max[2] - k.bbox_min[2]) * p.sz,
    height: p.elev + k.bbox_max[1] * p.sy,
  };
}

/** Positive-area intersection of a rotated footprint with complete core grid squares, including thin edge slivers. */
export function occupiedCells(grid: SceneryGrid, v: Volume, layer: "open" | "nav" = "open"): number[] {
  const cells: number[] = [];
  const { cell, cols, rows } = grid;
  const c = Math.cos(v.yaw), s = Math.sin(v.yaw);
  const w = v.width / 2, d = v.depth / 2;
  const extentX = Math.abs(c) * w + Math.abs(s) * d;
  const extentY = Math.abs(s) * w + Math.abs(c) * d;
  const left = Math.max(0, Math.floor((v.x - extentX) / cell));
  const right = Math.min(cols, Math.ceil((v.x + extentX) / cell));
  const top = Math.max(0, Math.floor((v.y - extentY) / cell));
  const bottom = Math.min(rows, Math.ceil((v.y + extentY) / cell));
  const localPad = cell * 0.5 * (Math.abs(c) + Math.abs(s));
  // The index range tests the world axes. The remaining two tests are the box's local axes.
  for (let row = top; row < bottom; row++) {
    const dy = (row + 0.5) * cell - v.y;
    for (let col = left; col < right; col++) {
      const i = row * cols + col;
      if (!grid[layer][i]) continue;
      const dx = (col + 0.5) * cell - v.x;
      if (Math.abs(c * dx - s * dy) < w + localPad - 1e-9 &&
          Math.abs(s * dx + c * dy) < d + localPad - 1e-9) cells.push(i);
    }
  }
  return cells;
}

/** Preserve proportions and heading. Prefer the original plot, then nearby sites in increasing radius. */
export function fitSolid<T extends Volume>(grid: SceneryGrid, v: T, maxTravel: number, permitted: (b: T) => boolean = () => true): T | null {
  const fits = (b: T): boolean => permitted(b) && occupiedCells(grid, b).length === 0;
  if (fits(v)) return v;
  for (let r = grid.cell; r <= maxTravel; r += grid.cell) {
    const steps = Math.ceil(2 * Math.PI * r / grid.cell);
    for (let k = 0; k < steps; k++) {
      const angle = v.yaw + Math.PI + k * 2 * Math.PI / steps;
      const moved = { ...v, x: v.x + r * Math.sin(angle), y: v.y + r * Math.cos(angle) };
      if (fits(moved)) return moved;
    }
  }
  return null;
}

/** Narrow peninsulas can taper to less than a navigation cell. Keep their coping on the blocked bank. */
export function fitWall(grid: SceneryGrid, p: Placement, dims: KitDims): Placement | null {
  const v = kitVolume(p, dims);
  if (!occupiedCells(grid, v, "nav").length) return p;
  const normal = p.yaw + (p.part.startsWith("wall_corner") ? Math.PI / 4 : 0);
  for (let step = 1; step <= 16; step++) {
    const dx = -Math.sin(normal) * step / 20, dy = -Math.cos(normal) * step / 20;
    if (!occupiedCells(grid, { ...v, x: v.x + dx, y: v.y + dy }, "nav").length) {
      return { ...p, x: p.x + dx, y: p.y + dy };
    }
  }
  return null;
}
