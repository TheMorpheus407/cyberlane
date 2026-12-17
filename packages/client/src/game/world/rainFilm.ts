import { STRUCTURE_SPILL } from "./structureLight.ts";
import { MIRROR_GLSL } from "../render/roadMirror.ts";
import { GROUND_PRESENCE_GLSL, PRESENCE_UNIFORMS_GLSL } from "../render/groundPresence.ts";
import { DISTRICT_ROAD } from "./wetRoad.ts";
import { COMBAT_GROUND_LIGHT_GLSL } from "../render/combatLights.ts";
import { FX_LIGHT_GROUND_GLSL } from "../fxLights.ts";
import * as THREE from "three";
import { streamTexture } from "./streamTexture.ts";

/** Mip filtering keeps the generated grain continuous at overview zoom. */
export function rainGrain(): THREE.Texture {
  const film = streamTexture(new URL("../../../../../art/world/gen/enamel/water-film.webp", import.meta.url).href, "#808080");
  film.wrapS = film.wrapT = THREE.RepeatWrapping;
  film.colorSpace = THREE.NoColorSpace;
  return film;
}

export const WET_STREET = /* glsl */ `
  uniform float uTime;
  ${MIRROR_GLSL}
  ${STRUCTURE_SPILL}
  ${COMBAT_GROUND_LIGHT_GLSL}
  ${PRESENCE_UNIFORMS_GLSL}
  ${FX_LIGHT_GROUND_GLSL}

  #if !defined(LOW_DETAIL) && !defined(BUILD_LANE) && !defined(BUILD_ALLEY)
    ${GROUND_PRESENCE_GLSL}
    ${DISTRICT_ROAD}
  #endif

  vec3 wetStreet(vec3 stock, vec2 xz, float surfaceFilm) {
    #ifdef LOW_DETAIL
      #if defined(BUILD_LANE) || defined(BUILD_ALLEY)
        // Playable-build calm continuous wet lane/alley on Low tier (no StreetBloom post-pass).
        vec3 lamps = texture2D(reflections, xz / mapSize).rgb;
        float sA = texture2D(rainGrain, xz * vec2(0.24, 0.065), 1.0).g;
        float sB = texture2D(rainGrain, xz * vec2(0.41, 0.11) + vec2(0.37, 0.61), 1.0).b;
        float sheet = clamp((sA * 0.60 + sB * 0.40 - 0.35) * 1.10 + 0.50, 0.08, 0.92);
        vec3 col = stock * vec3(0.82, 0.88, 0.96) + vec3(0.004, 0.008, 0.016)
          + lamps * lamps * (0.34 + 0.36 * sheet)
          + signalSpillBuild(xz, vec2(0.0), 0.55, 0.65);
        return clamp(col, 0.0, 1.0);
      #else
        // Clean 3-tap wet-night asphalt & puddle response matching High/Medium's blue-hour palette at <0.5 ms GPU,
        // with sharp specular core shaping so local light pools stay crisp and never wash into muddy airbrush smears.
        vec3 macroA = texture2D(rainGrain, xz * 0.064, 0.6).rgb;
        vec3 macroB = texture2D(rainGrain, xz * vec2(0.132, 0.155) + vec2(0.31, 0.73), 0.6).rgb;
        vec2 runnel = texture2D(rainGrain, xz * vec2(0.56, 0.14), 0.35).gb;
        float wetField = macroA.g * 0.44 + macroB.b * 0.24 + surfaceFilm * 0.34;
        float puddle = smoothstep(0.42, 0.64, wetField);
        float streak = 0.36 + 0.84 * smoothstep(0.24, 0.74, runnel.x * 0.68 + runnel.y * 0.32);

        vec3 lamps = texture2D(reflections, xz / mapSize).rgb;
        #ifdef EXCHANGE_FLOOR
          vec3 baseRoad = stock * vec3(0.84, 0.88, 0.95) * (1.0 - puddle * 0.22)
            + vec3(0.005, 0.012, 0.026) * (0.22 + puddle * 0.78) * streak;
        #else
          vec3 baseRoad = stock * vec3(0.76, 0.82, 0.92) * (1.0 - puddle * 0.30)
            + vec3(0.006, 0.013, 0.030) * (0.20 + puddle * 0.80) * streak;
        #endif
        // Crisp power-shaped specular cores suppress faint muddy fringes while keeping vivid fixture streaks on wet pools.
        vec3 rawRefl = pow(max(lamps, vec3(0.0)), vec3(1.56)) * mix(0.24, 0.98, puddle) * streak;
        float rPeak = max(rawRefl.r, max(rawRefl.g, rawRefl.b));
        vec3 refl = rPeak > 0.001 ? rawRefl * (min(rPeak, 0.56) / (1.0 + rPeak * 0.68)) / rPeak * 1.12 : vec3(0.0);
        vec3 col = baseRoad + refl + signalSpill(xz, vec2(0.0), puddle, streak) * 0.36 + fxGroundSpill(xz, vec2(0.0), puddle, streak) * 0.85;
        // Inline blue-hour grade matching High/Medium's deep indigo darks and clean highlights without post-pass.
        float l = dot(col, vec3(0.2126, 0.7152, 0.0722));
        float toe = smoothstep(0.0, 0.14, l);
        col = col * mix(0.86, 1.08, toe) + vec3(0.001, 0.002, 0.005) * (1.0 - toe);
        float mx = max(col.r, max(col.g, col.b));
        float mn = min(col.r, min(col.g, col.b));
        float sat = (mx - mn) / max(mx, 1e-4);
        col = max(mix(vec3(dot(col, vec3(0.2126, 0.7152, 0.0722))), col, 1.0 + 0.16 * (1.0 - smoothstep(0.45, 0.90, sat))), vec3(0.0));
        return clamp(col, 0.0, 1.0);
      #endif
    #elif defined(BUILD_LANE) || defined(BUILD_ALLEY)
      // Playable-build continuous wet-sheet road/alley treatment for Backstreet:
      // two rotated octaves of water-film.webp normalized to mean 0.50 match next's continuous rainFilm without
      // dry-tarmac drop-offs or hard-edged puddle blobs; pre-compensates for StreetBloom's nightGrade so output
      // matches the build's cohesive wet asphalt/stone brightness, calm streaks, and soft turret reflection.
      vec3 g1 = texture2D(rainGrain, xz / 5.75).rgb;
      vec3 g2 = texture2D(rainGrain, mat2(0.8, 0.6, -0.6, 0.8) * (xz / 9.4) + vec2(0.41, 0.27)).rgb;
      vec3 grain = clamp((g1 * 0.55 + g2 * 0.45 - vec3(0.35)) * 0.95 + 0.50, 0.08, 0.92);
      vec3 r1 = texture2D(rainGrain, xz * vec2(0.31, 0.49) + 0.37).rgb;
      vec3 r2 = texture2D(rainGrain, xz * vec2(0.53, 0.29) + vec2(0.19, 0.71)).rgb;
      vec3 ripple = clamp((r1 * 0.55 + r2 * 0.45 - vec3(0.35)) * 0.95 + 0.50, 0.08, 0.92);
      float film = 0.43 + 0.36 * surfaceFilm + 0.18 * (grain.g - 0.5);
      vec2 flowA = xz * vec2(0.49, 0.081) + grain.gg * 0.055;
      vec2 flowB = xz * vec2(0.83, 0.135) + vec2(0.37, 0.61);
      vec2 wRaw = texture2D(rainGrain, flowA, 1.0).gb * 0.62 + texture2D(rainGrain, flowB, 1.2).bg * 0.38;
      vec2 water = clamp((wRaw - 0.35) * 1.15 + 0.50, 0.05, 0.95);
      float facet = 0.32 + 0.45 * smoothstep(0.32, 0.70, water.x * 0.72 + water.y * 0.28)
        + 0.16 * (ripple.b - 0.5);
      vec2 bend = vec2(water.x - 0.5, ripple.g - 0.5) * (0.12 + 0.54 * (1.0 - film));
      vec3 lamps = texture2D(reflections, (xz + bend) / mapSize).rgb;
      float bRaw = texture2D(rainGrain, xz * vec2(0.11, 0.81), 0.6).b * 0.60
                 + texture2D(rainGrain, xz * vec2(0.19, 1.37) + 0.43, 0.7).g * 0.40;
      float breaks = 0.78 + 0.31 * clamp((bRaw - 0.35) * 1.10 + 0.50, 0.05, 0.95);
      lamps *= breaks;
      vec3 sky = vec3(0.008, 0.014, 0.031) * (0.45 + facet);
      vec3 col = stock * vec3(0.79, 0.82, 0.90) * (1.0 - film * 0.52)
        + film * sky + lamps * lamps * (0.11 + film * 1.08) * (0.20 + facet * 1.42);
      #ifdef BUILD_LANE
        col += signalSpillBuild(xz, bend, film, facet) + fxGroundSpill(xz, bend, film, facet);
      #else
        col = streetMirror(col, xz, bend, film, facet) + fxGroundSpill(xz, bend, film, facet);
      #endif
      // Analytically invert StreetBloom's nightGrade (shadow toe crush + 25% vibrance) on Backstreet road/alley.
      float l0 = dot(col, vec3(0.2126, 0.7152, 0.0722));
      float mx0 = max(col.r, max(col.g, col.b));
      float mn0 = min(col.r, min(col.g, col.b));
      float sat0 = (mx0 - mn0) / max(mx0, 1e-4);
      float invVib = 1.0 / (1.0 + 0.25 * (1.0 - smoothstep(0.42, 0.92, sat0)));
      col = max(mix(vec3(l0), col, invVib), vec3(0.0));
      float toe0 = smoothstep(0.0, 0.14, l0 * 1.12);
      col = max((col - vec3(0.0006, 0.0014, 0.0038) * (1.0 - toe0)) / mix(0.80, 1.12, toe0), vec3(0.0));
      return col;
    #else
      return districtRoad(stock, xz);
    #endif
  }
`;
