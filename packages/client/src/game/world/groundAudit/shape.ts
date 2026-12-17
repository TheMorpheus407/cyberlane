// What the ground audit needs to know of a delivered model, in its own space: bounds, the points it stands on, and
// the pieces of geometry that hang in the air with nothing under or beside them (a lantern head without its pole).
export type Vec3 = [number, number, number];

export interface Piece {
  min: Vec3;
  max: Vec3;
  vertices: number;
}

export interface ModelShape {
  positions: Float32Array;
  min: Vec3;
  max: Vec3;
  /** Vertices within the bottom band: what touches the ground when the model stands at its lowest point. */
  feet: number[];
  /** The x and z extent of its lowest eighth (walls and legs, not awnings): what other pieces must not stand in. */
  base: { min: [number, number]; max: [number, number] };
  /** Connected pieces (welded at half a millimetre) that reach neither the bottom nor, through touching neighbours, a piece that does. */
  loose: Piece[];
}

/** Points kept per model for the measurements (the bottom band of a facade can hold thousands). */
const FEET = 240;

function find(parent: Int32Array, i: number): number {
  while (parent[i] !== i) {
    parent[i] = parent[parent[i]];
    i = parent[i];
  }
  return i;
}

function boxesTouch(a: Piece, b: Piece, gap: number): boolean {
  for (let k = 0; k < 3; k++) if (a.min[k] > b.max[k] + gap || b.min[k] > a.max[k] + gap) return false;
  return true;
}

export function modelShape(positions: Float32Array, triangles: Uint32Array): ModelShape {
  const count = positions.length / 3;
  const min: Vec3 = [Infinity, Infinity, Infinity];
  const max: Vec3 = [-Infinity, -Infinity, -Infinity];
  for (let i = 0; i < count; i++) for (let k = 0; k < 3; k++) {
    min[k] = Math.min(min[k], positions[i * 3 + k]);
    max[k] = Math.max(max[k], positions[i * 3 + k]);
  }
  const height = max[1] - min[1];
  const size = Math.hypot(max[0] - min[0], height, max[2] - min[2]);
  // Seams split vertices: weld by position before joining triangles into pieces.
  const parent = new Int32Array(count);
  const welded = new Map<string, number>();
  for (let i = 0; i < count; i++) {
    const key = `${Math.round(positions[i * 3] * 2000)},${Math.round(positions[i * 3 + 1] * 2000)},${Math.round(positions[i * 3 + 2] * 2000)}`;
    const first = welded.get(key);
    parent[i] = first ?? i;
    if (first === undefined) welded.set(key, i);
  }
  for (let t = 0; t < triangles.length; t += 3) {
    const a = find(parent, triangles[t]);
    for (const v of [triangles[t + 1], triangles[t + 2]]) {
      const b = find(parent, v);
      if (a !== b) parent[b] = a;
    }
  }
  const byRoot = new Map<number, Piece>();
  for (let i = 0; i < count; i++) {
    const root = find(parent, i);
    let piece = byRoot.get(root);
    if (!piece) {
      piece = { min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity], vertices: 0 };
      byRoot.set(root, piece);
    }
    piece.vertices++;
    for (let k = 0; k < 3; k++) {
      piece.min[k] = Math.min(piece.min[k], positions[i * 3 + k]);
      piece.max[k] = Math.max(piece.max[k], positions[i * 3 + k]);
    }
  }
  // Supported: a piece at the bottom, or one whose box touches a supported piece's box (found through a coarse grid).
  const pieces = [...byRoot.values()];
  const touch = Math.max(0.005, size * 0.004);
  const cell = Math.max(size / 24, 1e-3);
  const cells = new Map<string, number[]>();
  const span = (p: Piece, f: (key: string) => void): void => {
    const lo = p.min.map((v, k) => Math.floor((v - touch - min[k]) / cell));
    const hi = p.max.map((v, k) => Math.floor((v + touch - min[k]) / cell));
    for (let a = lo[0]; a <= hi[0]; a++) for (let b = lo[1]; b <= hi[1]; b++) for (let c = lo[2]; c <= hi[2]; c++) f(`${a},${b},${c}`);
  };
  pieces.forEach((p, i) => span(p, key => {
    const list = cells.get(key);
    if (list) list.push(i);
    else cells.set(key, [i]);
  }));
  const held = pieces.map(p => p.min[1] <= min[1] + touch);
  const queue = pieces.flatMap((_, i) => (held[i] ? [i] : []));
  while (queue.length) {
    const p = pieces[queue.pop() as number];
    span(p, key => {
      for (const j of cells.get(key) ?? []) {
        if (held[j] || !boxesTouch(p, pieces[j], touch)) continue;
        held[j] = true;
        queue.push(j);
      }
    });
  }
  // Specks of generator debris are not parts.
  const loose = pieces.filter((p, i) => !held[i] && Math.hypot(p.max[0] - p.min[0], p.max[1] - p.min[1], p.max[2] - p.min[2]) > size * 0.03);
  // The feet: the lowest vertex of the bottom band in each patch of the footprint, so every leg is kept.
  const band = Math.max(0.01, height * 0.01);
  const patch = Math.max(0.02, Math.hypot(max[0] - min[0], max[2] - min[2]) / 20);
  const lowest = new Map<string, number>();
  for (let i = 0; i < count; i++) {
    const y = positions[i * 3 + 1];
    if (y > min[1] + band) continue;
    const key = `${Math.floor(positions[i * 3] / patch)},${Math.floor(positions[i * 3 + 2] / patch)}`;
    const known = lowest.get(key);
    if (known === undefined || y < positions[known * 3 + 1]) lowest.set(key, i);
  }
  const feet = [...lowest.values()];
  const stride = Math.max(1, Math.ceil(feet.length / FEET));
  const base = { min: [Infinity, Infinity] as [number, number], max: [-Infinity, -Infinity] as [number, number] };
  for (let i = 0; i < count; i++) {
    if (positions[i * 3 + 1] > min[1] + height / 8) continue;
    base.min = [Math.min(base.min[0], positions[i * 3]), Math.min(base.min[1], positions[i * 3 + 2])];
    base.max = [Math.max(base.max[0], positions[i * 3]), Math.max(base.max[1], positions[i * 3 + 2])];
  }
  return { positions, min, max, feet: feet.filter((_, i) => i % stride === 0), base, loose };
}
