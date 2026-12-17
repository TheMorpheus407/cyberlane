// Meshes of AFK's effects: a ground plate, a rail and a keycap block. Everything else is drawn by their shaders.
import * as THREE from "three";

function build(positions: number[], uvs: number[], indices: number[]): THREE.BufferGeometry {
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** A square lying in the XZ plane, half size 1, facing up. UV (0..1) with v along +Z. */
export function makePlateGeo(): THREE.BufferGeometry {
  return build([-1, 0, -1, 1, 0, -1, -1, 0, 1, 1, 0, 1], [0, 0, 1, 0, 0, 1, 1, 1], [0, 2, 1, 1, 2, 3]);
}

/**
 * A line along +Z from 0 to 1: two crossed quads of width 1, so it has width from above and from the side.
 * UV.x along, UV.y across.
 */
export function makeRailGeo(): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  for (const [ax, ay] of [
    [1, 0],
    [0, 1],
  ]) {
    const base = positions.length / 3;
    positions.push(-0.5 * ax, -0.5 * ay, 0, 0.5 * ax, 0.5 * ay, 0, -0.5 * ax, -0.5 * ay, 1, 0.5 * ax, 0.5 * ay, 1);
    uvs.push(0, 0, 0, 1, 1, 0, 1, 1);
    indices.push(base, base + 1, base + 3, base, base + 3, base + 2);
  }
  return build(positions, uvs, indices);
}

/**
 * A keycap: a square block that narrows toward its top, 1 wide and 0.56 high, centred. The top face has UV in
 * (0..1), the four sides have UV.x in (2..3) with v up, so the shader can tell them apart.
 */
export function makeKeycapGeo(): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const bottom = 0.5;
  const top = 0.37;
  const y0 = -0.28;
  const y1 = 0.28;
  const quad = (p: readonly (readonly number[])[], uv: readonly (readonly number[])[]): void => {
    const base = positions.length / 3;
    for (let i = 0; i < 4; i++) {
      positions.push(p[i][0], p[i][1], p[i][2]);
      uvs.push(uv[i][0], uv[i][1]);
    }
    indices.push(base, base + 1, base + 2, base, base + 2, base + 3);
  };
  const corners = [
    [-1, -1],
    [-1, 1],
    [1, 1],
    [1, -1],
  ];
  for (let i = 0; i < 4; i++) {
    const [ax, az] = corners[i];
    const [bx, bz] = corners[(i + 1) % 4];
    quad(
      [
        [ax * bottom, y0, az * bottom],
        [bx * bottom, y0, bz * bottom],
        [bx * top, y1, bz * top],
        [ax * top, y1, az * top],
      ],
      [
        [2, 0],
        [3, 0],
        [3, 1],
        [2, 1],
      ],
    );
  }
  // The top is drawn last: the block does not write depth, and from the match camera the top is always in front.
  quad(
    [
      [-top, y1, -top],
      [-top, y1, top],
      [top, y1, top],
      [top, y1, -top],
    ],
    [
      [0, 0],
      [0, 1],
      [1, 1],
      [1, 0],
    ],
  );
  return build(positions, uvs, indices);
}
