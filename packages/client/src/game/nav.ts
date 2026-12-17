// Client-side navigation for predicting the own Operative. It uses the core's own grid and path search (pure
// functions of the map), so the predicted route is the route the server will plan. The two adjustments the
// server makes on top (mirrored search for team B, bending the last leg for a nearby new goal) are copied from
// packages/sim/src/systems/movement.ts and must follow it.
import type { BalanceData, Grid, MapData, TeamName } from "@cyberlane/sim";
import { buildGrid, cellAt, coverAt, createPathScratch, findPath, lineClear, navMaskFor, nearestNavCell } from "@cyberlane/sim";

const RETARGET_RADIUS = 3;

export class Nav {
  readonly grid: Grid;
  private readonly scratch: ReturnType<typeof createPathScratch>;
  private readonly mirrored: boolean;

  constructor(map: MapData, balance: BalanceData, team: TeamName) {
    const footprints = map.structures.map((s) => ({ x: s.x, y: s.y, r: balance.structures[s.kind].radius }));
    this.grid = buildGrid(map, footprints);
    this.scratch = createPathScratch(this.grid);
    this.mirrored = team === "B";
  }

  isOpen(x: number, y: number): boolean {
    const c = cellAt(this.grid, x, y);
    return c >= 0 && this.grid.open[c] === 1;
  }

  cover(x: number, y: number): number {
    return coverAt(this.grid, x, y);
  }

  lineOfSight(ax: number, ay: number, bx: number, by: number): boolean {
    return lineClear(this.grid, this.grid.open, ax, ay, bx, by);
  }

  /** The route the server plans from (sx, sy) to the goal, as flat x, y pairs; null if it would refuse. */
  path(sx: number, sy: number, gx: number, gy: number, radius = 0.5): number[] | null {
    const g = this.grid;
    const x = Math.max(0, Math.min(g.width - 0.001, gx));
    const y = Math.max(0, Math.min(g.height - 0.001, gy));
    return (this.mirrored ? this.mirroredPath(sx, sy, x, y, radius) : null) ?? findPath(g, this.scratch, sx, sy, x, y, radius);
  }

  /**
   * Like the server's retarget: a goal within 3 m of the current route's end keeps the route and bends its last
   * leg, if that leg is walkable. Returns the new route or null.
   */
  retarget(path: number[], idx: number, px: number, py: number, gx: number, gy: number, radius = 0.5): number[] | null {
    const n = path.length;
    if (idx >= n || n < 2) return null;
    const dx = gx - path[n - 2];
    const dy = gy - path[n - 1];
    if (dx * dx + dy * dy > RETARGET_RADIUS * RETARGET_RADIUS) return null;
    const fromLast = idx <= n - 4;
    const ax = fromLast ? path[n - 4] : px;
    const ay = fromLast ? path[n - 3] : py;
    if (!lineClear(this.grid, navMaskFor(this.grid, radius).nav, ax, ay, gx, gy)) return null;
    const out = path.slice();
    out[n - 2] = gx;
    out[n - 1] = gy;
    return out;
  }

  /**
   * A point the server will route to, near (x, y): the point itself if a route exists, else the centre of the
   * nearest routable cell. A click on a wall then walks to the wall's edge instead of doing nothing.
   */
  reachable(fromX: number, fromY: number, x: number, y: number, radius = 0.5): { x: number; y: number } | null {
    if (this.path(fromX, fromY, x, y, radius)) return { x, y };
    const c = nearestNavCell(this.grid, x, y, fromX, fromY, 120, navMaskFor(this.grid, radius).nav);
    if (c === -1) return null;
    const cx = c % this.grid.cols;
    const p = { x: (cx + 0.5) * this.grid.cell, y: ((c - cx) / this.grid.cols + 0.5) * this.grid.cell };
    return this.path(fromX, fromY, p.x, p.y, radius) ? p : null;
  }

  private mirroredPath(sx: number, sy: number, gx: number, gy: number, radius: number): number[] | null {
    const g = this.grid;
    const path = findPath(g, this.scratch, g.width - sx, sy, g.width - gx, gy, radius);
    if (!path) return null;
    const mask = radius <= 0.55 ? g.free : navMaskFor(g, radius).nav;
    let px = sx;
    let py = sy;
    for (let i = 0; i < path.length; i += 2) {
      path[i] = g.width - path[i];
      if (!lineClear(g, mask, px, py, path[i], path[i + 1])) return null;
      px = path[i];
      py = path[i + 1];
    }
    return path;
  }
}
