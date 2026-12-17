import * as THREE from "three";

// Bit zero belongs to fallen bodies. Mark the full footprint, including the parts behind opaque scenery.
export function markSelfSurface(mesh: THREE.Mesh, material: THREE.Material): void {
  mesh.renderOrder = 10;
  material.stencilWrite = true;
  material.stencilRef = 2;
  material.stencilWriteMask = 2;
  material.stencilZFail = THREE.ReplaceStencilOp;
  material.stencilZPass = THREE.ReplaceStencilOp;
}

export function occludedSelf(material: THREE.Material): void {
  material.side = THREE.BackSide;
  material.transparent = true;
  material.depthWrite = false;
  material.depthFunc = THREE.GreaterDepth;
  material.stencilWrite = true;
  material.stencilRef = 0;
  material.stencilFuncMask = 2;
  material.stencilWriteMask = 0;
  material.stencilFunc = THREE.EqualStencilFunc;
}
