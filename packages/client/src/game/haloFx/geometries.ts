// Geometries of HALO's kit. All are unit shapes that the effect modules place, scale and turn; their UVs are what
// the shaders in `shaders.ts` read. Pure buffer maths, tested in `packages/client/test/haloFx.test.ts`.
import * as THREE from "three";

const TAU = Math.PI * 2;

function build(positions: number[], uvs: number[], indices: number[]): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** A flat strip on the ground plane: 1 long along +Z from the origin, 1 wide. UV.x along, UV.y across. */
export function makeStripGeo(): THREE.BufferGeometry {
  return build([-0.5, 0, 0, 0.5, 0, 0, 0.5, 0, 1, -0.5, 0, 1], [0, 0, 0, 1, 1, 1, 1, 0], [0, 2, 1, 0, 3, 2]);
}

/** A flat square on the ground plane, 2 across, centred. UV centred on 0.5; +v is +Z (forward). */
export function makeDiscQuadGeo(): THREE.BufferGeometry {
  return build([-1, 0, -1, 1, 0, -1, 1, 0, 1, -1, 0, 1], [0, 0, 1, 0, 1, 1, 0, 1], [0, 2, 1, 0, 3, 2]);
}

function pushBar(positions: number[], uvs: number[], indices: number[], i: number, ax: number, az: number, bx: number, bz: number): void {
  const base = positions.length / 3;
  positions.push(ax, 0, az, bx, 0, bz, bx, 1, bz, ax, 1, az);
  uvs.push(i, 0, i + 0.999, 0, i + 0.999, 1, i, 1);
  indices.push(base, base + 1, base + 2, base, base + 2, base + 3);
}

/** `count` upright bars of height 1 standing on the unit circle. UV.x = bar index + position across, UV.y = height. */
export function makeBarRingGeo(count: number): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const half = (TAU / count) * 0.5;
  for (let i = 0; i < count; i++) {
    const a = (i / count) * TAU;
    pushBar(positions, uvs, indices, i, Math.sin(a - half), Math.cos(a - half), Math.sin(a + half), Math.cos(a + half));
  }
  return build(positions, uvs, indices);
}

/** `count` upright bars of height 1 in a row along X from -1 to 1, facing ±Z. UVs as `makeBarRingGeo`. */
export function makeBarRowGeo(count: number): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const step = 2 / count;
  for (let i = 0; i < count; i++) pushBar(positions, uvs, indices, i, -1 + i * step, 0, -1 + (i + 1) * step, 0);
  return build(positions, uvs, indices);
}

/** An open cone of light: radius 1 on the ground, `topRadius` at height 1. UV.x around, UV.y = height. */
export function makeSpotConeGeo(topRadius = 0.12, segs = 28): THREE.BufferGeometry {
  const geo = new THREE.CylinderGeometry(topRadius, 1, 1, segs, 1, true);
  geo.translate(0, 0.5, 0);
  return geo;
}

/**
 * An even band on the ground plane around the origin: `arcRad` wide, centred on +Z, from radius `inner` to 1.
 * UV.x along the arc from the -X end (tail) to the +X end (tip), UV.y from the inner to the outer edge.
 */
export function makeArcBandGeo(arcRad: number, inner: number, segs = 56): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const a = (u - 0.5) * arcRad;
    positions.push(Math.sin(a) * inner, 0, Math.cos(a) * inner, Math.sin(a), 0, Math.cos(a));
    uvs.push(u, 0, u, 1);
    if (i < segs) {
      const b = i * 2;
      indices.push(b, b + 2, b + 3, b, b + 3, b + 1);
    }
  }
  return build(positions, uvs, indices);
}

/**
 * The pen's path of his autograph, traced from the pin on his lapel in `art/characters/splash/halo.png`: a short
 * hook, one tall narrow loop leaning to the right, back down to the left, then the long tail stroke up to the
 * right through the loop's foot. `[x, z]` in a box 2 wide; +z is toward the match camera, so it reads upright.
 */
const AUTOGRAPH: readonly (readonly [number, number])[] = [
  [-0.94, 0.76],
  [-0.74, 0.52],
  [-0.76, 0.1],
  [-0.6, -0.38],
  [-0.24, -0.76],
  [-0.12, -0.58],
  [-0.26, -0.14],
  [-0.52, 0.3],
  [-0.88, 0.36],
  [-0.98, 0.29],
  [-0.48, 0.1],
  [0.32, -0.18],
  [1.0, -0.42],
];

/** A point of the autograph at `t` in 0..1 (Catmull-Rom through `AUTOGRAPH`), as `[x, z]`. */
export function autographPoint(t: number): [number, number] {
  const n = AUTOGRAPH.length - 1;
  const f = Math.max(0, Math.min(1, t)) * n;
  const i = Math.min(n - 1, Math.floor(f));
  const s = f - i;
  const p0 = AUTOGRAPH[Math.max(0, i - 1)];
  const p1 = AUTOGRAPH[i];
  const p2 = AUTOGRAPH[i + 1];
  const p3 = AUTOGRAPH[Math.min(n, i + 2)];
  const at = (k: 0 | 1): number =>
    0.5 * (2 * p1[k] + (p2[k] - p0[k]) * s + (2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k]) * s * s + (3 * p1[k] - p0[k] - 3 * p2[k] + p3[k]) * s * s * s);
  return [at(0), at(1)];
}

/** The autograph as a ribbon on the ground plane. UV.x along the line, UV.y across it. */
export function makeAutographGeo(width = 0.07, segs = 150): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const [x, z] = autographPoint(u);
    const [xa, za] = autographPoint(u - 1 / segs);
    const [xb, zb] = autographPoint(u + 1 / segs);
    const tl = Math.hypot(xb - xa, zb - za) || 1;
    const nx = -(zb - za) / tl;
    const nz = (xb - xa) / tl;
    // A pen line swells in the curves' bellies and thins toward both ends.
    const w = width * (0.45 + 0.55 * Math.sin(Math.min(1, u * 1.15) * Math.PI) ** 0.6) * 0.5;
    positions.push(x - nx * w, 0, z - nz * w, x + nx * w, 0, z + nz * w);
    uvs.push(u, 0, u, 1);
    if (i < segs) {
      const b = i * 2;
      indices.push(b, b + 2, b + 3, b, b + 3, b + 1);
    }
  }
  return build(positions, uvs, indices);
}
