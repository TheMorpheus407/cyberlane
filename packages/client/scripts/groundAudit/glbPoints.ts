// The triangles of a delivered GLB as plain numbers, with every node transform applied (as three.js sees the scene
// after updateMatrixWorld), for the ground audit. Float positions only: the world's GLBs carry no compression.
import { readFileSync } from "node:fs";
import type { ModelShape } from "../../src/game/world/groundAudit/shape.ts";
import { modelShape } from "../../src/game/world/groundAudit/shape.ts";

interface Gltf {
  scene?: number;
  scenes: { nodes: number[] }[];
  nodes: { mesh?: number; children?: number[]; matrix?: number[]; translation?: number[]; rotation?: number[]; scale?: number[] }[];
  meshes: { primitives: { attributes: { POSITION: number }; indices?: number; mode?: number }[] }[];
  accessors: { bufferView: number; byteOffset?: number; componentType: number; count: number; type: string }[];
  bufferViews: { byteOffset?: number; byteStride?: number }[];
}

type Mat = number[];

function compose(t: number[] = [0, 0, 0], r: number[] = [0, 0, 0, 1], s: number[] = [1, 1, 1]): Mat {
  const [x, y, z, w] = r;
  const [sx, sy, sz] = s;
  return [
    (1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0,
    2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
    2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0,
    t[0], t[1], t[2], 1,
  ];
}

function multiply(a: Mat, b: Mat): Mat {
  const out = new Array<number>(16).fill(0);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return out;
}

const shapes = new Map<string, ModelShape>();

/** The model's triangles in scene space (metres, +Y up), read once per file. */
export function glbShape(path: string): ModelShape {
  const known = shapes.get(path);
  if (known) return known;
  const file = readFileSync(path);
  const jsonLength = file.readUInt32LE(12);
  const gltf = JSON.parse(file.toString("utf8", 20, 20 + jsonLength)) as Gltf;
  const binStart = 20 + jsonLength + 8;
  const view = (index: number): { at: number; stride: number } => {
    const a = gltf.accessors[index];
    const bv = gltf.bufferViews[a.bufferView];
    return { at: binStart + (bv.byteOffset ?? 0) + (a.byteOffset ?? 0), stride: bv.byteStride ?? 0 };
  };
  const positions: number[] = [];
  const triangles: number[] = [];
  const visit = (index: number, parent: Mat): void => {
    const node = gltf.nodes[index];
    const world = multiply(parent, node.matrix ?? compose(node.translation, node.rotation, node.scale));
    for (const primitive of node.mesh === undefined ? [] : gltf.meshes[node.mesh].primitives) {
      if ((primitive.mode ?? 4) !== 4) continue;
      const accessor = gltf.accessors[primitive.attributes.POSITION];
      const { at, stride } = view(primitive.attributes.POSITION);
      const first = positions.length / 3;
      for (let i = 0; i < accessor.count; i++) {
        const o = at + i * (stride || 12);
        const x = file.readFloatLE(o), y = file.readFloatLE(o + 4), z = file.readFloatLE(o + 8);
        positions.push(
          world[0] * x + world[4] * y + world[8] * z + world[12],
          world[1] * x + world[5] * y + world[9] * z + world[13],
          world[2] * x + world[6] * y + world[10] * z + world[14],
        );
      }
      if (primitive.indices === undefined) {
        for (let i = 0; i < accessor.count; i++) triangles.push(first + i);
        continue;
      }
      const ia = gltf.accessors[primitive.indices];
      const iv = view(primitive.indices);
      const size = ia.componentType === 5125 ? 4 : ia.componentType === 5123 ? 2 : 1;
      for (let i = 0; i < ia.count; i++) {
        const o = iv.at + i * size;
        triangles.push(first + (size === 4 ? file.readUInt32LE(o) : size === 2 ? file.readUInt16LE(o) : file.readUInt8(o)));
      }
    }
    for (const child of node.children ?? []) visit(child, world);
  };
  for (const root of gltf.scenes[gltf.scene ?? 0].nodes) visit(root, compose());
  const shape = modelShape(new Float32Array(positions), new Uint32Array(triangles));
  shapes.set(path, shape);
  return shape;
}
