// The few meshes LUX's effects are drawn on. Her signs are distance fields on quads (`glyphShader.ts`), so the
// geometry stays plain: two quads, the S-curve as a ribbon, a cone and a blade of light, a beam.
// All are unit-sized and placed by scale; ribbons carry UV.x along and UV.y across.
import * as THREE from "three";

function build(positions: number[], uvs: number[], indices: number[]): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** A strip of quads between two rows of points; row `a` gets UV.y 0, row `b` UV.y 1. */
function strip(a: readonly THREE.Vector3[], b: readonly THREE.Vector3[]): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const last = a.length - 1;
  for (let i = 0; i <= last; i++) {
    positions.push(a[i].x, a[i].y, a[i].z, b[i].x, b[i].y, b[i].z);
    uvs.push(i / last, 0, i / last, 1);
    if (i < last) indices.push(i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 1, i * 2 + 3, i * 2 + 2);
  }
  return build(positions, uvs, indices);
}

/** Lies on the road: x and z in -1..1, UV.y grows with +Z (forward for a decal that has a direction). */
export function makeGroundQuadGeo(): THREE.BufferGeometry {
  return build([-1, 0, -1, 1, 0, -1, -1, 0, 1, 1, 0, 1], [0, 0, 1, 0, 0, 1, 1, 1], [0, 2, 1, 1, 2, 3]);
}

/** Stands in the world or faces the camera: x and y in -1..1. */
export function makeUprightQuadGeo(): THREE.BufferGeometry {
  return build([-1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0], [0, 0, 1, 0, 0, 1, 1, 1], [0, 1, 2, 1, 3, 2]);
}

/** Sideways offset of the S-curve's centre line at `t` (0 tail to 1 tip), for a curve of length 1. */
export function sCurveOffset(t: number): number {
  return 0.2 * Math.sin(t * Math.PI * 2) * Math.pow(Math.max(0, Math.sin(t * Math.PI)), 0.6);
}

/**
 * Her S-curve: one long double bend along +Z from 0 to 1, swinging to both sides and rising a little in the
 * middle. The ribbon is banked, so it shows its face from above and from the side.
 */
export function makeSCurveGeo(segs = 48): THREE.BufferGeometry {
  const a: THREE.Vector3[] = [];
  const b: THREE.Vector3[] = [];
  const tangent = new THREE.Vector3();
  const across = new THREE.Vector3();
  const up = new THREE.Vector3(0, 1, 0);
  for (let i = 0; i <= segs; i++) {
    const t = i / segs;
    const dt = 1e-3;
    const centre = new THREE.Vector3(sCurveOffset(t), 0.07 * Math.sin(t * Math.PI), t);
    tangent.set(sCurveOffset(t + dt) - sCurveOffset(t - dt), 0, 2 * dt).normalize();
    across.crossVectors(up, tangent).normalize().multiplyScalar(0.034).addScaledVector(up, 0.02);
    a.push(centre.clone().sub(across));
    b.push(centre.clone().add(across));
  }
  return strip(a, b);
}

/** A spotlight's cone of haze: radius 1 on the road, narrow at the lamp at height 1. UV.y 0 on the road. */
export function makeLightConeGeo(segs = 32): THREE.BufferGeometry {
  const geo = new THREE.CylinderGeometry(0.1, 1, 1, segs, 1, true);
  geo.translate(0, 0.5, 0);
  return geo;
}

/** One blade of a key light: from the lamp at (0, 1, 0) down to the road at +Z = 1, widening as it falls. */
export function makeLightBladeGeo(): THREE.BufferGeometry {
  return build([-0.5, 0, 1, 0.5, 0, 1, -0.06, 1, 0, 0.06, 1, 0], [0, 0, 1, 0, 0, 1, 1, 1], [0, 1, 2, 1, 3, 2]);
}

/** A beam along +Z from 0 to 1: two crossed bands, so it has a face from every side. */
export function makeBeamGeo(): THREE.BufferGeometry {
  return build(
    [-1, 0, 0, 1, 0, 0, -1, 0, 1, 1, 0, 1, 0, -1, 0, 0, 1, 0, 0, -1, 1, 0, 1, 1],
    [0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1],
    [0, 2, 1, 1, 2, 3, 4, 6, 5, 5, 6, 7],
  );
}
