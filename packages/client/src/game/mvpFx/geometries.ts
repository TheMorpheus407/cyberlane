// The two meshes MVP's kit adds to the shared ones; her gears and emblems are drawn on the shared unit quad.
import * as THREE from "three";

/** A flat strip from the origin along +Z, one unit long and one wide. UV.x runs from tail to tip, UV.y across. */
export function makeStripGeo(): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(new Float32Array([-0.5, 0, 0, 0.5, 0, 0, 0.5, 0, 1, -0.5, 0, 1]), 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(new Float32Array([0, 0, 0, 1, 1, 1, 1, 0]), 2));
  geo.setIndex([0, 2, 1, 0, 3, 2]);
  geo.computeVertexNormals();
  return geo;
}

/** A flat annulus in XZ with outer radius 1. UV.x runs around it with 0.5 on +Z, UV.y from the inner edge out. */
export function makeAnnulusGeo(innerR = 0.55, segs = 96): THREE.BufferGeometry {
  const positions = new Float32Array((segs + 1) * 2 * 3);
  const uvs = new Float32Array((segs + 1) * 2 * 2);
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const ang = (u - 0.5) * Math.PI * 2;
    for (let j = 0; j < 2; j++) {
      const r = j === 0 ? innerR : 1;
      const k = i * 2 + j;
      positions.set([Math.sin(ang) * r, 0, Math.cos(ang) * r], k * 3);
      uvs.set([u, j], k * 2);
    }
    if (i < segs) indices.push(i * 2, i * 2 + 2, i * 2 + 3, i * 2, i * 2 + 3, i * 2 + 1);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}
