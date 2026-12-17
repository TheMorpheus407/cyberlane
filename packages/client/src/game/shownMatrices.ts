// three's scene.updateMatrixWorld walks every object of the scene each frame, also the hidden ones: in a match about
// three quarters of them (pooled effects waiting to be used, the bones of figures outside the view). A hidden object
// is not drawn, and the code that needs a hidden object's place asks for it (getWorldPosition, updateWorldMatrix),
// which computes it then. So the frame brings only shown objects up to date, by three's own rule; a hidden one
// catches up in the frame that shows it.
import * as THREE from "three";

const plainUpdate = THREE.Object3D.prototype.updateMatrixWorld;

export function updateShownMatrices(object: THREE.Object3D, force = false): void {
  // Kinds with a rule of their own (skinned meshes, cameras) keep it, for themselves and the few objects below them.
  if (object.updateMatrixWorld !== plainUpdate) {
    object.updateMatrixWorld(force);
    return;
  }
  if (object.matrixAutoUpdate) object.updateMatrix();
  if (object.matrixWorldNeedsUpdate || force) {
    if (object.matrixWorldAutoUpdate) {
      if (object.parent === null) object.matrixWorld.copy(object.matrix);
      else object.matrixWorld.multiplyMatrices(object.parent.matrixWorld, object.matrix);
    }
    object.matrixWorldNeedsUpdate = false;
    force = true;
  }
  for (const child of object.children) if (child.visible) updateShownMatrices(child, force);
}
