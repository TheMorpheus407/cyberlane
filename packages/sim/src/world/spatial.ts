// Uniform bucket index over the bodies on the map. Rebuilt from the entity list; holds no state of its own.
import type { Entity } from "../types.ts";

const BUCKET = 8;

export interface SpatialIndex {
  size: number;
  cols: number;
  rows: number;
  // Bucket contents are buckets[i][0 .. counts[i] - 1]. The arrays only ever grow; a rebuild resets the counts.
  buckets: Entity[][];
  counts: Int32Array;
}

export function createSpatialIndex(width: number, height: number): SpatialIndex {
  const cols = Math.max(1, Math.ceil(width / BUCKET));
  const rows = Math.max(1, Math.ceil(height / BUCKET));
  const buckets: Entity[][] = [];
  for (let i = 0; i < cols * rows; i++) buckets.push([]);
  return { size: BUCKET, cols, rows, buckets, counts: new Int32Array(cols * rows) };
}

/** Bodies are living operatives, drones, structures and neutrals. Insertion follows id order. */
export function rebuildSpatialIndex(index: SpatialIndex, entities: Entity[]): void {
  const buckets = index.buckets;
  const counts = index.counts;
  for (let b = 0; b < buckets.length; b++) {
    if (counts[b] > 0) {
      buckets[b].length = 0;
      counts[b] = 0;
    }
  }
  for (let i = 0; i < entities.length; i++) {
    const e = entities[i];
    if (!e.alive || e.removed || e.kind === "projectile" || e.kind === "pickup" || e.kind === "zone") continue;
    const b = bucketOf(index, e.x, e.y);
    buckets[b][counts[b]++] = e;
  }
}

export function bucketCol(index: SpatialIndex, x: number): number {
  const c = Math.floor(x / index.size);
  return c < 0 ? 0 : c >= index.cols ? index.cols - 1 : c;
}

export function bucketRow(index: SpatialIndex, y: number): number {
  const r = Math.floor(y / index.size);
  return r < 0 ? 0 : r >= index.rows ? index.rows - 1 : r;
}

function bucketOf(index: SpatialIndex, x: number, y: number): number {
  return bucketRow(index, y) * index.cols + bucketCol(index, x);
}

/** Collects the bodies whose centre lies within `radius` of the point, in bucket order. */
export function queryRadius(index: SpatialIndex, x: number, y: number, radius: number, out: Entity[]): Entity[] {
  out.length = 0;
  const c0 = bucketCol(index, x - radius);
  const c1 = bucketCol(index, x + radius);
  const r0 = bucketRow(index, y - radius);
  const r1 = bucketRow(index, y + radius);
  const r2 = radius * radius;
  for (let r = r0; r <= r1; r++) {
    for (let c = c0; c <= c1; c++) {
      const bucket = index.buckets[r * index.cols + c];
      const n = index.counts[r * index.cols + c];
      for (let i = 0; i < n; i++) {
        const e = bucket[i];
        const dx = e.x - x;
        const dy = e.y - y;
        if (dx * dx + dy * dy <= r2) out.push(e);
      }
    }
  }
  return out;
}
