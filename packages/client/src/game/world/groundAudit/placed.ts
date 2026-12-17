// A placed object's model in map space: the installer's transform applied to its vertices, and the oriented box it fills.
import type { Install, PlacedObject } from "./inventory.ts";
import type { ModelShape, Vec3 } from "./shape.ts";

/** An oriented box on the map: centre, yaw (three.js, local +Z = (sin, cos)), half width and half depth, height range. */
export interface Box {
  x: number;
  y: number;
  yaw: number;
  halfWidth: number;
  halfDepth: number;
  bottom: number;
  top: number;
}

export interface Placed {
  object: PlacedObject;
  shape: ModelShape;
  /** World position (x, height, map y) of model vertex i. */
  point(i: number): Vec3;
  box: Box;
  /** The footprint of its lowest eighth (walls and legs without awnings), over the full height range. */
  footing: Box;
  label: string;
}

/** Per-axis scale and the model point that lands on the install position (and its height). */
export function frame(install: Install, shape: ModelShape): { scale: Vec3; pivot: Vec3; lift: number } {
  if (install.kind === "origin") return { scale: [install.sx, install.sy, install.sz], pivot: [0, 0, 0], lift: install.elev };
  const size = [0, 1, 2].map(k => Math.max(1e-6, shape.max[k] - shape.min[k]));
  const pivot: Vec3 = [(shape.min[0] + shape.max[0]) / 2, shape.min[1], (shape.min[2] + shape.max[2]) / 2];
  if (install.kind === "fill") return { scale: [install.width / size[0], install.height / size[1], install.depth / size[2]], pivot, lift: install.bottom };
  const s = Math.min(install.width / size[0], install.depth / size[2], install.height / size[1]);
  return { scale: [s, s, s], pivot, lift: install.bottom };
}

export function placeModel(object: PlacedObject, shape: ModelShape): Placed {
  const { install } = object;
  const { scale, pivot, lift } = frame(install, shape);
  const c = Math.cos(install.yaw), s = Math.sin(install.yaw);
  const local = (x: number, y: number, z: number): Vec3 => [(x - pivot[0]) * scale[0], (y - pivot[1]) * scale[1] + lift, (z - pivot[2]) * scale[2]];
  const toMap = (lx: number, lz: number): [number, number] => [install.x + lx * c + lz * s, install.y - lx * s + lz * c];
  const lo = local(shape.min[0], shape.min[1], shape.min[2]);
  const hi = local(shape.max[0], shape.max[1], shape.max[2]);
  const boxOf = (a: Vec3, b: Vec3): Box => {
    const [x, y] = toMap((a[0] + b[0]) / 2, (a[2] + b[2]) / 2);
    return { x, y, yaw: install.yaw, halfWidth: Math.abs(b[0] - a[0]) / 2, halfDepth: Math.abs(b[2] - a[2]) / 2, bottom: lo[1], top: hi[1] };
  };
  const { base } = shape;
  return {
    object,
    shape,
    point(i) {
      const p = shape.positions;
      const [lx, ly, lz] = local(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
      const [x, y] = toMap(lx, lz);
      return [x, ly, y];
    },
    box: boxOf(lo, hi),
    footing: boxOf(local(base.min[0], shape.min[1], base.min[1]), local(base.max[0], shape.min[1], base.max[1])),
    label: `${object.family}:${object.name}@${install.x.toFixed(1)},${install.y.toFixed(1)}`,
  };
}

/** Whether a map point lies within a box's footprint, grown by `margin`. */
export function inBox(b: Box, x: number, y: number, margin = 0): boolean {
  const dx = x - b.x, dy = y - b.y;
  const c = Math.cos(b.yaw), s = Math.sin(b.yaw);
  return Math.abs(dx * c - dy * s) <= b.halfWidth + margin && Math.abs(dx * s + dy * c) <= b.halfDepth + margin;
}

/** How far two footprints reach into each other (separating axes; 0 or less: apart). */
export function penetration(a: Box, b: Box): number {
  let depth = Infinity;
  for (const yaw of [a.yaw, b.yaw]) for (const [ax, ay] of [[Math.cos(yaw), -Math.sin(yaw)], [Math.sin(yaw), Math.cos(yaw)]]) {
    const reach = (q: Box): number => {
      const c = Math.cos(q.yaw), s = Math.sin(q.yaw);
      return q.halfWidth * Math.abs(c * ax - s * ay) + q.halfDepth * Math.abs(s * ax + c * ay);
    };
    const gap = Math.abs((a.x - b.x) * ax + (a.y - b.y) * ay);
    depth = Math.min(depth, reach(a) + reach(b) - gap);
  }
  return depth;
}
