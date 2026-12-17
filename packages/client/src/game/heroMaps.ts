// Shared texture loader for opted-in hero figure shader maps (`art/models/operatives/<id>/maps/`).
// Loaded once per figure id and shared across match instances and close-view stages.
import * as THREE from "three";
import type { HeroRenderConfig } from "./heroRenderConfig.ts";

export interface HeroMapBundle {
  ramp: THREE.Texture;
  faceData: THREE.Texture | null;
  hairShift: THREE.Texture | null;
}

const texLoader = new THREE.TextureLoader();
const bundleCache = new Map<string, Promise<HeroMapBundle>>();

function makeFallbackRamp(): THREE.DataTexture {
  const data = new Uint8Array([150, 155, 195, 255, 255, 255, 255, 255]);
  const t = new THREE.DataTexture(data, 2, 1, THREE.RGBAFormat);
  t.colorSpace = THREE.SRGBColorSpace;
  t.minFilter = THREE.LinearFilter;
  t.magFilter = THREE.LinearFilter;
  t.wrapS = THREE.ClampToEdgeWrapping;
  t.wrapT = THREE.ClampToEdgeWrapping;
  t.generateMipmaps = false;
  t.needsUpdate = true;
  return t;
}

export const FALLBACK_RAMP_TEX = makeFallbackRamp();

export const NEUTRAL_FACE_DATA_TEX = (() => {
  // R = 0.5 (neutral), G = 0 (no eye mask), B = 0 (no blush), A = 128 (medium feather)
  const t = new THREE.DataTexture(new Uint8Array([128, 0, 0, 128]), 1, 1, THREE.RGBAFormat);
  t.colorSpace = THREE.NoColorSpace;
  t.needsUpdate = true;
  return t;
})();

export const NEUTRAL_HAIR_SHIFT_TEX = (() => {
  const t = new THREE.DataTexture(new Uint8Array([128, 128, 180, 255]), 1, 1, THREE.RGBAFormat);
  t.colorSpace = THREE.NoColorSpace;
  t.wrapS = THREE.RepeatWrapping;
  t.wrapT = THREE.RepeatWrapping;
  t.needsUpdate = true;
  return t;
})();

export const DUMMY_DEPTH_TEX = (() => {
  const t = new THREE.DataTexture(new Uint8Array([255, 255, 255, 255]), 1, 1, THREE.RGBAFormat);
  t.colorSpace = THREE.NoColorSpace;
  t.needsUpdate = true;
  return t;
})();

async function loadTex(
  url: string | undefined,
  opts: { srgb: boolean; repeat?: boolean; mipmaps?: boolean },
): Promise<THREE.Texture | null> {
  if (!url) return null;
  try {
    const tex = await texLoader.loadAsync(url);
    tex.colorSpace = opts.srgb ? THREE.SRGBColorSpace : THREE.NoColorSpace;
    tex.flipY = false;
    tex.wrapS = opts.repeat ? THREE.RepeatWrapping : THREE.ClampToEdgeWrapping;
    tex.wrapT = opts.repeat ? THREE.RepeatWrapping : THREE.ClampToEdgeWrapping;
    if (opts.mipmaps === false) {
      tex.generateMipmaps = false;
      tex.minFilter = THREE.LinearFilter;
      tex.magFilter = THREE.LinearFilter;
    } else {
      tex.minFilter = THREE.LinearMipmapLinearFilter;
      tex.magFilter = THREE.LinearFilter;
      tex.anisotropy = 4;
    }
    tex.needsUpdate = true;
    return tex;
  } catch (err) {
    console.warn(`Hero map failed to load (${url}):`, err);
    return null;
  }
}

/** Load and cache all shader data maps declared in `config` for an opted-in hero figure. */
export function loadHeroMaps(config: HeroRenderConfig): Promise<HeroMapBundle> {
  const cached = bundleCache.get(config.id);
  if (cached) return cached;
  const p = (async (): Promise<HeroMapBundle> => {
    const assets = await import("../assets.ts");
    const mapUrls = assets.FIGURE_HERO_MAPS[config.id] ?? {};
    const [ramp, faceData, hairShift] = await Promise.all([
      loadTex(mapUrls[config.maps.ramp], { srgb: true, repeat: false, mipmaps: false }),
      loadTex(config.maps.faceData ? mapUrls[config.maps.faceData] : undefined, { srgb: false, repeat: false, mipmaps: false }),
      loadTex(config.maps.hairShift ? mapUrls[config.maps.hairShift] : undefined, { srgb: false, repeat: true, mipmaps: true }),
    ]);
    return {
      ramp: ramp ?? FALLBACK_RAMP_TEX,
      faceData,
      hairShift,
    };
  })();
  bundleCache.set(config.id, p);
  return p;
}
