// Merges static world-kit outline instances sharing (clip, holes, renderOrder, spatial tile)
// into one world-space BufferGeometry per tile, preserving the exact mat3(m) * outlineNormal
// transform of kitOutlineVert while collapsing per-part outline draw calls and materials.
import * as THREE from "three";

export interface OutlinePiece {
  geometry: THREE.BufferGeometry;
  matrices: readonly THREE.Matrix4[];
}

/**
 * Bakes static outline instances into one indexed BufferGeometry with `position` and `outlineNormal`.
 * Uses the exact upper-3x3 matrix multiplication `mat3(m) * outlineNormal` from `kitOutlineVert`.
 */
export function mergeOutlinePieces(pieces: readonly OutlinePiece[]): THREE.BufferGeometry | null {
  let totalVerts = 0;
  let totalIndices = 0;
  for (const p of pieces) {
    const pos = p.geometry.getAttribute("position");
    const on = p.geometry.getAttribute("outlineNormal");
    if (!pos || !on || p.matrices.length === 0) continue;
    totalVerts += pos.count * p.matrices.length;
    totalIndices += (p.geometry.index ? p.geometry.index.count : pos.count) * p.matrices.length;
  }
  if (totalVerts === 0 || totalIndices === 0) return null;

  const positions = new Float32Array(totalVerts * 3);
  const normals = new Float32Array(totalVerts * 3);
  const indices = totalVerts > 65535 ? new Uint32Array(totalIndices) : new Uint16Array(totalIndices);

  let vOff = 0;
  let iOff = 0;
  for (const p of pieces) {
    const pos = p.geometry.getAttribute("position");
    const on = p.geometry.getAttribute("outlineNormal");
    if (!pos || !on || p.matrices.length === 0) continue;
    const srcIdx = p.geometry.index;
    const vCount = pos.count;
    for (const mat of p.matrices) {
      const e = mat.elements;
      const m0 = e[0], m1 = e[1], m2 = e[2];
      const m4 = e[4], m5 = e[5], m6 = e[6];
      const m8 = e[8], m9 = e[9], m10 = e[10];
      const m12 = e[12], m13 = e[13], m14 = e[14];
      const baseV = vOff;
      for (let v = 0; v < vCount; v++) {
        const px = pos.getX(v), py = pos.getY(v), pz = pos.getZ(v);
        const o3 = vOff * 3;
        positions[o3] = m0 * px + m4 * py + m8 * pz + m12;
        positions[o3 + 1] = m1 * px + m5 * py + m9 * pz + m13;
        positions[o3 + 2] = m2 * px + m6 * py + m10 * pz + m14;

        const nx = on.getX(v), ny = on.getY(v), nz = on.getZ(v);
        normals[o3] = m0 * nx + m4 * ny + m8 * nz;
        normals[o3 + 1] = m1 * nx + m5 * ny + m9 * nz;
        normals[o3 + 2] = m2 * nx + m6 * ny + m10 * nz;
        vOff++;
      }
      if (srcIdx) {
        const ic = srcIdx.count;
        for (let k = 0; k < ic; k++) indices[iOff++] = baseV + srcIdx.getX(k);
      } else {
        for (let k = 0; k < vCount; k++) indices[iOff++] = baseV + k;
      }
    }
  }

  const out = new THREE.BufferGeometry();
  out.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  out.setAttribute("outlineNormal", new THREE.BufferAttribute(normals, 3));
  out.setIndex(new THREE.BufferAttribute(indices, 1));
  out.computeBoundingBox();
  out.computeBoundingSphere();
  return out;
}
