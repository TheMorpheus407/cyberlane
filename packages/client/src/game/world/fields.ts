import type { MapData, WalkShape } from "@cyberlane/sim";

/** Sample spacing of the walkable field (metres) and the clamp of its distances (stored as bytes over +-RANGE). */
export const FIELD_STEP = 0.25;
export const FIELD_RANGE = 2.5;
/** Sample spacing of the floor-kind field. */
export const CLASS_STEP = 0.5;
/** Height of a building block with its parapet, the roof under the parapet, depth of a block edge module. */
export const BLOCK_HEIGHT = 1.0;
export const ROOF_Y = 0.895;
export const WALL_DEPTH = 0.6;
/** Pixel clips of the kit shader (metres of walkable distance): floors end, roofs start, walls are cut. */
export const CLIP = { floorMax: 0.02, roofMin: 0.05, wallMin: -0.08 } as const;

/** The four floors of the kit; `pit` (Relay, Wrecker) takes the trench floor, links and pockets the alley floor. */
export const FLOOR_KINDS = ["lane", "alley", "trench", "base"] as const;
export type FloorKind = (typeof FLOOR_KINDS)[number];
export const FLOOR_PART: Record<FloorKind, string> = { lane: "ground_lane_4m", alley: "ground_alley_4m", trench: "ground_trench_4m", base: "ground_base_4m" };
export const TAG_KIND: Record<string, FloorKind> = { lane: "lane", alley: "alley", pocket: "alley", link: "alley", trench: "trench", pit: "trench", base: "base" };
/** Higher wins where shapes overlap (the graybox's paint order). */
const KIND_RANK: Record<FloorKind, number> = { alley: 0, trench: 1, lane: 2, base: 3 };

export interface Field {
  cols: number;
  rows: number;
  step: number;
  range: number;
  /** Signed distance to the walkable area at sample centres; negative inside, clamped to +-range. */
  d: Float32Array;
}

export function shapeDistance(s: WalkShape, x: number, y: number): number {
  if (s.shape === "disc") return Math.hypot(x - s.x, y - s.y) - s.r;
  const vx = s.bx - s.ax;
  const vy = s.by - s.ay;
  const len2 = vx * vx + vy * vy;
  const t = len2 > 0 ? Math.max(0, Math.min(1, ((x - s.ax) * vx + (y - s.ay) * vy) / len2)) : 0;
  return Math.hypot(x - (s.ax + vx * t), y - (s.ay + vy * t)) - s.r;
}

function bounds(s: WalkShape): [number, number, number, number] {
  if (s.shape === "disc") return [s.x - s.r, s.y - s.r, s.x + s.r, s.y + s.r];
  return [Math.min(s.ax, s.bx) - s.r, Math.min(s.ay, s.by) - s.r, Math.max(s.ax, s.bx) + s.r, Math.max(s.ay, s.by) + s.r];
}

/** Minimum signed distance over `shapes` on a grid of `step`, clamped to +-range (only near each shape is evaluated). */
function minField(shapes: WalkShape[], width: number, height: number, step: number, range: number): Field {
  const cols = Math.round(width / step);
  const rows = Math.round(height / step);
  const d = new Float32Array(cols * rows).fill(range);
  for (const s of shapes) {
    const [x0, y0, x1, y1] = bounds(s);
    const i0 = Math.max(0, Math.floor((x0 - range) / step));
    const i1 = Math.min(cols - 1, Math.ceil((x1 + range) / step));
    const j0 = Math.max(0, Math.floor((y0 - range) / step));
    const j1 = Math.min(rows - 1, Math.ceil((y1 + range) / step));
    for (let j = j0; j <= j1; j++) {
      const y = (j + 0.5) * step;
      for (let i = i0; i <= i1; i++) {
        const v = shapeDistance(s, (i + 0.5) * step, y);
        const k = j * cols + i;
        if (v < d[k]) d[k] = Math.max(-range, v);
      }
    }
  }
  return { cols, rows, step, range, d };
}

export function walkField(map: MapData, step = FIELD_STEP, range = FIELD_RANGE): Field {
  return minField(map.walkable, map.width, map.height, step, range);
}

/** The area each floor kind shows on: its shapes minus the shapes of higher rank (max of the two distances). */
export function kindFields(map: MapData, step = CLASS_STEP, range = FIELD_RANGE): Record<FloorKind, Field> {
  const out = {} as Record<FloorKind, Field>;
  for (const kind of FLOOR_KINDS) {
    const own = minField(
      map.walkable.filter((s) => TAG_KIND[s.tag] === kind),
      map.width,
      map.height,
      step,
      range,
    );
    const above = minField(
      map.walkable.filter((s) => KIND_RANK[TAG_KIND[s.tag] ?? "alley"] > KIND_RANK[kind]),
      map.width,
      map.height,
      step,
      range,
    );
    for (let i = 0; i < own.d.length; i++) own.d[i] = Math.max(own.d[i], -above.d[i]);
    out[kind] = own;
  }
  return out;
}

/** Bilinear sample of a field at a point (outside: +range). */
export function sampleField(f: Field, x: number, y: number): number {
  const fx = x / f.step - 0.5;
  const fy = y / f.step - 0.5;
  const i = Math.floor(fx);
  const j = Math.floor(fy);
  const tx = fx - i;
  const ty = fy - j;
  const at = (a: number, b: number): number => (a < 0 || b < 0 || a >= f.cols || b >= f.rows ? f.range : f.d[b * f.cols + a]);
  const top = at(i, j) * (1 - tx) + at(i + 1, j) * tx;
  const bottom = at(i, j + 1) * (1 - tx) + at(i + 1, j + 1) * tx;
  return top * (1 - ty) + bottom * ty;
}

/** Independently filtered material masks can all miss a sharp seam inside the finer walk contour. */
export function floorMaterialAt(walkDistance: number, kinds: Record<FloorKind,Field>, x: number, y: number): FloorKind | undefined {
  if (walkDistance >= CLIP.floorMax) return undefined;
  let best: FloorKind | undefined, nearest = Infinity;
  for (const kind of FLOOR_KINDS) {
    const distance = sampleField(kinds[kind],x,y);
    if (distance < nearest || (distance === nearest && best && KIND_RANK[kind] > KIND_RANK[best])) {
      best=kind;
      nearest=distance;
    }
  }
  return nearest < 0 || walkDistance < 0 ? best : undefined;
}

/** The field as the bytes of the texture the shaders sample (0 = -range, 255 = +range). */
export function fieldBytes(f: Field): Uint8Array {
  const out = new Uint8Array(f.d.length);
  for (let i = 0; i < out.length; i++) out[i] = Math.round(((f.d[i] + f.range) / (2 * f.range)) * 255);
  return out;
}

/** A field rebuilt from its texture bytes: what the GPU samples (8-bit quantised, then bilinear). */
export function fieldFromBytes(bytes: Uint8Array, like: Field, stride = 1, channel = 0): Field {
  const d = new Float32Array(like.cols * like.rows);
  for (let i = 0; i < d.length; i++) d[i] = (bytes[i * stride + channel] / 255) * 2 * like.range - like.range;
  return { ...like, d };
}

/** The exact signed distance to the walkable area at a point (all shapes). */
export function exactDistance(map: MapData, x: number, y: number): number {
  let best = Infinity;
  for (const s of map.walkable) best = Math.min(best, shapeDistance(s, x, y));
  return best;
}
