// The shapes of MAGPIE's effects: saw-toothed arcs and gears, the jaws of a trap, crooked scrap plates.
// Everything is a little uneven on purpose (tooth depth, lean and spacing vary by a fixed pattern), so nothing of
// hers looks machined. Pure geometry: tested in `packages/client/test/magpieFx.test.ts`.
import * as THREE from "three";

/** Where the band ends and the teeth begin, in UV.y; the scrap shader paints by it. */
export const TOOTH_V = 0.72;

/** A fixed unevenness in [0, 1) per index, so a mesh is the same on every client and in every test. */
export function crook(i: number, salt = 0): number {
  const s = Math.sin((i + 1) * 12.9898 + salt * 78.233) * 43758.5453;
  return s - Math.floor(s);
}

export interface SawArcOptions {
  /** Angle the arc spans around +Z, radians; 2 pi closes it into a gear. */
  span: number;
  teeth: number;
  /** Radii of the band; the teeth stand on its outer edge (or its inner edge with `inward`) and reach radius 1. */
  inner: number;
  outer: number;
  /** Teeth on the inside, reaching to `reach`, for a jaw that closes on something. */
  inward?: boolean;
  reach?: number;
  /** The band narrows to a point at the tail (u = 0); a closed ring keeps its width. */
  taper?: boolean;
}

/**
 * A band in the XZ plane around +Z with saw teeth: UV.x 0..1 along the sweep (tail to tip), UV.y 0 at the edge
 * opposite the teeth, `TOOTH_V` where the teeth begin, 1 at their tips. Each tooth is a right triangle leaning
 * into the sweep, as on a saw blade.
 */
export function makeSawArcGeo(o: SawArcOptions): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const closed = o.span >= Math.PI * 2 - 1e-6;
  const inward = o.inward ?? false;
  const reach = inward ? (o.reach ?? o.inner - 0.2) : 1;
  const bandFar = inward ? o.outer : o.inner;
  const bandNear = inward ? o.inner : o.outer;
  const steps = 3;
  const at = (u: number, r: number, v: number, lift: number): number => {
    const a = (u - 0.5) * o.span;
    positions.push(Math.sin(a) * r, lift, Math.cos(a) * r);
    uvs.push(u, v);
    return positions.length / 3 - 1;
  };
  for (let t = 0; t < o.teeth; t++) {
    const u0 = t / o.teeth;
    const u1 = (t + 1) / o.teeth;
    for (let s = 0; s < steps; s++) {
      const ua = u0 + ((u1 - u0) * s) / steps;
      const ub = u0 + ((u1 - u0) * (s + 1)) / steps;
      const wa = o.taper && !closed ? Math.min(1, ua * 4 + 0.08) : 1;
      const wb = o.taper && !closed ? Math.min(1, ub * 4 + 0.08) : 1;
      const a = at(ua, bandNear + (bandFar - bandNear) * wa, 0, 0);
      const b = at(ub, bandNear + (bandFar - bandNear) * wb, 0, 0);
      const c = at(ub, bandNear, TOOTH_V, 0);
      const d = at(ua, bandNear, TOOTH_V, 0);
      indices.push(a, b, c, a, c, d);
    }
    // The tooth: foot across its share of the band, tip pushed toward the leading end, depth and lift uneven.
    const depth = 0.62 + 0.38 * crook(t);
    const lean = 0.62 + 0.3 * crook(t, 1);
    const grow = o.taper && !closed ? Math.min(1, u0 * 3 + 0.25) : 1;
    const tipR = bandNear + (reach - bandNear) * depth * grow;
    const foot0 = at(u0 + (u1 - u0) * 0.06, bandNear, TOOTH_V, 0);
    const foot1 = at(u1 - (u1 - u0) * 0.06, bandNear, TOOTH_V, 0);
    const tip = at(u0 + (u1 - u0) * lean, tipR, 1, (crook(t, 2) - 0.5) * 0.05);
    indices.push(foot0, foot1, tip);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * A scrap plate standing along +Z from z = 0 to z = 1: a lopsided triangle with a notch, as two crossed blades so
 * it has width from every side. UV.x from foot to tip, UV.y across.
 */
export function makeShardGeo(): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  // Outline of one blade in (across, along): foot, belly, a notch, the off-centre tip, the short back edge.
  const outline: readonly (readonly [number, number])[] = [
    [-0.5, 0],
    [0.42, 0],
    [0.5, 0.34],
    [0.3, 0.42],
    [0.36, 0.7],
    [0.12, 1],
    [-0.26, 0.52],
  ];
  for (const [ax, ay, turn] of [
    [1, 0, 0],
    [0, 1, 0.18],
  ] as const) {
    const base = positions.length / 3;
    for (const [across, along] of outline) {
      const w = across + turn * (along - 0.4);
      positions.push(ax * w, ay * w, along);
      uvs.push(along, across + 0.5);
    }
    for (let i = 1; i < outline.length - 1; i++) indices.push(base, base + i, base + i + 1);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

export function makeSawGeo(): THREE.BufferGeometry {
  return makeSawArcGeo({ span: Math.PI * 1.15, teeth: 13, inner: 0.6, outer: 0.84, taper: true });
}

export function makeGearGeo(): THREE.BufferGeometry {
  return makeSawArcGeo({ span: Math.PI * 2, teeth: 16, inner: 0.72, outer: 0.86 });
}

export function makeJawGeo(): THREE.BufferGeometry {
  return makeSawArcGeo({ span: Math.PI * 0.94, teeth: 7, inner: 0.84, outer: 1, inward: true, reach: 0.5 });
}
