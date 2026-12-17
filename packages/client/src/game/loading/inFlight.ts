// Asset loads under way anywhere in the page: world and figure models, streamed images and textures. The world
// streams its buildings and fixtures by what the camera sees, so the loading screen ends only once nothing is left
// in flight after the start view was drawn (matchLoader.ts).
import * as THREE from "three";

let pending = 0;
let threeLoading = false;
// three's own loaders (GLTFLoader.load, TextureLoader, ImageLoader) report to the default manager.
THREE.DefaultLoadingManager.onStart = () => {
  threeLoading = true;
};
THREE.DefaultLoadingManager.onLoad = () => {
  threeLoading = false;
};

/** Counts one load as under way; call the returned function once, when it has arrived or failed. */
export function startLoad(): () => void {
  pending++;
  let open = true;
  return () => {
    if (!open) return;
    open = false;
    pending--;
  };
}

export function loadsInFlight(): boolean {
  return pending > 0 || threeLoading;
}
