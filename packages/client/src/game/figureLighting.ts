// Clean, decoupled lighting parameters shared by opted-in hero figure shaders.
// World lighting passes (e.g. `look-target`) can drive these uniforms directly without touching figure internals.
import * as THREE from "three";
import { toonLight } from "./toon.ts";

export interface FigureLightingUniforms {
  keyDir: { value: THREE.Vector3 };
  keyColor: { value: THREE.Color };
  ambientSky: { value: THREE.Color };
  ambientGround: { value: THREE.Color };
  rimKeyColor: { value: THREE.Color };
  rimFillColor: { value: THREE.Color };
  rimIntensity: { value: number };
  shadowStrength: { value: number };
  emissiveGain: { value: number };
}

export interface FigureLightingPatch {
  keyDir?: THREE.Vector3 | readonly [number, number, number];
  keyColor?: THREE.ColorRepresentation;
  ambientSky?: THREE.ColorRepresentation;
  ambientGround?: THREE.ColorRepresentation;
  rimKeyColor?: THREE.ColorRepresentation;
  rimFillColor?: THREE.ColorRepresentation;
  rimIntensity?: number;
  shadowStrength?: number;
  emissiveGain?: number;
}

/** Shared lighting parameters for match-camera hero figures; defaults align with `toonLight`. */
export const matchFigureLighting: FigureLightingUniforms = {
  keyDir: { value: toonLight.dir.value.clone().normalize() },
  keyColor: { value: new THREE.Color(1.03, 0.99, 0.96) },
  ambientSky: { value: new THREE.Color(0.56, 0.72, 0.98) },
  ambientGround: { value: new THREE.Color(0.24, 0.30, 0.48) },
  rimKeyColor: { value: new THREE.Color(0.86, 0.95, 1.0) },
  rimFillColor: { value: new THREE.Color(1.0, 0.72, 0.56) },
  rimIntensity: { value: 1.05 },
  shadowStrength: { value: 1.0 },
  emissiveGain: { value: 1.95 },
};

/** Create an independent lighting uniform block for a close 3D presentation stage. */
export function createStageFigureLighting(): FigureLightingUniforms {
  return {
    // Flattering 3/4 warm sunset key from upper-front-left so face SDF casts a gentle curved cheek shadow
    // while hair angel-ring specular sits cleanly across the bangs and crown.
    keyDir: { value: new THREE.Vector3(-0.54, 0.34, 0.77).normalize() },
    keyColor: { value: new THREE.Color(1.03, 0.98, 0.94) },
    ambientSky: { value: new THREE.Color(0.48, 0.68, 1.0) },
    ambientGround: { value: new THREE.Color(0.22, 0.64, 0.94) },
    rimKeyColor: { value: new THREE.Color(1.0, 0.66, 0.38) },
    rimFillColor: { value: new THREE.Color(0.42, 0.80, 1.0) },
    rimIntensity: { value: 0.92 },
    shadowStrength: { value: 1.0 },
    emissiveGain: { value: 1.72 },
  };
}

/** Update any subset of a FigureLightingUniforms block cleanly (callable by external lighting passes). */
export function applyFigureLighting(target: FigureLightingUniforms, patch: FigureLightingPatch): void {
  if (patch.keyDir) {
    if (patch.keyDir instanceof THREE.Vector3) target.keyDir.value.copy(patch.keyDir).normalize();
    else target.keyDir.value.set(patch.keyDir[0], patch.keyDir[1], patch.keyDir[2]).normalize();
  }
  if (patch.keyColor !== undefined) target.keyColor.value.set(patch.keyColor);
  if (patch.ambientSky !== undefined) target.ambientSky.value.set(patch.ambientSky);
  if (patch.ambientGround !== undefined) target.ambientGround.value.set(patch.ambientGround);
  if (patch.rimKeyColor !== undefined) target.rimKeyColor.value.set(patch.rimKeyColor);
  if (patch.rimFillColor !== undefined) target.rimFillColor.value.set(patch.rimFillColor);
  if (patch.rimIntensity !== undefined) target.rimIntensity.value = patch.rimIntensity;
  if (patch.shadowStrength !== undefined) target.shadowStrength.value = patch.shadowStrength;
  if (patch.emissiveGain !== undefined) target.emissiveGain.value = patch.emissiveGain;
}

/** Sync match hero lighting direction with `toonLight` if world lighting updates `toonLight`. */
export function syncMatchLightingFromToon(): void {
  matchFigureLighting.keyDir.value.copy(toonLight.dir.value).normalize();
}
