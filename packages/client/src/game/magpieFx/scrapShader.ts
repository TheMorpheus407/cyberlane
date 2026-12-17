// The paint of MAGPIE's saw arcs, gears, jaws and scrap plates: flat cel bands with hard edges (black ink, rust
// plate with verdigris patches, teeth in the team colour with a hot edge), nothing soft. It wipes in with a hard
// front and leaves by crumbling into square chips, where SUDO's strokes dissolve like paint.
// Premultiplied alpha, so the ink is truly dark over the road and the teeth are light.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { TOOTH_V } from "./geometries.ts";

/**
 * `uParam.x` age 0..1, `uParam.y` a seed that shuffles patches and chips, `uParam.z` intensity, `uParam.w` one
 * of `SCRAP`. `uTeam` paints the teeth, `uAccent` the plate.
 * UV as the geometries write it: x along (tail to tip, or foot to tip of a plate), y across with the teeth above
 * `TOOTH_V`.
 */
export const SCRAP_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform float uTime;
  varying vec2 vUv;
  ${FIGURE_WINDOW_FRAG}

  float chip(vec2 cell) {
    return fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
  }

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float seed = uParam.y;
    float hdr = uParam.z;
    float variant = uParam.w;
    float swing = 1.0 - step(0.5, variant);
    float plate = step(1.5, variant);
    float u = vUv.x;
    float v = vUv.y;

    // Square chips along and across; each has its own moment to fall out.
    vec2 cell = floor(vec2(u * mix(46.0, 9.0, plate), v * mix(6.0, 5.0, plate))) + seed;
    float own = chip(cell);
    float lead = mix(1.0, step(u, age * 3.6 + 0.04), swing);
    float leave = smoothstep(0.42, 1.0, age);
    float crumble = step(leave * (1.25 - 0.35 * u * swing), own + 0.02);
    float shape = lead * crumble;
    if (shape < 0.5) discard;

    vec3 ink = vec3(0.012, 0.010, 0.016);
    vec3 rust = uAccent;
    vec3 verdigris = vec3(0.070, 0.470, 0.290);
    vec3 team = uTeam;
    vec3 hot = vec3(1.0, 0.90, 0.72);

    // Patches of verdigris on the rust, as on DOLORES: big, hard-edged, from the flow texture.
    float patchN = texture2D(uNoise, vec2(u * 1.7 + seed * 0.37, v * 0.8 + seed * 0.11)).r;
    vec3 body = mix(rust, verdigris, step(0.60, patchN));
    body *= 0.86 + 0.28 * step(0.5, chip(cell + 7.0));

    vec3 col;
    float light;
    if (plate > 0.5) {
      // A plate: ink outline at both edges and the foot, the tip in the team colour.
      float edge = step(v, 0.10) + step(0.90, v) + step(u, 0.06);
      float tip = step(0.74, u);
      col = mix(body, team * 1.5, tip);
      col = mix(col, hot * 1.6, tip * step(0.92, u));
      col = mix(col, ink, clamp(edge, 0.0, 1.0) * (1.0 - tip));
      light = tip;
    } else {
      float tooth = step(${TOOTH_V.toFixed(2)}, v);
      float seam = step(${(TOOTH_V - 0.1).toFixed(2)}, v) * (1.0 - tooth);
      float rim = step(v, 0.14);
      col = mix(body, ink, max(seam, rim));
      vec3 toothCol = mix(team * 1.45, hot * 1.7, step(0.9, v));
      col = mix(col, toothCol, tooth);
      // The leading edge of a swing runs hot for a moment.
      float front = swing * step(age * 3.6 - 0.05, u) * step(age, 0.3);
      col = mix(col, hot * 1.8, front * (1.0 - max(seam, rim)));
      light = max(tooth, front);
    }

    // Over a body or a team ring the plate gives way and only the teeth stay, thinned.
    float open = figureWindow();
    float alpha = mix(mix(0.08, 0.3, light), 0.96, open);
    gl_FragColor = vec4(col * mix(1.0, hdr, light) * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
