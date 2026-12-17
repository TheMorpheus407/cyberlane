// Runtime texture loader for SUDO's Higgsfield-generated seamless calligraphy plasma flow noise
// (`art/vfx/gen/sudo/fx_noise_flow.webp`) and ultimate cut-in banner (`art/vfx/gen/sudo/cutin_sudo.webp`).
// Starts immediately with a clean procedural fallback DataTexture so the first frame never stalls or flickers.
import * as THREE from "three";
import { startLoad } from "../loading/inFlight.ts";

let cachedFlowTex: THREE.Texture | null = null;

function makeFallbackFlowTexture(): THREE.DataTexture {
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const u = (x / size) * Math.PI * 2;
      const v = (y / size) * Math.PI * 2;
      const r = 0.5 + 0.35 * Math.sin(u * 2 + Math.sin(v * 3)) + 0.15 * Math.cos(u * 5 - v * 2);
      const g = 0.5 + 0.35 * Math.sin(u * 3 - Math.cos(v * 2) + 1.4) + 0.15 * Math.sin(v * 6);
      const b = 0.5 + 0.45 * Math.sin(u * 6 + v * 4);
      const idx = (y * size + x) * 4;
      data[idx] = Math.max(0, Math.min(255, Math.round(r * 255)));
      data[idx + 1] = Math.max(0, Math.min(255, Math.round(g * 255)));
      data[idx + 2] = Math.max(0, Math.min(255, Math.round(b * 255)));
      data[idx + 3] = 255;
    }
  }
  const tex = new THREE.DataTexture(data, size, size);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.generateMipmaps = true;
  tex.colorSpace = THREE.NoColorSpace;
  tex.needsUpdate = true;
  return tex;
}

/** Shared seamless anime plasma flow texture (`R` primary streaks, `G` secondary octave, `B` fine crisp detail). */
export function sudoFlowNoiseTexture(): THREE.Texture {
  if (cachedFlowTex) return cachedFlowTex;
  const tex: THREE.Texture = makeFallbackFlowTexture();
  cachedFlowTex = tex;

  if (typeof Image !== "undefined") {
    const url = new URL("../../../../../art/vfx/gen/sudo/fx_noise_flow.webp", import.meta.url).href;
    const img = new Image();
    img.crossOrigin = "anonymous";
    const loaded = startLoad();
    img.addEventListener("load", loaded);
    img.addEventListener("error", loaded);
    img.onload = () => {
      tex.image = img;
      tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
      tex.minFilter = THREE.LinearMipmapLinearFilter;
      tex.magFilter = THREE.LinearFilter;
      tex.generateMipmaps = true;
      tex.needsUpdate = true;
    };
    img.src = url;
  }
  return tex;
}

/** Resolved URL for SUDO's Higgsfield-generated ultimate cut-in artwork. */
export function sudoCutInArtUrl(): string {
  return new URL("../../../../../art/vfx/gen/sudo/cutin_sudo.webp", import.meta.url).href;
}
