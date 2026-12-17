// Conservative sub-frustum occluder test for CoreOcclusion (X-ray silhouettes).
// CoreOcclusion is only read by shaders with CORE_CUTAWAY (buildings, raised painted decks,
// cutaway kit scenery, structures, and objective bosses) where a foreground occluder fragment
// lies closer to the camera than an Operative. For each Operative, we build the 6-plane convex
// sub-frustum from the camera through the Operative's padded screen rectangle out to its farthest
// depth, and test candidate occluder AABBs against those 6 half-spaces (exact even when an
// occluder straddles the camera near plane, with zero false negatives).
import * as THREE from "three";
import { sampleField, type Field } from "../world/fields.ts";
import { cityLevels } from "../world/buildings/lowerCity.ts";

const CELL_SIZE = 16;
const FLOATS_PER_BOX = 6;

export interface Aabb {
  minX: number;
  minY: number;
  minZ: number;
  maxX: number;
  maxY: number;
  maxZ: number;
}

/** Six half-space planes (ax + by + cz + d >= 0) forming the camera sub-frustum to an Operative. */
export interface SubFrustum {
  /** 6 planes × 4 floats (a, b, c, d). */
  planes: Float32Array;
  valid: boolean;
}

export function createSubFrustum(): SubFrustum {
  return { planes: new Float32Array(24), valid: false };
}

/**
 * Extracts the 6 half-space planes enclosing every world point that projects inside the Operative's
 * padded screen rect (with `haloPx` margin) at a depth closer than the Operative's farthest corner.
 */
export function buildOperativeSubFrustum(
  minX: number, minY: number, minZ: number, maxX: number, maxY: number, maxZ: number,
  view: THREE.Matrix4, viewProj: THREE.Matrix4, bufW: number, bufH: number, haloPx: number, out: SubFrustum,
): SubFrustum {
  const ve = view.elements;
  const pe = viewProj.elements;
  let ndcMinX = Infinity;
  let ndcMaxX = -Infinity;
  let ndcMinY = Infinity;
  let ndcMaxY = -Infinity;
  let maxDepth = -Infinity;

  for (let i = 0; i < 8; i++) {
    const x = (i & 1) ? maxX : minX;
    const y = (i & 2) ? maxY : minY;
    const z = (i & 4) ? maxZ : minZ;
    const depth = -(ve[2] * x + ve[6] * y + ve[10] * z + ve[14]);
    if (depth > maxDepth) maxDepth = depth;
    const cw = pe[3] * x + pe[7] * y + pe[11] * z + pe[15];
    if (cw <= 0.05) {
      out.valid = false;
      return out;
    }
    const invW = 1 / cw;
    const nx = (pe[0] * x + pe[4] * y + pe[8] * z + pe[12]) * invW;
    const ny = (pe[1] * x + pe[5] * y + pe[9] * z + pe[13]) * invW;
    if (nx < ndcMinX) ndcMinX = nx;
    if (nx > ndcMaxX) ndcMaxX = nx;
    if (ny < ndcMinY) ndcMinY = ny;
    if (ny > ndcMaxY) ndcMaxY = ny;
  }

  const padX = (2 * haloPx) / Math.max(1, bufW);
  const padY = (2 * haloPx) / Math.max(1, bufH);
  ndcMinX -= padX;
  ndcMaxX += padX;
  ndcMinY -= padY;
  ndcMaxY += padY;

  // Row vectors of column-major viewProj: r0=[pe0,pe4,pe8,pe12], r1=[pe1,pe5,pe9,pe13], r2=[pe2,pe6,pe10,pe14], r3=[pe3,pe7,pe11,pe15].
  const pl = out.planes;
  // 0: Left   (x - ndcMinX * w >= 0)
  pl[0] = pe[0] - ndcMinX * pe[3];
  pl[1] = pe[4] - ndcMinX * pe[7];
  pl[2] = pe[8] - ndcMinX * pe[11];
  pl[3] = pe[12] - ndcMinX * pe[15];
  // 1: Right  (ndcMaxX * w - x >= 0)
  pl[4] = ndcMaxX * pe[3] - pe[0];
  pl[5] = ndcMaxX * pe[7] - pe[4];
  pl[6] = ndcMaxX * pe[11] - pe[8];
  pl[7] = ndcMaxX * pe[15] - pe[12];
  // 2: Bottom (y - ndcMinY * w >= 0)
  pl[8] = pe[1] - ndcMinY * pe[3];
  pl[9] = pe[5] - ndcMinY * pe[7];
  pl[10] = pe[9] - ndcMinY * pe[11];
  pl[11] = pe[13] - ndcMinY * pe[15];
  // 3: Top    (ndcMaxY * w - y >= 0)
  pl[12] = ndcMaxY * pe[3] - pe[1];
  pl[13] = ndcMaxY * pe[7] - pe[5];
  pl[14] = ndcMaxY * pe[11] - pe[9];
  pl[15] = ndcMaxY * pe[15] - pe[13];
  // 4: Near   (z + w >= 0)
  pl[16] = pe[2] + pe[3];
  pl[17] = pe[6] + pe[7];
  pl[18] = pe[10] + pe[11];
  pl[19] = pe[14] + pe[15];
  // 5: Far    (depth <= maxDepth  <=>  vz + maxDepth >= 0)
  pl[20] = ve[2];
  pl[21] = ve[6];
  pl[22] = ve[10];
  pl[23] = ve[14] + maxDepth;

  out.valid = true;
  return out;
}

/** Conservative positive-vertex AABB vs 6-plane sub-frustum intersection test. */
export function boxIntersectsSubFrustum(
  minX: number, minY: number, minZ: number, maxX: number, maxY: number, maxZ: number, sf: SubFrustum,
): boolean {
  const pl = sf.planes;
  for (let i = 0; i < 24; i += 4) {
    const a = pl[i];
    const b = pl[i + 1];
    const c = pl[i + 2];
    const px = a >= 0 ? maxX : minX;
    const py = b >= 0 ? maxY : minY;
    const pz = c >= 0 ? maxZ : minZ;
    if (a * px + b * py + c * pz + pl[i + 3] < 0) return false;
  }
  return true;
}

/**
 * True if a raised painted sidewalk/deck slab (`y = cityLevels.deck`, where `walk >= 0`) can lie
 * between the camera and any point of the Operative's padded body footprint.
 */
export function mayHitRaisedDeck(
  walk: Field, opX: number, opZ: number, opRadius: number, camX: number, camY: number, camZ: number,
): boolean {
  const dx = camX - opX;
  const dz = camZ - opZ;
  const dist = Math.hypot(dx, dz);
  if (dist < 0.01) return sampleField(walk, opX, opZ) > -0.5;
  const ux = dx / dist;
  const uz = dz / dist;
  const px = -uz;
  const pz = ux;
  const deck = cityLevels.deck;
  // Project the Operative's feet along the camera ray up to y = deck, plus generous body/halo padding.
  const reach = (deck / Math.max(1, camY)) * dist + opRadius + 1.6;
  const side = opRadius + 1.4;
  for (let step = 0; step <= reach + 0.4; step += 0.7) {
    const cx = opX + ux * step;
    const cz = opZ + uz * step;
    if (sampleField(walk, cx, cz) > -0.45) return true;
    if (sampleField(walk, cx + px * side, cz + pz * side) > -0.45) return true;
    if (sampleField(walk, cx - px * side, cz - pz * side) > -0.45) return true;
  }
  return false;
}

/** Spatial index of static CORE_CUTAWAY world occluder AABBs (buildings, cutaway scenery, lanterns). */
export class OccluderGrid {
  private readonly cols: number;
  private readonly rows: number;
  private readonly cells: number[][];
  private boxes: Float32Array;
  private count = 0;
  private stamps = new Uint32Array(256);
  private stamp = 0;
  private readonly subFrustum = createSubFrustum();

  constructor(mapWidth: number, mapHeight: number, initialCap = 256) {
    this.cols = Math.max(1, Math.ceil(mapWidth / CELL_SIZE));
    this.rows = Math.max(1, Math.ceil(mapHeight / CELL_SIZE));
    this.cells = Array.from({ length: this.cols * this.rows }, () => []);
    this.boxes = new Float32Array(initialCap * FLOATS_PER_BOX);
  }

  get size(): number {
    return this.count;
  }

  addBox(minX: number, minY: number, minZ: number, maxX: number, maxY: number, maxZ: number): void {
    // Shaders gate structure X-ray to world.y >= 0.10; geometry wholly below that cannot occlude an Operative.
    if (maxY < 0.1) return;
    const id = this.count++;
    if (this.count * FLOATS_PER_BOX > this.boxes.length) {
      const next = new Float32Array(this.boxes.length * 2);
      next.set(this.boxes);
      this.boxes = next;
    }
    if (this.count > this.stamps.length) {
      this.stamps = new Uint32Array(this.stamps.length * 2);
    }
    const o = id * FLOATS_PER_BOX;
    this.boxes[o] = minX;
    this.boxes[o + 1] = minY;
    this.boxes[o + 2] = minZ;
    this.boxes[o + 3] = maxX;
    this.boxes[o + 4] = maxY;
    this.boxes[o + 5] = maxZ;

    const c0 = Math.max(0, Math.min(this.cols - 1, Math.floor(minX / CELL_SIZE)));
    const c1 = Math.max(0, Math.min(this.cols - 1, Math.floor(maxX / CELL_SIZE)));
    const r0 = Math.max(0, Math.min(this.rows - 1, Math.floor(minZ / CELL_SIZE)));
    const r1 = Math.max(0, Math.min(this.rows - 1, Math.floor(maxZ / CELL_SIZE)));
    for (let r = r0; r <= r1; r++) {
      const rowOff = r * this.cols;
      for (let c = c0; c <= c1; c++) this.cells[rowOff + c].push(id);
    }
  }

  /**
   * Returns true if any static occluder in the grid, raised deck, or dynamic occluder can possibly
   * render in front of the Operative's generously padded 3D volume on screen.
   */
  isPotentiallyOccluded(
    opX: number, opZ: number, opRadius: number,
    camX: number, camY: number, camZ: number,
    view: THREE.Matrix4, viewProj: THREE.Matrix4,
    bufW: number, bufH: number, haloPx: number,
    dynamic: readonly Aabb[], dynamicCount: number, walk: Field | null = null,
  ): boolean {
    if (walk && mayHitRaisedDeck(walk, opX, opZ, opRadius, camX, camY, camZ)) return true;

    const padXZ = opRadius + 1.4;
    const sf = buildOperativeSubFrustum(
      opX - padXZ, -0.2, opZ - padXZ, opX + padXZ, 3.2, opZ + padXZ,
      view, viewProj, bufW, bufH, haloPx, this.subFrustum,
    );
    if (!sf.valid) return true;

    // 1. Dynamic occluders (visible structures and objective bosses).
    for (let i = 0; i < dynamicCount; i++) {
      const d = dynamic[i];
      if (boxIntersectsSubFrustum(d.minX, d.minY, d.minZ, d.maxX, d.maxY, d.maxZ, sf)) return true;
    }

    // 2. Static occluders in grid cells intersecting the 2D camera-to-Operative corridor.
    const minWX = Math.min(camX, opX - padXZ) - 4;
    const maxWX = Math.max(camX, opX + padXZ) + 4;
    const minWZ = Math.min(camZ, opZ - padXZ) - 4;
    const maxWZ = Math.max(camZ, opZ + padXZ) + 4;
    const c0 = Math.max(0, Math.min(this.cols - 1, Math.floor(minWX / CELL_SIZE)));
    const c1 = Math.max(0, Math.min(this.cols - 1, Math.floor(maxWX / CELL_SIZE)));
    const r0 = Math.max(0, Math.min(this.rows - 1, Math.floor(minWZ / CELL_SIZE)));
    const r1 = Math.max(0, Math.min(this.rows - 1, Math.floor(maxWZ / CELL_SIZE)));

    const stamp = ++this.stamp;
    const boxes = this.boxes;
    const stamps = this.stamps;
    for (let r = r0; r <= r1; r++) {
      const rowOff = r * this.cols;
      for (let c = c0; c <= c1; c++) {
        const list = this.cells[rowOff + c];
        for (let i = 0; i < list.length; i++) {
          const id = list[i];
          if (stamps[id] === stamp) continue;
          stamps[id] = stamp;
          const o = id * FLOATS_PER_BOX;
          if (boxIntersectsSubFrustum(
            boxes[o], boxes[o + 1], boxes[o + 2],
            boxes[o + 3], boxes[o + 4], boxes[o + 5],
            sf,
          )) return true;
        }
      }
    }
    return false;
  }
}
