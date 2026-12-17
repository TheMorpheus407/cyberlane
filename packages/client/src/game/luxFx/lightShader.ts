// LUX's light in the air: the cone of a spotlight and the blades of a key light (haze lit from above, with dust
// drifting through it), the dead-straight beam of the Applicator, and the frozen exposure she leaves behind in a
// dash. Haze adds light and covers almost nothing, so everything under it stays readable.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { LUX_PALETTE_GLSL } from "./palette.ts";

/** Values of `uParam.y` for `LUX_LIGHT_FRAG`. */
export const LIGHT = {
  /** UV.x around the cone, UV.y from the road (0) to the lamp (1). */
  cone: 0,
  /** UV.x across the blade, UV.y from the road (0) to the lamp (1). */
  blade: 1,
} as const;

/** `uParam.x` age 0..1, `uParam.y` one of `LIGHT`, `uParam.z` intensity, `uParam.w` 1 = held at `uExtra.x` (0..1). */
export const LUX_LIGHT_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${LUX_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float h = vUv.y;
    float dust = texture2D(uNoise, vec2(vUv.x * 5.0 + 0.3, h * 0.6 - uTime * 0.12)).r;
    float level = uParam.w > 0.5 ? uExtra.x : smoothstep(0.0, 0.07, age) * (1.0 - smoothstep(0.5, 1.0, age));

    float shaft;
    if (mode == 0) {
      vec3 n = normalize(vNormalW);
      vec3 v = normalize(cameraPosition - vWorldPos);
      // A cone of haze is deepest seen through its middle and thins to nothing at its silhouette.
      shaft = pow(abs(dot(n, v)), 0.8) * (0.7 + 0.5 * dust);
    } else {
      float c = vUv.x * 2.0 - 1.0;
      shaft = exp(-c * c * 5.0) * (0.9 + 0.5 * dust) * 1.5;
    }
    shaft *= mix(0.42, 1.0, h) * smoothstep(0.0, 0.05, h) * (1.0 - smoothstep(0.86, 1.0, h)) * level;
    shaft *= mix(0.3, 1.0, bodyWindow());
    if (shaft < 0.006) discard;

    vec3 col = mix(LUX_WHITE_L, goldOf(uAccent), 0.06 + 0.16 * (1.0 - h));
    gl_FragColor = vec4(col * shaft * hdr * 0.26, shaft * 0.012);
    #include <colorspace_fragment>
  }
`;

/** Values of `uParam.y` for `LUX_BEAM_FRAG`. */
export const BEAM = {
  /** The shot: a hot core between two gold rails. Wipes out from the muzzle, then collapses onto its core. */
  shot: 0,
  /** The lock: one hairline with travelling ticks, held as long as it is refreshed. */
  lock: 1,
  /** The shot while it is still growing with its projectile: held, no wipe. */
  growing: 2,
  /** What a grown shot leaves when its projectile is gone: whole at once, collapsing onto its core. */
  fading: 3,
} as const;

/** `uParam.x` age 0..1, `uParam.y` one of `BEAM`, `uParam.z` intensity. `uExtra.x`: length in metres. UV.x along, UV.y across. */
export const LUX_BEAM_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${LUX_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float u = vUv.x;
    float c = abs(vUv.y * 2.0 - 1.0);
    float metres = u * max(uExtra.x, 0.5);
    float aa = fwidth(c) * 1.2 + 0.01;

    float core;
    float rails = 0.0;
    float sheath = 0.0;
    float alive = 1.0;
    if (mode == 1) {
      float ticks = step(0.5, fract(metres * 2.2 - uTime * 3.0));
      core = (1.0 - smoothstep(0.10 - aa, 0.10 + aa, c)) * mix(0.45, 1.0, ticks);
    } else {
      float head = mode == 0 ? smoothstep(0.0, 0.14, age) * 1.05 : 1.05;
      float collapse = mode == 2 ? 1.0 : 1.0 - smoothstep(mode == 3 ? 0.0 : 0.45, 1.0, age);
      alive = (1.0 - smoothstep(head - 0.03, head, u)) * smoothstep(0.0, 0.015, u);
      core = 1.0 - smoothstep(0.10 * collapse, 0.10 * collapse + aa, c);
      float at = 0.58 * collapse;
      rails = (1.0 - smoothstep(0.05, 0.05 + aa, abs(c - at))) * step(0.08, collapse);
      sheath = (1.0 - smoothstep(at - aa, at, c)) * collapse;
      // Gloss: short highlights run down the core.
      core *= 0.8 + 0.4 * step(0.6, fract(metres * 0.9 - uTime * 6.0));
    }
    float alpha = max(max(core, rails * 0.9), sheath * 0.16) * alive * mix(0.2, 1.0, bodyWindow());
    if (alpha < 0.008) discard;
    vec3 col = ledColor(uTeam) * 0.7;
    col = mix(col, goldOf(uAccent) * 1.4, rails);
    col = mix(col, LUX_WHITE_L * 2.4, clamp(core, 0.0, 1.0));
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * Her afterimage: the pose a flash froze. A pearl rim around a sheer champagne body, no scan lines.
 * `uParam.x` age 0..1, `uParam.y` intensity (the layout of `HologramGhostPool`).
 */
export const LUX_GHOST_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${LUX_PALETTE_GLSL}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float hdr = uParam.y;
    vec3 n = normalize(vNormalW);
    vec3 v = normalize(cameraPosition - vWorldPos);
    float rim = pow(max(1.0 - abs(dot(n, v)), 1e-4), 1.6);
    float fade = 1.0 - smoothstep(0.3, 1.0, age);
    float mask = (0.22 + 0.78 * rim) * fade;
    if (mask < 0.015) discard;
    vec3 col = mix(goldOf(uAccent) * 0.8, LUX_WHITE_L * 1.9, smoothstep(0.35, 0.85, rim));
    col = mix(col, ledColor(uTeam) * 1.4, smoothstep(0.75, 1.0, rim) * 0.35);
    gl_FragColor = vec4(col * mask * hdr, clamp(mask * 0.30, 0.0, 0.4));
    #include <colorspace_fragment>
  }
`;
