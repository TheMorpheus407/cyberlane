// The weather and air of a map (shader effects only, no modelled meshes; nothing on the low tier): rain that falls and
// lands, steam that drifts from grates and vents, light cones under lamps, traffic far below, auras on brand signs.
import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import type { WorldQuality } from "../render/quality.ts";
import type { AccessCover } from "./accessPlan.ts";
import type { LampSite } from "./lampSites.ts";
import type { Placement } from "./placements.ts";
import { bollardColorRgb } from "./windowReflections.ts";
import { buildDistantTraffic } from "./atmosphere/distantTraffic.ts";
import { hash } from "./atmosphere/hash.ts";
import { buildHoloAuras } from "./atmosphere/holoAuras.ts";
import { buildLampGlow, type LampGlowSpec } from "./atmosphere/lampGlow.ts";
import { buildLightCones, type LightConeSpec } from "./atmosphere/lightCones.ts";
import { buildRain } from "./atmosphere/rain.ts";
import { buildSteam, type SteamVent } from "./atmosphere/steam.ts";

/** The colour of the light that leaves each lit front's glazing. */
const FRONT_HAZE: Record<string, readonly [number, number, number]> = {
  hero_bao_front: [1.0, 0.5, 0.14],
  hero_bao_annex: [1.0, 0.5, 0.14],
  hero_sirene_front: [0.75, 0.62, 0.5],
  hero_everrest_front: [1.0, 0.45, 0.2],
  hero_opaline_front: [0.62, 0.72, 1.0],
  hero_higgsfield_front: [0.95, 0.86, 0.5],
  hero_gloss_front: [1.0, 0.66, 0.26],
  hero_longwave_front: [1.0, 0.6, 0.18],
};

export interface WorldAtmosphere {
  group: THREE.Group;
  update(focusX: number, focusZ: number, seconds: number, eye?: THREE.Camera): void;
  dispose(): void;
}

export function buildWorldAtmosphere(
  map: MapData,
  quality: WorldQuality,
  lanterns: readonly LampSite[],
  streetProps: readonly Placement[],
  covers: readonly AccessCover[],
  lightMap: THREE.Texture,
): WorldAtmosphere {
  const group = new THREE.Group();
  group.name = "world-atmosphere";
  if (quality === "low") {
    return { group, update() {}, dispose() {} };
  }

  const disposables: { dispose(): void }[] = [];
  const timeUniforms: { value: number }[] = [];

  const rain = buildRain(quality === "high" ? 1100 : 480, quality === "high" ? 640 : 280, lightMap);
  group.add(rain.group);
  timeUniforms.push(rain.uniforms.uTime);
  disposables.push(rain);

  const cones: LightConeSpec[] = [];
  const glows: LampGlowSpec[] = [];
  for (const s of streetProps) {
    if (s.part === "street_lamp_neon") {
      const nx = Math.sin(s.yaw);
      const nz = Math.cos(s.yaw);
      const cool = Math.abs(Math.round(s.x * 3 + s.y)) % 3 === 0;
      glows.push({
        x: s.x + nx * 0.55, y: s.elev + 2.1 * s.sy, z: s.y + nz * 0.55,
        r: cool ? 0.18 : 1.0, g: cool ? 0.78 : 0.64, b: cool ? 1.0 : 0.2, radius: 0.8,
      });
      cones.push({
        x: s.x + nx * 0.55,
        y: s.elev + 2.20 * s.sy,
        z: s.y + nz * 0.55,
        height: 2.65,
        radius: 2.05,
        r: cool ? 0.18 : 1.0,
        g: cool ? 0.78 : 0.64,
        b: cool ? 1.0 : 0.20,
        power: 0.92,
        seed: hash(s.x * 3.7 + s.y * 5.1),
      });
    }
  }
  for (const s of streetProps) {
    // The wet air before a lit front glows in the colour of its room.
    const room = FRONT_HAZE[s.part];
    if (room && s.elev > 0) {
      glows.push({
        x: s.x + Math.sin(s.yaw) * 1.4, y: s.elev + 1.3, z: s.y + Math.cos(s.yaw) * 1.4,
        r: room[0], g: room[1], b: room[2], radius: 4.4, haze: true,
      });
    }
  }
  for (const s of streetProps) {
    // A pillar lantern lights the rain and the mist around it: a small warm cone down to its foot.
    if (s.part !== "street_bollard_lamp") continue;
    const [r, g, b] = bollardColorRgb(s.x, s.y);
    // No two lanterns glow alike: each lens has its own reach.
    glows.push({ x: s.x, y: s.elev + 1.05 * s.sy, z: s.y, r: r / 255, g: g / 255, b: b / 255, radius: 0.42 + 0.24 * hash(s.x * 6.3 + s.y * 2.9) });
    cones.push({
      x: s.x, y: s.elev + 1.36 * s.sy, z: s.y, height: 1.5 * s.sy, radius: 1.15 * s.sx,
      r: 1.0, g: 0.7, b: 0.3, power: 0.62, seed: hash(s.x * 4.1 + s.y * 3.3),
    });
  }
  for (const l of lanterns) {
    glows.push({
      x: l.x, y: l.bottom + l.height * 0.9, z: l.y,
      r: l.amber ? 1.0 : 0.28, g: l.amber ? 0.68 : 0.78, b: l.amber ? 0.28 : 1.0, radius: 0.7,
    });
    cones.push({
      x: l.x,
      y: l.bottom + l.height * 0.92,
      z: l.y,
      height: 2.25,
      radius: 1.65,
      r: l.amber ? 1.0 : 0.28,
      g: l.amber ? 0.68 : 0.78,
      b: l.amber ? 0.28 : 1.0,
      power: l.amber ? 0.78 : 0.68,
      seed: hash(l.x * 2.3 + l.y * 7.9),
    });
  }
  // Backlit golden & cobalt mist + volumetric depth glow rising from District's central bottom alley throat
  if (map.id === "district") {
    cones.push(
      { x: 117.2, y: 2.85, z: 114.8, height: 2.85, radius: 2.15, r: 0.22, g: 0.80, b: 1.0, power: 0.92, seed: 3.1 },
      { x: 119.9, y: 2.75, z: 112.6, height: 2.75, radius: 2.15, r: 1.0, g: 0.74, b: 0.32, power: 0.86, seed: 7.4 },
      { x: 122.8, y: 2.85, z: 114.8, height: 2.85, radius: 2.10, r: 1.0, g: 0.68, b: 0.24, power: 0.88, seed: 9.2 },
    );
  }
  const lightCones = buildLightCones(cones);
  if (lightCones.mesh) group.add(lightCones.mesh);
  timeUniforms.push(lightCones.uniforms.uTime);
  disposables.push(lightCones);
  const lampGlow = buildLampGlow(glows);
  if (lampGlow.mesh) group.add(lampGlow.mesh);
  disposables.push(lampGlow);

  // Steam rises from every storm grate and, on District, from the vents in the mouth of the central alley.
  const vents: SteamVent[] = [];
  for (const c of covers) {
    if (c.kind !== "grate") continue;
    const warm = hash(c.x * 1.9 + c.y * 2.7) > 0.45;
    vents.push({ x: c.x, z: c.y, spread: Math.max(0.5, c.width * 0.4), rise: 2.6, r: warm ? 1.0 : 0.42, g: warm ? 0.76 : 0.82, b: warm ? 0.44 : 1.0 });
  }
  if (map.id === "district") {
    vents.push(
      { x: 117.6, z: 115.6, spread: 0.8, rise: 3.1, r: 0.34, g: 0.78, b: 1.0 },
      { x: 122.6, z: 115.2, spread: 0.8, rise: 3.0, r: 1.0, g: 0.72, b: 0.34 },
    );
  }
  const steam = buildSteam(vents, quality === "high" ? 28 : 14);
  if (steam.mesh) group.add(steam.mesh);
  timeUniforms.push(steam.uniforms.uTime);
  disposables.push(steam);

  const traffic = buildDistantTraffic(map);
  group.add(traffic.mesh);
  timeUniforms.push(traffic.uniforms.uTime);
  disposables.push(traffic);

  if (quality === "high") {
    const auras = buildHoloAuras(streetProps);
    if (auras.mesh) group.add(auras.mesh);
    timeUniforms.push(auras.uniforms.uTime);
    disposables.push(auras);
  }

  return {
    group,
    update(focusX: number, focusZ: number, seconds: number) {
      for (const u of timeUniforms) u.value = seconds;
      rain.uniforms.uFocus.value.set(focusX, 0, focusZ);
    },
    dispose() {
      for (const d of disposables) d.dispose();
    },
  };
}
