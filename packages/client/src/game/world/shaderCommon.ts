import * as THREE from "three";
import { toonLight } from "../toon.ts";

/** The drawn fog: the field the client computes (fog.ts), as a texture over the map. */
export const FOG_GLSL = /* glsl */ `
  uniform sampler2D fogMap;
  uniform vec2 mapSize;
  vec3 applyFog(vec3 c, vec2 xz) {
    #ifdef GROUND_FOG
      // A quadratic B-spline rounds the metre grid while keeping the boundary anchored to it.
      vec2 cell = floor(xz) + 0.5;
      vec2 f = fract(xz);
      vec2 lo = (cell - (1.0 - f) * (1.0 - f)) / mapSize;
      vec2 hi = (cell + f * f) / mapSize;
    #else
      vec2 uv = xz / mapSize;
      vec2 offset = vec2(0.84) / mapSize;
      vec2 lo = uv - offset;
      vec2 hi = uv + offset;
    #endif
    float seen = (texture2D(fogMap, lo).r + texture2D(fogMap, hi).r
      + texture2D(fogMap, vec2(lo.x, hi.y)).r + texture2D(fogMap, vec2(hi.x, lo.y)).r) * 0.25;
    float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 shade = mix(vec3(grey), c, 0.26) * vec3(0.39, 0.44, 0.56) + vec3(0.003, 0.005, 0.010);
    // The midpoint follows the visibility field; the veil keeps the material's own edges intact.
    return mix(shade, c, smoothstep(0.04, 0.96, seen));
  }
`;

/** Up to this many units and shots make holes in a structure or wall that stands in front of them. */
export const MAX_HOLES = 16;

/**
 * Uniforms every world material shares. The game sets the fog texture and the map size; the world view sets the
 * walkable and floor-kind fields; the frame sets the holes (screen x, y in drawing-buffer pixels from the bottom
 * left, radius in pixels, view depth of the unit in metres).
 */
export const worldUniforms = {
  fogMap: { value: null as THREE.Texture | null },
  mapSize: { value: new THREE.Vector2(1, 1) },
  walkMap: { value: null as THREE.Texture | null },
  walkRange: { value: 2.5 },
  kindMap: { value: null as THREE.Texture | null },
  wetMap: { value: null as THREE.Texture | null },
  holes: { value: Array.from({ length: MAX_HOLES }, () => new THREE.Vector4(0, 0, 0, 0)) },
  /** Team colour RGB + own flag (w = 1 for local player) per tracked cutaway hole. */
  holeColors: { value: Array.from({ length: MAX_HOLES }, () => new THREE.Vector4(1, 0.25, 0.62, 0)) },
  holeCount: { value: 0 },
  /** Screen box around all holes (min x, min y, max x, max y): pixels outside skip the test. */
  holeBox: { value: new THREE.Vector4(0, 0, 0, 0) },
  /** 0 switches the holes off (the smoke run's before/after of the see-through). */
  holesOn: { value: 1 },
};

export const TOON_PARS = /* glsl */ `
  uniform vec3 lightDir;
  uniform vec3 lightColor;
  uniform vec3 shadow1;
  uniform vec3 shadow2;
  uniform float th1;
  uniform float th2;
  vec3 toonShade(vec3 base, vec3 nrm) {
    vec3 n = normalize(nrm) * (gl_FrontFacing ? 1.0 : -1.0);
    float ndl = dot(n, lightDir);
    float w = max(fwidth(ndl) * 0.75, 1e-4);
    float lit = smoothstep(th1 - w, th1 + w, ndl);
    float mid = smoothstep(th2 - w, th2 + w, ndl);
    vec3 col = mix(base * shadow2, base * shadow1, mid);
    return mix(col, base * lightColor, lit);
  }
`;

export const HOLE_PARS = /* glsl */ `
  uniform vec4 holes[${MAX_HOLES}];
  uniform vec4 holeColors[${MAX_HOLES}];
  uniform int holeCount;
  uniform float holesOn;
  uniform vec4 holeBox;
  // Smooth, wide-radius hardware alpha fade for foreground roofs, walls, and kiosks standing between
  // the camera and any visible Operative or combat unit — zero Bayer/IGN stipple noise, zero shredded parapets.
  float holeAlpha(float depth, int skipMask, float minAlpha) {
    if (holesOn < 0.5 || holeCount == 0 || cameraPosition.y < 0.0) return 1.0;
    if (gl_FragCoord.x < holeBox.x || gl_FragCoord.y < holeBox.y || gl_FragCoord.x > holeBox.z || gl_FragCoord.y > holeBox.w) return 1.0;
    float fade = 0.0;
    for (int i = 0; i < ${MAX_HOLES}; i++) {
      if (i >= holeCount) break;
      if ((skipMask & (1 << i)) != 0) continue;
      vec4 h = holes[i];
      if (depth >= h.w - 0.25) continue;
      // Wide elliptical aperture cleanly clears the full figure head-to-toe plus their entire team ring on the pavement.
      vec2 center = h.xy - vec2(0.0, h.z * 0.14);
      vec2 delta = (gl_FragCoord.xy - center) / vec2(max(h.z * 1.42, 1.0), max(h.z * 1.54, 1.0));
      float d = length(delta);
      if (d < 1.78) {
        float a = 1.0 - smoothstep(0.92, 1.78, d);
        fade = max(fade, a);
      }
    }
    return mix(1.0, minAlpha, fade);
  }
  float holeAlpha(float depth) { return holeAlpha(depth, 0, 0.04); }
`;

export function toonUniforms(): Record<string, THREE.IUniform> {
  return {
    lightDir: toonLight.dir,
    lightColor: toonLight.color,
    shadow1: toonLight.shadow1,
    shadow2: toonLight.shadow2,
    th1: toonLight.th1,
    th2: toonLight.th2,
  };
}
