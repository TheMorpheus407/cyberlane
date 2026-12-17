import type { MapData } from "@cyberlane/sim";
import { ROOF_Y, WALL_DEPTH, sampleField } from "./fields.ts";
import type { Field, FloorKind } from "./fields.ts";
import { seededRandom } from "./random.ts";
import { openDrop } from "./drawnGround.ts";

/** Camp type to the part that marks its pad. */
// The native workstations already contain the wash rack, vending cabinet and battery cages.
// The salvage cage stands separately so the hoist retains its working clearance.
export const CAMP_TELL: Record<string, string> = { hounds: "camp_scrap_heap" };

export interface KitDims {
  /** width, height, length (x, y, z) in metres, and the bounding box, as in art/world/world_table.json. */
  dims: [number, number, number];
  bbox_min: [number, number, number];
  bbox_max: [number, number, number];
}

export type Layer = "floor" | "roof" | "wall" | "edge" | "cover" | "camp" | "base" | "objective" | "scenery";

export interface Placement {
  part: string;
  layer: Layer;
  /** Map position (x, y = world x, z) of the part's origin, its height above the ground, yaw (radians, three.js). */
  x: number;
  y: number;
  elev: number;
  yaw: number;
  /** Scale along the part's own axes. */
  sx: number;
  sy: number;
  sz: number;
  /** Floor tiles: their floor kind (they are clipped to it). */
  floor?: FloorKind;
  /** Looks like it blocks movement (a wall, a box, a frame): must stand outside every walkable cell. */
  solid: boolean;
  /** A solid part that may stand on walkable cells inside this circle (a body the core makes solid: the Wrecker). */
  within?: { x: number; y: number; r: number };
}

export function place(part: string, layer: Layer, x: number, y: number, yaw: number, opts: Partial<Placement> = {}): Placement {
  return { part, layer, x, y, elev: 0, yaw, sx: 1, sy: 1, sz: 1, solid: false, ...opts };
}

/** Yaw (three.js, about +Y) that turns a part's +Z towards map direction (nx, ny). */
export function yawTowards(nx: number, ny: number): number {
  return Math.atan2(nx, ny);
}

/** Map point of a part's local (x, z), scaled, turned (three.js Ry: local x -> (cos, -sin), z -> (sin, cos)), moved. */
function toMap(p: Placement, lx: number, lz: number): [number, number] {
  const c = Math.cos(p.yaw);
  const s = Math.sin(p.yaw);
  const x = lx * p.sx;
  const z = lz * p.sz;
  return [p.x + x * c + z * s, p.y - x * s + z * c];
}

/** Corners of a part's footprint on the map (its bounding box in local x, z, grown by `margin`). */
export function footprint(p: Placement, k: KitDims, margin = 0): [number, number][] {
  const x0 = k.bbox_min[0] - margin / p.sx;
  const x1 = k.bbox_max[0] + margin / p.sx;
  const z0 = k.bbox_min[2] - margin / p.sz;
  const z1 = k.bbox_max[2] + margin / p.sz;
  return [toMap(p, x0, z0), toMap(p, x1, z0), toMap(p, x1, z1), toMap(p, x0, z1)];
}

/** Sample points inside a footprint (a 5 x 5 lattice over the box). */
function footprintSamples(p: Placement, k: KitDims, margin = 0, n = 4): [number, number][] {
  const x0 = k.bbox_min[0] - margin / p.sx;
  const x1 = k.bbox_max[0] + margin / p.sx;
  const z0 = k.bbox_min[2] - margin / p.sz;
  const z1 = k.bbox_max[2] + margin / p.sz;
  const out: [number, number][] = [];
  for (let a = 0; a <= n; a++) for (let b = 0; b <= n; b++) out.push(toMap(p, x0 + ((x1 - x0) * a) / n, z0 + ((z1 - z0) * b) / n));
  return out;
}

/** Is every point of a part's footprint (and the floor its height hides to the north) on blocked ground? */
function clearOfWalkable(walk: Field, p: Placement, k: KitDims, hideNorth: number, margin = 0.15): boolean {
  for (const [x, y] of footprintSamples(p, k, margin)) {
    if (sampleField(walk, x, y) < margin) return false;
    for (let k = 1; k <= 3 && hideNorth > 0; k++) if (sampleField(walk, x, y - (hideNorth * k) / 3) < margin) return false;
  }
  return true;
}

/** Height a part hides behind it at the game camera (52 degrees since the look pass, camera.ts): 0.78 of its top above the ground. */
export function hidesNorth(elev: number, k: KitDims, sy = 1): number {
  return (elev + k.bbox_max[1] * sy) / Math.tan((52 * Math.PI) / 180);
}

/**
 * A part on the block just behind the walkable rim, seen from (cx, cy) along one of `angles`: its front faces back
 * towards (cx, cy), it stands on the roof (`elev`), its footprint and the floor its height hides lie on blocked
 * ground. The first angle that fits wins; null if none does.
 */
export function onBlockBehindRim(walk: Field, cx: number, cy: number, part: string, k: KitDims, elev: number, angles: number[]): Placement | null {
  const depth = k.bbox_max[2] - k.bbox_min[2];
  for (const ang of angles) {
    const dx = Math.cos(ang);
    const dy = Math.sin(ang);
    // Walk out to the rim.
    let r = 0;
    while (r < 40 && sampleField(walk, cx + dx * r, cy + dy * r) < 0) r += 0.1;
    if (r >= 40) continue;
    for (let extra = WALL_DEPTH * 0.6; extra < 3; extra += 0.15) {
      const d = r + extra + depth / 2;
      const p = place(part, "camp", cx + dx * d, cy + dy * d, yawTowards(-dx, -dy), { elev, solid: true });
      if (!clearOfWalkable(walk, p, k, 0)) continue;
      // What its height hides to the north must be block as well.
      if (clearOfWalkable(walk, p, k, hidesNorth(elev, k), 0.1)) return p;
      break;
    }
  }
  return null;
}

export function scenery(map: MapData, walk: Field, kit: Record<string, KitDims>, out: Placement[]): void {
  const rand = seededRandom(map.width * 1000 + map.height * 7 + map.walkable.length);
  const open = openDrop(map);
  // Roof clutter and signs on deep block, where nothing walkable is near and nothing walkable lies behind.
  const props = ["roof_ac", "roof_tank", "roof_vent"].filter((p) => p in kit);
  const signs = ["sign_bao", "sign_everrest", "sign_meridian", "sign_gloss", "sign_sirene", "sign_opaline"].filter((p) => p in kit);
  const taken: [number, number][] = [];
  const free = (x: number, y: number, r: number): boolean => taken.every(([a, b]) => Math.hypot(a - x, b - y) > r);
  const tries = Math.round((map.width * map.height) / 45);
  let signCount = 0;
  for (let k = 0; k < tries; k++) {
    const x = rand() * map.width;
    const y = rand() * map.height;
    if (sampleField(walk, x, y) < 2.2) continue;
    const sign = signs.length > 0 && signCount < 8 && rand() < 0.16;
    const part = sign ? signs[signCount % signs.length] : props[Math.floor(rand() * props.length)];
    if (!part) continue;
    if (!free(x, y, sign ? 14 : 5)) continue;
    const yaw = sign ? 0 : Math.floor(rand() * 4) * (Math.PI / 2);
    const p = place(part, "scenery", x, y, yaw, { elev: ROOF_Y, solid: true });
    // Signs need 2 m of roof behind them; everything keeps 1 m from a block edge and hides nothing walkable.
    if (!clearOfWalkable(walk, p, kit[part], hidesNorth(ROOF_Y, kit[part]) + (sign ? 2 : 0), 1.0)) continue;
    taken.push([x, y]);
    if (sign) signCount++;
    // The opening over the lower promenade, the drops beside the bases and the quay's edge stay empty; the piece still
    // counts, so the rest of the map keeps its clutter.
    const offDeck = ([a, b]: [number, number]): boolean => a < 0 || b < 0 || a > map.width || b > map.height || open(a, b);
    if (![...footprint(p, kit[part]), [x, y] as [number, number]].some(offDeck)) out.push(p);
  }
}
