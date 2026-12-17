import * as THREE from "three";

/** True when `object` belongs to `root` and every ancestor up to `root` is visible. */
export function isVisibleInScene(object: THREE.Object3D, root: THREE.Object3D): boolean {
  let cur: THREE.Object3D | null = object;
  while (cur) {
    if (!cur.visible) return false;
    if (cur === root) return true;
    cur = cur.parent;
  }
  return false;
}

/** True when `object` is still attached under `root` regardless of visibility flags. */
export function isAttachedToScene(object: THREE.Object3D, root: THREE.Object3D): boolean {
  let cur: THREE.Object3D | null = object;
  while (cur) {
    if (cur === root) return true;
    cur = cur.parent;
  }
  return false;
}

/**
 * When every slot of a multi-material mesh maps to the same depth/distance material, collapses
 * the array to that single material so Three.js emits one draw call instead of one per group.
 */
export function collapseUniformMaterials<T>(items: readonly T[]): T | T[] {
  if (items.length === 0) return [];
  const first = items[0];
  for (let i = 1; i < items.length; i++) {
    if (items[i] !== first) return items.slice();
  }
  return first;
}
