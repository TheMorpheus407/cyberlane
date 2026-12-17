// The world's brightness in one place: one setting (README, decision 82). Every toon material (kit, structures,
// Drones, neutrals, Operatives) reads these uniforms.
//
// `ambient` lifts the two shadow tints of the toon shading so figures and combat silhouettes stay bright and
// unmistakable above the street; `floor` keeps rain-soaked asphalt in a rich dark blue-hour slate so glowing signs,
// puddles, coloured reflections, team rings and VFX pop cleanly; `roof` sets foreground roofs a clear step darker
// than the wet road so the eye stays anchored on the playable corridor.
import { toonLight } from "./toon.ts";

export interface WorldLight {
  /** Fill light: multiplies the two shadow tints of the toon shading (1 = the proof scene's). */
  ambient: number;
  /** Multiplies the colour of the floor tiles (lane, alley, trench, base, pads, marks). */
  floor: number;
  /** Multiplies the colour of the roof tiles (the kit's roofs are close to black). */
  roof: number;
}

export const WORLD_LIGHT: WorldLight = { ambient: 1.18, floor: 0.78, roof: 1.08 };

/** Shared uniforms (the kit shader reads `floor` and `roof`, the toon light carries `ambient`). */
export const worldLightUniforms = {
  floorLight: { value: 1 },
  roofLight: { value: 1 },
};

const SHADOW1 = toonLight.shadow1.value.clone();
const SHADOW2 = toonLight.shadow2.value.clone();
let current: WorldLight = WORLD_LIGHT;

export function setWorldLight(l: WorldLight = WORLD_LIGHT): void {
  current = { ...l };
  worldLightUniforms.floorLight.value = l.floor;
  worldLightUniforms.roofLight.value = l.roof;
  const k = l.ambient;
  toonLight.shadow1.value.setRGB(Math.min(1, SHADOW1.r * k), Math.min(1, SHADOW1.g * k), Math.min(1, SHADOW1.b * k));
  toonLight.shadow2.value.setRGB(Math.min(1, SHADOW2.r * k), Math.min(1, SHADOW2.g * k), Math.min(1, SHADOW2.b * k));
}

export function worldLight(): WorldLight {
  return { ...current };
}
