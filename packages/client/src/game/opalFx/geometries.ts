// Unit shapes of OPAL's kit; the effect code scales and turns them. Effect geometry is code, not an asset.
// Upright shapes stand in the XY plane and face +Z; flat shapes lie in the XZ plane; long shapes run along +Z,
// which a yaw of atan2(ux, uy) turns onto an aim direction.
import * as THREE from "three";

/** Width to height of her oval (the emblem in `docs/characters/opal.md`: taller than wide). */
export const OVAL_ASPECT = 0.64;

function build(positions: number[], uvs: number[], indices: number[] | null): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  if (indices) geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** A strip between two rows of points; `rowA` and `rowB` are flat xyz lists of equal length. UV.x along, UV.y across. */
function strip(rowA: number[], rowB: number[], closed: boolean): THREE.BufferGeometry {
  const n = rowA.length / 3;
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  for (let i = 0; i < n; i++) {
    positions.push(rowA[i * 3], rowA[i * 3 + 1], rowA[i * 3 + 2], rowB[i * 3], rowB[i * 3 + 1], rowB[i * 3 + 2]);
    const u = i / (n - 1);
    uvs.push(u, 0, u, 1);
  }
  const last = closed ? n : n - 1;
  for (let i = 0; i < last; i++) {
    const a = i * 2;
    const b = ((i + 1) % n) * 2;
    indices.push(a, a + 1, b, a + 1, b + 1, b);
  }
  return build(positions, uvs, indices);
}

/** The oval mirror frame: a thin upright elliptical band, 2 high. */
export function makeOvalFrameGeo(band = 0.12, segs = 72): THREE.BufferGeometry {
  const inner: number[] = [];
  const outer: number[] = [];
  // The seam of UV.x lies at the bottom, where a travelling glint is least looked at.
  for (let i = 0; i <= segs; i++) {
    const a = -Math.PI / 2 + (i / segs) * Math.PI * 2;
    const c = Math.cos(a);
    const s = Math.sin(a);
    inner.push(c * (OVAL_ASPECT - band), s * (1 - band), 0);
    outer.push(c * OVAL_ASPECT, s, 0);
  }
  return strip(inner, outer, false);
}

/** The glass inside the frame: a filled upright ellipse with UV over its bounding box. */
export function makeOvalDiscGeo(segs = 48): THREE.BufferGeometry {
  const positions = [0, 0, 0];
  const uvs = [0.5, 0.5];
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const a = (i / segs) * Math.PI * 2;
    positions.push(Math.cos(a) * OVAL_ASPECT, Math.sin(a), 0);
    uvs.push(0.5 + Math.cos(a) * 0.5, 0.5 + Math.sin(a) * 0.5);
    if (i > 0) indices.push(0, i, i + 1);
  }
  return build(positions, uvs, indices);
}

/** A round disc on the ground with UV over its bounding box, radius 1. */
export function makeGroundDiscGeo(segs = 56): THREE.BufferGeometry {
  const positions = [0, 0, 0];
  const uvs = [0.5, 0.5];
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const a = (i / segs) * Math.PI * 2;
    positions.push(Math.cos(a), 0, Math.sin(a));
    uvs.push(0.5 + Math.cos(a) * 0.5, 0.5 + Math.sin(a) * 0.5);
    if (i > 0) indices.push(0, i + 1, i);
  }
  return build(positions, uvs, indices);
}

/**
 * A level sector about +Z, outer radius 1: UV.x runs across its angle from the left edge to the right one,
 * UV.y from the inner to the outer radius.
 */
export function makeSectorGeo(halfAngle: number, innerR = 0.22, segs = 40): THREE.BufferGeometry {
  const inner: number[] = [];
  const outer: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const a = -halfAngle + (i / segs) * halfAngle * 2;
    inner.push(Math.sin(a) * innerR, 0, Math.cos(a) * innerR);
    outer.push(Math.sin(a), 0, Math.cos(a));
  }
  return strip(inner, outer, false);
}

/** A level silk ribbon along +Z, length 1 and width 1, with one slow S-curve. */
export function makeRibbonGeo(segs = 32, sway = 0.5): THREE.BufferGeometry {
  const left: number[] = [];
  const right: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const t = i / segs;
    const centre = Math.sin(t * Math.PI * 2) * sway * (1 - t) * t * 4 * 0.5;
    left.push(centre - 0.5, 0, t);
    right.push(centre + 0.5, 0, t);
  }
  return strip(left, right, false);
}

/** A seam line: an upright strip along +Y, length 1 and width 1, with kinks a few widths wide, like a hairline crack. */
export function makeSeamGeo(): THREE.BufferGeometry {
  const kinks = [0, 0.9, -0.6, 0.7, -1.0, 0.4, -0.3, 0];
  const left: number[] = [];
  const right: number[] = [];
  kinks.forEach((k, i) => {
    const t = i / (kinks.length - 1);
    left.push(k * 2.5 - 0.5, t, 0);
    right.push(k * 2.5 + 0.5, t, 0);
  });
  return strip(left, right, false);
}

/** The display case: an open upright tube, radius 1 and height 1. UV.x around, UV.y up. */
export function makeCaseGeo(segs = 40): THREE.BufferGeometry {
  const foot: number[] = [];
  const top: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const a = (i / segs) * Math.PI * 2;
    foot.push(Math.cos(a), 0, Math.sin(a));
    top.push(Math.cos(a), 1, Math.sin(a));
  }
  return strip(foot, top, false);
}

/**
 * The prism spear: a six-sided crystal along +Z from 0 to 1, widest a third of the way, flat-shaded (every
 * facet has its own vertices). UV.x runs from tail to tip, UV.y numbers the facet.
 */
export function makeSpearGeo(sides = 6, waist = 0.34): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  for (let i = 0; i < sides; i++) {
    const a0 = (i / sides) * Math.PI * 2;
    const a1 = ((i + 1) / sides) * Math.PI * 2;
    const x0 = Math.cos(a0) * 0.5;
    const y0 = Math.sin(a0) * 0.5;
    const x1 = Math.cos(a1) * 0.5;
    const y1 = Math.sin(a1) * 0.5;
    const facet = i / sides;
    positions.push(0, 0, 0, x1, y1, waist, x0, y0, waist);
    uvs.push(0, facet, waist, facet, waist, facet);
    positions.push(x0, y0, waist, x1, y1, waist, 0, 0, 1);
    uvs.push(waist, facet, waist, facet, 1, facet);
  }
  return build(positions, uvs, null);
}
