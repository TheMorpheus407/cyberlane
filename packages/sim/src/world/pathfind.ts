// A* on the nav layer of the grid, followed by string pulling. Integer costs keep the search exact.
import type { Grid } from "./grid.ts";
import { lineClear, navMaskFor, nearestNavCell } from "./grid.ts";

const STRAIGHT = 10;
const DIAGONAL = 14;
/** How far (in cells) a start or goal outside the nav layer is snapped onto it. */
const START_SNAP_RINGS = 8;
const GOAL_SNAP_RINGS = 16;

/** Search buffers, reused between searches. A generation stamp makes each search independent of the last. */
export interface PathScratch {
  g: Int32Array;
  f: Int32Array;
  parent: Int32Array;
  seen: Uint32Array;
  closed: Uint32Array;
  generation: number;
  heap: number[];
  cells: number[];
}

export function createPathScratch(grid: Grid): PathScratch {
  const n = grid.cols * grid.rows;
  return {
    g: new Int32Array(n),
    f: new Int32Array(n),
    parent: new Int32Array(n),
    seen: new Uint32Array(n),
    closed: new Uint32Array(n),
    generation: 0,
    heap: [],
    cells: [],
  };
}

/** Heap order: lower f first, then the deeper node, then the lower cell index. Total, hence deterministic. */
function before(s: PathScratch, a: number, b: number): boolean {
  const fa = s.f[a];
  const fb = s.f[b];
  if (fa !== fb) return fa < fb;
  const ga = s.g[a];
  const gb = s.g[b];
  if (ga !== gb) return ga > gb;
  return a < b;
}

function heapPush(s: PathScratch, c: number): void {
  const h = s.heap;
  let i = h.length;
  h.push(c);
  while (i > 0) {
    const p = (i - 1) >> 1;
    if (!before(s, c, h[p])) break;
    h[i] = h[p];
    i = p;
  }
  h[i] = c;
}

function heapPop(s: PathScratch): number {
  const h = s.heap;
  const top = h[0];
  const last = h.pop() as number;
  const n = h.length;
  if (n > 0) {
    let i = 0;
    for (;;) {
      let child = 2 * i + 1;
      if (child >= n) break;
      if (child + 1 < n && before(s, h[child + 1], h[child])) child++;
      if (!before(s, h[child], last)) break;
      h[i] = h[child];
      i = child;
    }
    h[i] = last;
  }
  return top;
}

function octile(cols: number, a: number, b: number): number {
  const ax = a % cols;
  const bx = b % cols;
  const dx = Math.abs(ax - bx);
  const dy = Math.abs((a - ax) / cols - (b - bx) / cols);
  return STRAIGHT * (dx + dy) + (DIAGONAL - 2 * STRAIGHT) * Math.min(dx, dy);
}

/** Cell path from start to goal (both nav cells) into s.cells, goal first. Returns false if unreachable. */
function search(grid: Grid, s: PathScratch, start: number, goal: number, nav: Uint8Array, region: Int32Array): boolean {
  if (region[start] !== region[goal]) return false;
  const cols = grid.cols;
  s.generation++;
  const gen = s.generation;
  s.heap.length = 0;
  s.g[start] = 0;
  s.f[start] = octile(cols, start, goal);
  s.parent[start] = -1;
  s.seen[start] = gen;
  heapPush(s, start);
  while (s.heap.length > 0) {
    const cur = heapPop(s);
    if (s.closed[cur] === gen) continue;
    s.closed[cur] = gen;
    if (cur === goal) {
      s.cells.length = 0;
      for (let c = cur; c !== -1; c = s.parent[c]) s.cells.push(c);
      return true;
    }
    const gCur = s.g[cur];
    // Nav cells never touch the map border (erosion), so the eight neighbours always exist.
    for (let oy = -1; oy <= 1; oy++) {
      for (let ox = -1; ox <= 1; ox++) {
        if (ox === 0 && oy === 0) continue;
        const nb = cur + oy * cols + ox;
        if (nav[nb] === 0 || s.closed[nb] === gen) continue;
        const diagonal = ox !== 0 && oy !== 0;
        if (diagonal && (nav[cur + ox] === 0 || nav[cur + oy * cols] === 0)) continue;
        const g = gCur + (diagonal ? DIAGONAL : STRAIGHT);
        if (s.seen[nb] === gen && g >= s.g[nb]) continue;
        s.seen[nb] = gen;
        s.g[nb] = g;
        s.f[nb] = g + octile(cols, nb, goal);
        s.parent[nb] = cur;
        heapPush(s, nb);
      }
    }
  }
  return false;
}

/**
 * Path from (sx, sy) to (gx, gy) as flat x, y pairs, without the start point. Start and goal are snapped onto the
 * nav layer if needed (the goal towards the start, so that a target inside a structure is approached from the
 * near side). Returns null if there is no route.
 */
export function findPath(grid: Grid, s: PathScratch, sx: number, sy: number, gx: number, gy: number, radius = 0.5): number[] | null {
  const cell = grid.cell;
  const cols = grid.cols;
  const { nav, region } = navMaskFor(grid, radius);
  const start = nearestNavCell(grid, sx, sy, gx, gy, START_SNAP_RINGS, nav);
  const goal = nearestNavCell(grid, gx, gy, sx, sy, GOAL_SNAP_RINGS, nav);
  if (start === -1 || goal === -1) return null;
  const startExact = Math.floor(sx / cell) + Math.floor(sy / cell) * cols === start;
  const goalExact = Math.floor(gx / cell) + Math.floor(gy / cell) * cols === goal;
  const goalCx = goal % cols;
  const endX = goalExact ? gx : (goalCx + 0.5) * cell;
  const endY = goalExact ? gy : ((goal - goalCx) / cols + 0.5) * cell;
  if (startExact && lineClear(grid, nav, sx, sy, endX, endY)) return [endX, endY];
  if (!search(grid, s, start, goal, nav, region)) return null;

  // s.cells holds the route goal first. Walk it start to goal and keep only the corners that are needed.
  const cells = s.cells;
  const out: number[] = [];
  let ax = sx;
  let ay = sy;
  let i = cells.length - 1;
  if (!startExact) {
    const c = cells[i];
    const cx = c % cols;
    ax = (cx + 0.5) * cell;
    ay = ((c - cx) / cols + 0.5) * cell;
    out.push(ax, ay);
  }
  while (i > 0) {
    // Furthest cell that can be reached from the anchor in a straight nav line.
    let k = i - 1;
    while (k > 0) {
      const c = cells[k - 1];
      const cx = c % cols;
      if (!lineClear(grid, nav, ax, ay, (cx + 0.5) * cell, ((c - cx) / cols + 0.5) * cell)) break;
      k--;
    }
    const c = cells[k];
    const cx = c % cols;
    ax = (cx + 0.5) * cell;
    ay = ((c - cx) / cols + 0.5) * cell;
    out.push(ax, ay);
    i = k;
  }
  if (out.length >= 2) {
    out[out.length - 2] = endX;
    out[out.length - 1] = endY;
  } else {
    out.push(endX, endY);
  }
  return out;
}

/** Length of a flat path starting at (sx, sy). */
export function pathLength(sx: number, sy: number, path: number[]): number {
  let len = 0;
  let px = sx;
  let py = sy;
  for (let i = 0; i < path.length; i += 2) {
    const dx = path[i] - px;
    const dy = path[i + 1] - py;
    len += Math.sqrt(dx * dx + dy * dy);
    px = path[i];
    py = path[i + 1];
  }
  return len;
}
