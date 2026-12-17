// The built map against the core's navigation data: does what looks walkable equal what is walkable? Pure, run by
// test/worldPlan.test.ts on both maps. Every check evaluates what the shaders draw (the fields as 8-bit textures,
// sampled bilinearly, and the pixel clips of the kit shader), not the placements' intentions.
//
// At every 0.5 m cell centre of the core's grid:
// - an open cell must show floor (a tile of its floor kind is there and the floor clip lets it through) and no roof,
//   and no wall body may cover it;
// - a blocked cell must not show floor;
// - every solid part (camp tell, terminal, cradle, facade, sign, roof clutter) must stand on blocked cells only;
// - cover cells must carry grass, grass must stand on cover cells.
// Along the contour every 0.25 m: a wall module's front must stand there.
// "Band" counts are cells whose centre is within 0.1 m of the walkable edge, where a cell is open or blocked by a
// hair's breadth and the 8-bit field cannot decide (reported, not failures).
import type { Grid, MapData } from "@cyberlane/sim";
import type { FloorKind, KitDims, Placement, WorldPlan } from "./worldPlan.ts";
import { CLIP, exactDistance, FLOOR_KINDS, fieldBytes, fieldFromBytes, floorMaterialAt, footprint, sampleField } from "./worldPlan.ts";

export interface CheckResult {
  cells: number;
  openCells: number;
  blockedCells: number;
  /** Open cells without a visible floor, open cells under a visible roof or wall, blocked cells with visible floor. */
  openWithoutFloor: number;
  openUnderRoof: number;
  openUnderWall: number;
  blockedWithFloor: number;
  /** The same in the 0.1 m band at the edge (not failures). */
  band: { openWithoutFloor: number; openUnderRoof: number; openUnderWall: number; blockedWithFloor: number };
  /** Solid parts standing on an open cell: part, x, y. */
  solidOnOpen: { part: string; x: number; y: number }[];
  solidParts: number;
  /** Share of contour points with a wall front, and the largest gap (metres). */
  contourCovered: number;
  contourPoints: number;
  /** Cover cells without grass, grass on cells that are no cover. */
  coverWithoutGrass: number;
  coverCells: number;
  grassOffCover: number;
  /** Largest difference between the drawn (8-bit) field and the exact distance within 0.5 m of the edge, metres. */
  fieldError: number;
  placements: Record<string, number>;
}

function inside(poly: [number, number][], x: number, y: number): boolean {
  let c = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, yi] = poly[i];
    const [xj, yj] = poly[j];
    if (yi > y !== yj > y && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) c = !c;
  }
  return c;
}

export function checkPlan(map: MapData, grid: Grid, plan: WorldPlan, kit: Record<string, KitDims>): CheckResult {
  // What the GPU samples.
  const walk = fieldFromBytes(fieldBytes(plan.walk), plan.walk);
  const kinds = {} as Record<FloorKind, typeof walk>;
  for (const k of FLOOR_KINDS) kinds[k] = fieldFromBytes(fieldBytes(plan.kinds[k]), plan.kinds[k]);

  const T = 4;
  const tiles = new Map<string, Set<FloorKind>>();
  const roofs = new Set<string>();
  const key = (x: number, y: number): string => `${Math.floor(x / T)},${Math.floor(y / T)}`;
  // Spatial buckets of wall bodies and solid parts (2 m).
  const B = 2;
  const walls = new Map<string, [number, number][][]>();
  const bkey = (x: number, y: number): string => `${Math.floor(x / B)},${Math.floor(y / B)}`;
  const grass: Placement[] = [];
  const counts: Record<string, number> = {};
  const solids: Placement[] = [];
  const fronts: { ax: number; ay: number; bx: number; by: number }[] = [];
  for (const p of plan.placements) {
    counts[p.part] = (counts[p.part] ?? 0) + 1;
    if (p.layer === "floor" && p.floor) {
      const k = key(p.x, p.y);
      const set = tiles.get(k) ?? new Set<FloorKind>();
      set.add(p.floor);
      tiles.set(k, set);
    } else if (p.part === "roof_4m") {
      roofs.add(key(p.x, p.y));
    } else if (p.layer === "wall") {
      // The module's body from its bounding box (origin on the front edge, the block at -z).
      const corner = p.part.startsWith("wall_corner");
      const pts = footprint(p, kit[p.part]);
      const hw = (kit[p.part].bbox_max[0] * p.sx);
      const c = Math.cos(p.yaw);
      const s = Math.sin(p.yaw);
      const xs = pts.map((q) => q[0]);
      const ys = pts.map((q) => q[1]);
      for (let bx = Math.floor(Math.min(...xs) / B); bx <= Math.floor(Math.max(...xs) / B); bx++) {
        for (let by = Math.floor(Math.min(...ys) / B); by <= Math.floor(Math.max(...ys) / B); by++) {
          const k = `${bx},${by}`;
          const list = walls.get(k) ?? [];
          list.push(pts);
          walls.set(k, list);
        }
      }
      if (!corner) fronts.push({ ax: p.x - hw * c, ay: p.y + hw * s, bx: p.x + hw * c, by: p.y - hw * s });
    } else if (p.part === "cover_grass_1m") {
      grass.push(p);
    }
    if (p.solid && p.layer !== "wall") solids.push(p);
  }

  const r: CheckResult = {
    cells: grid.cols * grid.rows,
    openCells: 0,
    blockedCells: 0,
    openWithoutFloor: 0,
    openUnderRoof: 0,
    openUnderWall: 0,
    blockedWithFloor: 0,
    band: { openWithoutFloor: 0, openUnderRoof: 0, openUnderWall: 0, blockedWithFloor: 0 },
    solidOnOpen: [],
    solidParts: solids.length,
    contourCovered: 0,
    contourPoints: 0,
    coverWithoutGrass: 0,
    coverCells: 0,
    grassOffCover: 0,
    fieldError: 0,
    placements: counts,
  };
  const grassBuckets = new Map<string, Placement[]>();
  for (const g of grass) {
    const k = bkey(g.x, g.y);
    const list = grassBuckets.get(k) ?? [];
    list.push(g);
    grassBuckets.set(k, list);
  }
  for (let cy = 0; cy < grid.rows; cy++) {
    for (let cx = 0; cx < grid.cols; cx++) {
      const x = (cx + 0.5) * grid.cell;
      const y = (cy + 0.5) * grid.cell;
      const c = cy * grid.cols + cx;
      const open = grid.open[c] === 1;
      const exact = exactDistance(map, x, y);
      const inBand = Math.abs(exact) < 0.1;
      const d = sampleField(walk, x, y);
      if (Math.abs(exact) < 0.5) r.fieldError = Math.max(r.fieldError, Math.abs(d - Math.max(-walk.range, Math.min(walk.range, exact))));
      const set = tiles.get(key(x, y));
      const material = floorMaterialAt(d,kinds,x,y);
      const floor = material !== undefined && set?.has(material) === true;
      const roof = roofs.has(key(x, y)) && d >= CLIP.roofMin;
      let wall = false;
      if (d >= CLIP.wallMin) for (const poly of walls.get(bkey(x, y)) ?? []) if (inside(poly, x, y)) wall = true;
      if (open) {
        r.openCells++;
        const add = (k: "openWithoutFloor" | "openUnderRoof" | "openUnderWall"): void => {
          if (inBand) r.band[k]++;
          else r[k]++;
        };
        if (!floor) add("openWithoutFloor");
        if (roof) add("openUnderRoof");
        if (wall) add("openUnderWall");
      } else {
        r.blockedCells++;
        if (floor) {
          if (inBand) r.band.blockedWithFloor++;
          else r.blockedWithFloor++;
        }
      }
      if (grid.cover[c] >= 0) {
        r.coverCells++;
        let covered = false;
        for (let ox = -1; ox <= 1 && !covered; ox++) {
          for (let oy = -1; oy <= 1 && !covered; oy++) {
            for (const g of grassBuckets.get(bkey(x + ox * B, y + oy * B)) ?? []) {
              // The square a grass tile stands for (its scale is the cell it fills, turned in steps of 90 degrees).
              const turned = Math.abs(Math.sin(g.yaw)) > 0.5;
              const hx = (turned ? g.sz : g.sx) / 2 + 0.01;
              const hy = (turned ? g.sx : g.sz) / 2 + 0.01;
              if (Math.abs(x - g.x) <= hx && Math.abs(y - g.y) <= hy) covered = true;
            }
          }
        }
        if (!covered) r.coverWithoutGrass++;
      }
    }
  }
  // Grass that stands on an open cell outside every cover patch would look like a hiding place that is none.
  for (const g of grass) {
    const c = Math.floor(g.y / grid.cell) * grid.cols + Math.floor(g.x / grid.cell);
    if (grid.open[c] === 1 && grid.cover[c] < 0) r.grassOffCover++;
  }
  // Solid parts: every cell under the footprint must be blocked.
  for (const p of solids) {
    const poly = footprint(p, kit[p.part]);
    const xs = poly.map((q) => q[0]);
    const ys = poly.map((q) => q[1]);
    let bad: { x: number; y: number } | null = null;
    for (let cx = Math.max(0, Math.floor(Math.min(...xs) / grid.cell)); cx <= Math.min(grid.cols - 1, Math.floor(Math.max(...xs) / grid.cell)) && !bad; cx++) {
      for (let cy = Math.max(0, Math.floor(Math.min(...ys) / grid.cell)); cy <= Math.min(grid.rows - 1, Math.floor(Math.max(...ys) / grid.cell)); cy++) {
        const x = (cx + 0.5) * grid.cell;
        const y = (cy + 0.5) * grid.cell;
        const allowed = p.within !== undefined && Math.hypot(x - p.within.x, y - p.within.y) <= p.within.r;
        if (grid.open[cy * grid.cols + cx] === 1 && !allowed && inside(poly, x, y)) {
          bad = { x, y };
          break;
        }
      }
    }
    if (bad) r.solidOnOpen.push({ part: p.part, x: Number(p.x.toFixed(2)), y: Number(p.y.toFixed(2)) });
  }
  // Contour coverage by wall fronts.
  const frontBuckets = new Map<string, typeof fronts>();
  for (const f of fronts) {
    for (const [x, y] of [
      [f.ax, f.ay],
      [f.bx, f.by],
      [(f.ax + f.bx) / 2, (f.ay + f.by) / 2],
    ]) {
      const k = bkey(x, y);
      const list = frontBuckets.get(k) ?? [];
      if (!list.includes(f)) list.push(f);
      frontBuckets.set(k, list);
    }
  }
  let covered = 0;
  let points = 0;
  for (const loop of plan.loops) {
    const n = loop.length / 2;
    for (let k = 0; k < n; k++) {
      const ax = loop[k * 2];
      const ay = loop[k * 2 + 1];
      const bx = loop[((k + 1) % n) * 2];
      const by = loop[((k + 1) % n) * 2 + 1];
      const len = Math.hypot(bx - ax, by - ay);
      const steps = Math.max(1, Math.ceil(len / 0.25));
      for (let q = 0; q < steps; q++) {
        const x = ax + ((bx - ax) * (q + 0.5)) / steps;
        const y = ay + ((by - ay) * (q + 0.5)) / steps;
        points++;
        let ok = false;
        for (let ox = -1; ox <= 1 && !ok; ox++) {
          for (let oy = -1; oy <= 1 && !ok; oy++) {
            for (const f of frontBuckets.get(bkey(x + ox * B, y + oy * B)) ?? []) {
              const vx = f.bx - f.ax;
              const vy = f.by - f.ay;
              const l2 = vx * vx + vy * vy;
              const t = ((x - f.ax) * vx + (y - f.ay) * vy) / l2;
              if (t < -0.02 || t > 1.02) continue;
              const px = f.ax + vx * t;
              const py = f.ay + vy * t;
              if (Math.hypot(px - x, py - y) < 0.12) {
                ok = true;
                break;
              }
            }
          }
        }
        if (ok) covered++;
      }
    }
  }
  r.contourPoints = points;
  r.contourCovered = points > 0 ? covered / points : 1;
  return r;
}
