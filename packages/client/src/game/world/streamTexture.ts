import * as THREE from "three";
import { startLoad } from "../loading/inFlight.ts";
import { canvasBrush } from "./paint.ts";

/** Match start can use the base coat while the browser fetches and decodes the painted layer. */
export function streamTexture(url: string, coat: string): THREE.Texture {
  const g = canvasBrush(2, 2);
  g.fillStyle = coat;
  g.fillRect(0, 0, 2, 2);
  const texture = new THREE.Texture<HTMLCanvasElement | HTMLImageElement>(g.canvas);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.needsUpdate = true;
  const image = new Image();
  image.decoding = "async";
  const loaded = startLoad();
  image.addEventListener("load", loaded);
  image.addEventListener("error", loaded);
  image.onload = () => {
    // WebGL allocates immutable mip storage on first use, including the temporary coat.
    texture.dispose();
    texture.image = image;
    texture.needsUpdate = true;
  };
  texture.addEventListener("dispose", () => { image.onload = null; });
  image.src = url;
  return texture;
}
