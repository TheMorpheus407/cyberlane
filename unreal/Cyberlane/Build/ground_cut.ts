// The ground of a scene dump (Build/dump_scene.ts) cut along the contour the kerb walls stand on.
//
// Each level of the ground (the walkable floor at 0, the deck at 0.895, the lower city's gallery and street) is a
// region given by a test `inside(x, z)` in map metres. A region is sampled on a square grid; the cells it fills
// whole are joined into strips along each row, the cells its edge passes through are cut where the edge crosses the
// cell's sides (marching squares, every crossing found by bisection of the test, so a straight edge is straight and
// a slanted or curved one has no step). Strips take every vertex their neighbours put on their long sides, so the
// surface has no T-junction and no crack. Along every edge of a level that nothing higher covers, a vertical skirt
// goes down to the next level below (deck to floor, deck to the gallery at a drop or the map's edge, gallery to
// street), and one dark plane lies under everything, so that a gap left anywhere shows dark instead of the sky.
//
// The kerb walls stand on the traced and simplified contour of the walkable shapes (worldPlan.ts, world/contours.ts:
// `plan.loops`, walkable on the right); `wallField` is the signed distance to those loops, negative on the
// walkable side, so the floor and the deck can be cut at a set distance in front of or behind the wall line.

/** Signed distance (metres) to the closed loops the walls stand on: negative inside (walkable), clamped to +-reach. */
export interface WallField {
  at(x: number, z: number): number;
  segments: number;
}

export function wallField(loops: number[][], reach = 1.0): WallField {
  type Seg = { ax: number; az: number; bx: number; bz: number };
  const segs: Seg[] = [];
  for (const loop of loops) {
    const n = loop.length / 2;
    for (let k = 0; k < n; k++) {
      const j = (k + 1) % n;
      segs.push({ ax: loop[k * 2], az: loop[k * 2 + 1], bx: loop[j * 2], bz: loop[j * 2 + 1] });
    }
  }
  // Horizontal bands for the inside test (a ray towards +x crosses the loops an odd number of times inside).
  const BAND = 0.5;
  const bands = new Map<number, Seg[]>();
  for (const s of segs) {
    if (s.az === s.bz) continue;
    const b0 = Math.floor(Math.min(s.az, s.bz) / BAND), b1 = Math.floor(Math.max(s.az, s.bz) / BAND);
    for (let b = b0; b <= b1; b++) {
      const list = bands.get(b);
      if (list) list.push(s);
      else bands.set(b, [s]);
    }
  }
  // Cells of one metre for the distance: a segment is listed in every cell within `reach` of it.
  const CELL = 1.0;
  const cells = new Map<string, Seg[]>();
  for (const s of segs) {
    const i0 = Math.floor((Math.min(s.ax, s.bx) - reach) / CELL), i1 = Math.floor((Math.max(s.ax, s.bx) + reach) / CELL);
    const j0 = Math.floor((Math.min(s.az, s.bz) - reach) / CELL), j1 = Math.floor((Math.max(s.az, s.bz) + reach) / CELL);
    for (let j = j0; j <= j1; j++) for (let i = i0; i <= i1; i++) {
      const key = `${i},${j}`;
      const list = cells.get(key);
      if (list) list.push(s);
      else cells.set(key, [s]);
    }
  }
  let rowZ = NaN;
  let rowX: number[] = [];
  const crossings = (z: number): number[] => {
    const xs: number[] = [];
    for (const s of bands.get(Math.floor(z / BAND)) ?? []) {
      if ((s.az <= z) === (s.bz <= z)) continue;
      xs.push(s.ax + ((z - s.az) / (s.bz - s.az)) * (s.bx - s.ax));
    }
    return xs.sort((a, b) => a - b);
  };
  const inside = (x: number, z: number): boolean => {
    if (z !== rowZ) { rowZ = z; rowX = crossings(z); }
    // Crossings to the right of x: the count of those at or left of x, by binary search.
    let lo = 0, hi = rowX.length;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (rowX[mid] <= x) lo = mid + 1; else hi = mid; }
    return (rowX.length - lo) % 2 === 1;
  };
  const distance = (x: number, z: number): number => {
    let best = reach * reach;
    for (const s of cells.get(`${Math.floor(x / CELL)},${Math.floor(z / CELL)}`) ?? []) {
      const vx = s.bx - s.ax, vz = s.bz - s.az, l2 = vx * vx + vz * vz;
      const t = l2 > 0 ? Math.max(0, Math.min(1, ((x - s.ax) * vx + (z - s.az) * vz) / l2)) : 0;
      const dx = x - (s.ax + vx * t), dz = z - (s.az + vz * t);
      const d2 = dx * dx + dz * dz;
      if (d2 < best) best = d2;
    }
    return Math.sqrt(best);
  };
  return { at: (x, z) => (inside(x, z) ? -distance(x, z) : distance(x, z)), segments: segs.length };
}

export interface Level {
  /** Mesh name (the asset key below /Game/World). */
  name: string;
  /** Height of the level (metres). */
  y: number;
  inside: (x: number, z: number) => boolean;
  /** Where the level is sampled: x0, z0, x1, z1 (map metres); nothing is drawn outside it, and no skirt along it. */
  rect: [number, number, number, number];
  /** Grid spacing (metres). */
  step: number;
  /** Texture below the repository (laid out in map metres, `tile` metres per repeat), roughness. */
  texture: string;
  tile: number;
  roughness: number;
  /** Whether its open edges get skirts (the far street's outer rim does not need one). */
  skirts?: boolean;
}

export interface Mesh {
  positions: number[];
  normals: number[];
  uvs: number[];
  indices: number[];
}

const newMesh = (): Mesh => ({ positions: [], normals: [], uvs: [], indices: [] });

/** One edge of a level: from (ax, az) to (bx, bz), the level on its left in the order of the cut (outward normal (dz, -dx)). */
interface Edge { ax: number; az: number; bx: number; bz: number }

/** A level's top as a mesh, and its open edges. */
export function cutLevel(level: Level): { mesh: Mesh; edges: Edge[] } {
  const h = level.step;
  const [rx0, rz0, rx1, rz1] = level.rect;
  // The grid is aligned to multiples of the step, so that a straight edge on a round coordinate falls on grid lines.
  const i0 = Math.floor(rx0 / h), i1 = Math.ceil(rx1 / h), j0 = Math.floor(rz0 / h), j1 = Math.ceil(rz1 / h);
  const nx = i1 - i0, nz = j1 - j0;
  const X = (i: number): number => Math.min(rx1, Math.max(rx0, (i0 + i) * h));
  const Z = (j: number): number => Math.min(rz1, Math.max(rz0, (j0 + j) * h));
  const test = level.inside;
  // Corner values, row by row (the tests cache per row).
  const inside = new Uint8Array((nx + 1) * (nz + 1));
  for (let j = 0; j <= nz; j++) { const z = Z(j); for (let i = 0; i <= nx; i++) inside[j * (nx + 1) + i] = test(X(i), z) ? 1 : 0; }
  const at = (i: number, j: number): number => inside[j * (nx + 1) + i];
  // Cells: 0 empty, 2 filled whole, 1 cut by the edge.
  const cls = new Uint8Array(nx * nz);
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    const s = at(i, j) + at(i + 1, j) + at(i + 1, j + 1) + at(i, j + 1);
    cls[j * nx + i] = s === 0 ? 0 : s === 4 ? 2 : 1;
  }
  const mesh = newMesh();
  const edges: Edge[] = [];
  const index = new Map<string, number>();
  const vertex = (key: string, x: number, z: number): number => {
    let k = index.get(key);
    if (k === undefined) {
      k = mesh.positions.length / 3;
      mesh.positions.push(x, level.y, z);
      mesh.normals.push(0, 1, 0);
      mesh.uvs.push(x / level.tile, z / level.tile);
      index.set(key, k);
    }
    return k;
  };
  const grid = (i: number, j: number): number => vertex(`g${i},${j}`, X(i), Z(j));
  // The crossing on the side from corner a (inside: ina) to corner b, by bisection of the test.
  const cross = (key: string, a: [number, number], b: [number, number], ina: boolean): number => {
    if (index.has(key)) return index.get(key) as number;
    const [xa, za] = [X(a[0]), Z(a[1])], [xb, zb] = [X(b[0]), Z(b[1])];
    let lo = 0, hi = 1;
    for (let n = 0; n < 18; n++) {
      const t = (lo + hi) / 2;
      if (test(xa + (xb - xa) * t, za + (zb - za) * t) === ina) lo = t;
      else hi = t;
    }
    const t = (lo + hi) / 2;
    return vertex(key, xa + (xb - xa) * t, za + (zb - za) * t);
  };
  const P = mesh.positions;
  const tri = (a: number, b: number, c: number): void => {
    // Facing up (+y) is clockwise in x, z with z growing: the shoelace sum of (a, b, c) negative. Only triangles of
    // no area are left out (three points on one line); a needle, where an edge crosses a cell's side next to its
    // corner, stays: its neighbours share every side with it, so the surface stays closed even where 32-bit floats
    // turn the needle over.
    const area = (P[b * 3] - P[a * 3]) * (P[c * 3 + 2] - P[a * 3 + 2]) - (P[c * 3] - P[a * 3]) * (P[b * 3 + 2] - P[a * 3 + 2]);
    if (area === 0) return;
    if (area < 0) mesh.indices.push(a, b, c);
    else mesh.indices.push(a, c, b);
  };
  // Vertices every strip must carry on a grid line: the corners of cut cells and the ends of strips on either side.
  const need = new Uint8Array((nx + 1) * (nz + 1));
  const runs: [number, number, number][] = [];
  for (let j = 0; j < nz; j++) {
    let start = -1;
    for (let i = 0; i <= nx; i++) {
      const c = i < nx ? cls[j * nx + i] : 0;
      if (c === 1) for (const [a, b] of [[i, j], [i + 1, j], [i + 1, j + 1], [i, j + 1]]) need[b * (nx + 1) + a] = 1;
      if (c === 2 && start < 0) start = i;
      if (c !== 2 && start >= 0) {
        runs.push([j, start, i]);
        for (const [a, b] of [[start, j], [i, j], [start, j + 1], [i, j + 1]]) need[b * (nx + 1) + a] = 1;
        start = -1;
      }
    }
  }
  // Strips: the top chain and the bottom chain zipped into triangles.
  for (const [j, a, b] of runs) {
    const top: number[] = [], bottom: number[] = [];
    for (let i = a; i <= b; i++) {
      if (need[j * (nx + 1) + i]) top.push(grid(i, j));
      if (need[(j + 1) * (nx + 1) + i]) bottom.push(grid(i, j + 1));
    }
    let t = 0, u = 0;
    while (t < top.length - 1 || u < bottom.length - 1) {
      const advanceTop = u >= bottom.length - 1 || (t < top.length - 1 && P[top[t + 1] * 3] <= P[bottom[u + 1] * 3]);
      if (advanceTop) { tri(top[t], bottom[u], top[t + 1]); t++; }
      else { tri(top[t], bottom[u], bottom[u + 1]); u++; }
    }
  }
  // Cut cells: the inside part of the cell, walked around TL, TR, BR, BL with the crossings between (shoelace
  // positive), fanned; an edge between two crossings is the level's edge.
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    if (cls[j * nx + i] !== 1) continue;
    const tl = at(i, j) === 1, tr = at(i + 1, j) === 1, br = at(i + 1, j + 1) === 1, bl = at(i, j + 1) === 1;
    const xa = X(i), xb = X(i + 1), za = Z(j), zb = Z(j + 1);
    const T = (): number => cross(`h${i},${j}`, [i, j], [i + 1, j], tl);
    const R = (): number => cross(`v${i + 1},${j}`, [i + 1, j], [i + 1, j + 1], tr);
    const B = (): number => cross(`h${i},${j + 1}`, [i, j + 1], [i + 1, j + 1], bl);
    const L = (): number => cross(`v${i},${j}`, [i, j], [i, j + 1], tl);
    const polys: { v: number; crossing: boolean }[][] = [];
    const saddle = tl === br && tr === bl && tl !== tr;
    if (saddle && !test((xa + xb) / 2, (za + zb) / 2)) {
      // Two corners inside, opposite each other, apart at the centre: two pieces.
      if (tl) polys.push([{ v: grid(i, j), crossing: false }, { v: T(), crossing: true }, { v: L(), crossing: true }], [{ v: R(), crossing: true }, { v: grid(i + 1, j + 1), crossing: false }, { v: B(), crossing: true }]);
      else polys.push([{ v: T(), crossing: true }, { v: grid(i + 1, j), crossing: false }, { v: R(), crossing: true }], [{ v: B(), crossing: true }, { v: grid(i, j + 1), crossing: false }, { v: L(), crossing: true }]);
    } else {
      const poly: { v: number; crossing: boolean }[] = [];
      if (tl) poly.push({ v: grid(i, j), crossing: false });
      if (tl !== tr) poly.push({ v: T(), crossing: true });
      if (tr) poly.push({ v: grid(i + 1, j), crossing: false });
      if (tr !== br) poly.push({ v: R(), crossing: true });
      if (br) poly.push({ v: grid(i + 1, j + 1), crossing: false });
      if (br !== bl) poly.push({ v: B(), crossing: true });
      if (bl) poly.push({ v: grid(i, j + 1), crossing: false });
      if (bl !== tl) poly.push({ v: L(), crossing: true });
      polys.push(poly);
    }
    for (const poly of polys) {
      for (let k = 1; k + 1 < poly.length; k++) tri(poly[0].v, poly[k].v, poly[k + 1].v);
      for (let k = 0; k < poly.length; k++) {
        const p = poly[k], q = poly[(k + 1) % poly.length];
        if (p.crossing && q.crossing) edges.push({ ax: P[p.v * 3], az: P[p.v * 3 + 2], bx: P[q.v * 3], bz: P[q.v * 3 + 2] });
      }
    }
  }
  return { mesh, edges };
}

/**
 * Skirts along the open edges of the levels: an edge that no higher level covers just outside it goes down to the
 * highest level below it there (or below its inner side: a deck edge with floor under it ends on the floor), else to
 * `under`. Each skirt faces out of its level; UVs in metres (along the edge, down the face).
 */
export function skirts(cuts: { level: Level; edges: Edge[] }[], levels: Level[], under: number, tile: number): { mesh: Mesh; metres: number } {
  const mesh = newMesh();
  let metres = 0;
  const EPS = 0.06;
  for (const { level, edges } of cuts) {
    if (level.skirts === false) continue;
    for (const e of edges) {
      const dx = e.bx - e.ax, dz = e.bz - e.az, len = Math.hypot(dx, dz);
      if (len < 1e-6) continue;
      const nx = dz / len, nz = -dx / len;
      const mx = (e.ax + e.bx) / 2, mz = (e.az + e.bz) / 2;
      const px = mx + nx * EPS, pz = mz + nz * EPS, qx = mx - nx * EPS, qz = mz - nz * EPS;
      const at = (l: Level, x: number, z: number): boolean => {
        const [x0, z0, x1, z1] = l.rect;
        return x >= x0 && x <= x1 && z >= z0 && z <= z1 && l.inside(x, z);
      };
      if (levels.some(l => l.y > level.y && at(l, px, pz))) continue;
      let bottom = under;
      for (const l of levels) if (l.y < level.y && l.y > bottom && (at(l, px, pz) || at(l, qx, qz))) bottom = l.y;
      const k = mesh.positions.length / 3;
      const tx = dx / len, tz = dz / len;
      const ua = (e.ax * tx + e.az * tz) / tile, ub = (e.bx * tx + e.bz * tz) / tile;
      for (const [x, y, z, u] of [[e.ax, level.y, e.az, ua], [e.bx, level.y, e.bz, ub], [e.bx, bottom, e.bz, ub], [e.ax, bottom, e.az, ua]]) {
        mesh.positions.push(x, y, z);
        mesh.normals.push(nx, 0, nz);
        mesh.uvs.push(u, -y / tile);
      }
      // (a_top, b_top, b_bottom) faces (dz, 0, -dx) = outward when the edge runs with the level on its left.
      mesh.indices.push(k, k + 1, k + 2, k, k + 2, k + 3);
      metres += len;
    }
  }
  return { mesh, metres };
}

/** A flat rectangle at height y. */
export function plane(rect: [number, number, number, number], y: number, tile: number): Mesh {
  const [x0, z0, x1, z1] = rect;
  const mesh = newMesh();
  for (const [x, z] of [[x0, z0], [x1, z0], [x1, z1], [x0, z1]]) {
    mesh.positions.push(x, y, z);
    mesh.normals.push(0, 1, 0);
    mesh.uvs.push(x / tile, z / tile);
  }
  mesh.indices.push(0, 2, 1, 0, 3, 2);
  return mesh;
}

export interface Material {
  /** A texture below the repository (WebP or PNG), or none. */
  texture?: Buffer;
  webp?: boolean;
  color?: [number, number, number, number];
  roughness: number;
}

/** One mesh with one material as a binary glTF. */
export function glb(name: string, mesh: Mesh, material: Material): Buffer {
  const pos = Buffer.from(new Float32Array(mesh.positions).buffer), nor = Buffer.from(new Float32Array(mesh.normals).buffer);
  const uv = Buffer.from(new Float32Array(mesh.uvs).buffer), idx = Buffer.from(new Uint32Array(mesh.indices).buffer);
  const parts = material.texture ? [pos, nor, uv, idx, material.texture] : [pos, nor, uv, idx];
  const pad = (b: Buffer): Buffer => Buffer.concat([b, Buffer.alloc((4 - (b.length % 4)) % 4)]);
  const chunks = parts.map(pad);
  let offset = 0;
  const views = chunks.map((c, i) => { const v = { buffer: 0, byteOffset: offset, byteLength: parts[i].length }; offset += c.length; return v; });
  const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  for (let k = 0; k < mesh.positions.length; k++) { lo[k % 3] = Math.min(lo[k % 3], mesh.positions[k]); hi[k % 3] = Math.max(hi[k % 3], mesh.positions[k]); }
  const pbr: Record<string, unknown> = { metallicFactor: 0, roughnessFactor: material.roughness };
  if (material.texture) pbr.baseColorTexture = { index: 0 };
  if (material.color) pbr.baseColorFactor = material.color;
  const count = mesh.positions.length / 3;
  const doc: Record<string, unknown> = {
    asset: { version: "2.0", generator: "cyberlane dump_scene" }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ mesh: 0, name }],
    meshes: [{ name, primitives: [{ attributes: { POSITION: 0, NORMAL: 1, TEXCOORD_0: 2 }, indices: 3, material: 0 }] }],
    materials: [{ name, pbrMetallicRoughness: pbr }],
    accessors: [
      { bufferView: 0, componentType: 5126, count, type: "VEC3", min: lo, max: hi },
      { bufferView: 1, componentType: 5126, count, type: "VEC3" },
      { bufferView: 2, componentType: 5126, count, type: "VEC2" },
      { bufferView: 3, componentType: 5125, count: mesh.indices.length, type: "SCALAR" },
    ],
    bufferViews: views, buffers: [{ byteLength: offset }],
  };
  if (material.texture) {
    doc.samplers = [{ wrapS: 10497, wrapT: 10497, magFilter: 9729, minFilter: 9987 }];
    doc.images = [{ bufferView: 4, mimeType: material.webp ? "image/webp" : "image/png" }];
    doc.textures = material.webp ? [{ sampler: 0, extensions: { EXT_texture_webp: { source: 0 } } }] : [{ source: 0, sampler: 0 }];
    if (material.webp) { doc.extensionsUsed = ["EXT_texture_webp"]; doc.extensionsRequired = ["EXT_texture_webp"]; }
  }
  const json = JSON.stringify(doc);
  const text = pad(Buffer.from(json.padEnd(Math.ceil(json.length / 4) * 4, " ")));
  const bin = Buffer.concat(chunks);
  const header = Buffer.alloc(12); header.write("glTF", 0); header.writeUInt32LE(2, 4); header.writeUInt32LE(12 + 8 + text.length + 8 + bin.length, 8);
  const h1 = Buffer.alloc(8); h1.writeUInt32LE(text.length, 0); h1.write("JSON", 4);
  const h2 = Buffer.alloc(8); h2.writeUInt32LE(bin.length, 0); h2.write("BIN\0", 4);
  return Buffer.concat([header, h1, text, h2, bin]);
}
