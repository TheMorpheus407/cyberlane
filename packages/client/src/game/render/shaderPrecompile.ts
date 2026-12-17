// Compiles materials against the render target they will actually be drawn into. Three.js keys its
// program cache on the bound target's colour space and tone-mapping state, so calling
// `renderer.compile(scene, camera)` with `renderTarget === null` compiles sRGB variants that an
// HDR offscreen pass (such as `StreetBloom`) discards and recompiles on the first frame.
import * as THREE from "three";

export interface PrecompileRenderer {
  getRenderTarget(): THREE.WebGLRenderTarget | null;
  setRenderTarget(target: THREE.WebGLRenderTarget | null): void;
  compile(scene: THREE.Object3D, camera: THREE.Camera, targetScene?: THREE.Scene | null): Set<THREE.Material>;
}

/**
 * Compiles `root` with `target` bound and always restores the renderer's previous render target,
 * even if compilation throws.
 */
export function compileWithTarget(
  renderer: PrecompileRenderer,
  root: THREE.Object3D,
  camera: THREE.Camera,
  target: THREE.WebGLRenderTarget | null,
  targetScene?: THREE.Scene | null,
): Set<THREE.Material> {
  const previous = renderer.getRenderTarget();
  renderer.setRenderTarget(target);
  try {
    return renderer.compile(root, camera, targetScene);
  } finally {
    renderer.setRenderTarget(previous);
  }
}
