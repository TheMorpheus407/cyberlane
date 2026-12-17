// Fragment shaders of OPAL's kit, for the substrate's vertex shader and uniforms (premultiplied alpha).
// Her look is the opposite of SUDO's painted strokes: thin clean lines, sheer glass, one travelling highlight,
// pale iridescence (pearl, lilac, a little ice blue and blush). Nothing is dense: a line is a hair's width with a
// soft sheath, a surface is a tint, so bodies, bars and team rings read through everything.
// Shared uniforms: `uParam.x` age 0..1, `uParam.y` p1, `uParam.z` intensity, `uParam.w` p3; `uExtra` per shader.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";

const HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${FIGURE_WINDOW_FRAG}

  // Opal fire: a pale colour that drifts between lilac, ice blue and blush with the phase.
  vec3 opalSheen(float phase) {
    return vec3(0.84, 0.82, 0.95) + 0.13 * cos(6.2831853 * (phase + vec3(0.0, 0.36, 0.64)));
  }
  float fadeOut(float age, float from) {
    return 1.0 - smoothstep(from, 1.0, age);
  }
`;

/**
 * A hairline with a soft sheath: oval frames, ribbons, seams. UV.x runs along the line, UV.y across it.
 * `uParam.w`: 0 present at once, 1 drawn out from its start, 2 closes from both ends toward the middle (a seam
 * that heals). `uParam.y`: where a travelling glint starts along the line (negative: none).
 * `uExtra.x` share of team colour, `uExtra.y` 1 tapers both ends (open strips), `uExtra.z` sheath width 0..1.
 */
export const OPAL_LINE_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float u = vUv.x;
    float across = abs(vUv.y - 0.5) * 2.0;
    float mode = uParam.w;

    float present = 1.0;
    if (mode > 0.5 && mode < 1.5) present = smoothstep(0.0, 0.04, min(1.0, age * 3.2) * 1.04 - u);
    if (mode > 1.5) present = smoothstep(0.0, 0.05, 0.5 * (1.0 - smoothstep(0.25, 0.95, age)) - abs(u - 0.5));
    float taper = mix(1.0, pow(max(sin(3.14159 * u), 0.0), 0.55), uExtra.y);

    float core = 1.0 - smoothstep(0.30, 0.55, across);
    float sheath = (1.0 - smoothstep(0.3, 1.0, across)) * mix(0.18, 0.5, uExtra.z);
    float glintAt = uParam.y + age * 0.55;
    float d = abs(fract(u - glintAt + 0.5) - 0.5);
    float glint = uParam.y < 0.0 ? 0.0 : (1.0 - smoothstep(0.0, 0.07, d)) * fadeOut(age, 0.5);

    vec3 pearl = opalSheen(u * 1.4 + vWorldPos.x * 0.11 + uTime * 0.07);
    vec3 col = mix(pearl, uTeam, uExtra.x * (1.0 - core * 0.55));
    col = mix(col, vec3(1.0), core * 0.5 + glint * 0.5);
    float alpha = (core * 0.92 + sheath) * present * taper * fadeOut(age, 0.55);
    alpha = min(1.0, alpha + glint * core);
    alpha *= mix(0.3, 1.0, bodyWindow());
    if (alpha < 0.01) discard;
    gl_FragColor = vec4(col * uParam.z * (1.0 + glint * 1.2) * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * Mirror glass inside an oval: a sheer tint with one highlight band that crosses it once, as on her emblem.
 * UV 0..1 over the oval's bounding box. `uExtra.x` tint strength, `uExtra.y` 1 = a dim mirror that keeps a crack
 * pattern (death).
 */
export const OPAL_MIRROR_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    float edge = smoothstep(1.0, 0.86, r);
    float sweep = mix(-1.5, 1.5, smoothstep(0.0, 0.7, age));
    float band = 1.0 - smoothstep(0.0, 0.16, abs(p.x * 0.7 + p.y - sweep));
    float second = 1.0 - smoothstep(0.0, 0.05, abs(p.x * 0.7 + p.y - sweep + 0.3));
    float cracks = 0.0;
    if (uExtra.y > 0.5) {
      float a = atan(p.y, p.x);
      cracks = (1.0 - smoothstep(0.0, 0.02, abs(fract(a * 1.1 + r * 0.35) - 0.5) * r)) * smoothstep(0.1, 0.5, r);
    }
    vec3 col = opalSheen(p.y * 0.35 + p.x * 0.2 + uTime * 0.05);
    col = mix(col, vec3(1.0), band * 0.7 + second * 0.5);
    float alpha = edge * (uExtra.x * (0.5 + 0.5 * r * r) + band * 0.42 + second * 0.3 + cracks * 0.55) * fadeOut(age, 0.6);
    alpha *= mix(0.12, 1.0, bodyWindow());
    if (alpha < 0.008) discard;
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * A flat sector of glass in the ground plane's orientation: the level melee cut and the mist blade of a cone.
 * UV.x runs across the sector's angle, UV.y from its inner to its outer radius.
 * `uExtra.x` 1: the sector wipes across its angle at constant speed and thins out behind the edge (the cut);
 * 0: the whole sector is a soft blade of mist. `uExtra.y` share of team colour on the bright edge.
 */
export const OPAL_SECTOR_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float u = vUv.x;
    float v = vUv.y;
    float rim = smoothstep(1.0, 0.985, v) * smoothstep(0.93, 0.965, v);
    float inner = smoothstep(0.0, 0.3, v);
    vec3 pearl = opalSheen(u * 0.8 + v * 0.3 + uTime * 0.06);
    float alpha;
    float bright;
    if (uExtra.x > 0.5) {
      float lead = age * 1.7;
      float behind = lead - u;
      float edge = (1.0 - smoothstep(0.0, 0.035, abs(behind))) * step(u, 1.0);
      float body = step(0.0, behind) * (1.0 - smoothstep(0.0, 0.55, behind)) * 0.2;
      alpha = (edge * 0.95 + body + rim * step(0.0, behind) * (1.0 - smoothstep(0.1, 0.8, behind)) * 0.8) * inner;
      bright = edge;
    } else {
      float n = texture2D(uNoise, vec2(v * 1.1 - uTime * 0.05, u * 0.6 + 0.2)).r;
      float soft = 1.0 - abs(u - 0.5) * 2.0;
      float spine = 1.0 - smoothstep(0.0, 0.12, abs(u - 0.62));
      alpha = (soft * soft * (0.16 + 0.3 * n) + spine * 0.55 + rim * soft * 0.6) * inner * sin(3.14159 * min(1.0, age * 1.1 + 0.05));
      bright = spine;
    }
    vec3 col = mix(pearl, uTeam, uExtra.y * max(bright, rim) * 0.7);
    col = mix(col, vec3(1.0), bright * 0.45);
    alpha *= fadeOut(age, 0.7) * mix(0.16, 1.0, bodyWindow());
    if (alpha < 0.008) discard;
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * The prism spear: flat crystal facets, each in its own pale colour, a white axis. UV.x runs from tail to tip,
 * UV.y is the facet. `uExtra.x` share of team colour in the facets.
 */
export const OPAL_SPEAR_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float lit = 0.55 + 0.45 * abs(dot(normalize(vNormalW), normalize(vec3(0.35, 0.9, 0.25))));
    vec3 col = opalSheen(vUv.y * 0.9 + vUv.x * 0.25 + uTime * 0.1) * lit;
    col = mix(col, uTeam, uExtra.x * 0.55);
    float tip = smoothstep(0.55, 1.0, vUv.x);
    col = mix(col, vec3(1.0), tip * 0.6 + step(0.92, lit) * 0.35);
    float alpha = (0.5 + 0.4 * lit) * smoothstep(0.0, 0.08, age + uParam.y) * fadeOut(age, 0.6);
    alpha *= mix(0.3, 1.0, bodyWindow());
    if (alpha < 0.01) discard;
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * The display case of her Uplink: an upright tube of pearl light with fine vertical seams and a clean top rim.
 * UV.x runs around, UV.y up. `uExtra.x` charge 0..1 (seams brighten and climb), `uExtra.y` 1 = enemy tint.
 */
export const OPAL_CASE_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float v = vUv.y;
    float charge = uExtra.x;
    float seam = 1.0 - smoothstep(0.0, 0.035, abs(fract(vUv.x * 8.0) - 0.5));
    float climb = smoothstep(charge + 0.05, charge - 0.25, v);
    float rimTop = smoothstep(0.97, 0.985, v);
    float foot = smoothstep(0.06, 0.0, v);
    float veil = (1.0 - v) * (1.0 - v) * 0.10;
    vec3 col = mix(opalSheen(v * 0.6 + vUv.x + uTime * 0.04), uTeam, 0.25 + 0.4 * foot);
    col = mix(col, vec3(1.0), seam * climb * 0.5);
    float alpha = veil + seam * climb * 0.4 + rimTop * 0.7 * charge + foot * 0.5;
    alpha *= mix(0.1, 1.0, bodyWindow());
    if (alpha < 0.008) discard;
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * Ground decal on a round disc (a circle on the road is a perfect oval at the match camera): a team-coloured rim
 * that keeps the area's true radius, a hairline inside it, and mist. UV 0..1 over the disc.
 * `uParam.y`: 0 mist pool, 1 seal (double rim and her oval emblem with its one highlight), 2 Uplink (the rim fills
 * with `uExtra.x`). `uParam.w` is the substrate's hold-then-fade. `uExtra.y` mist amount, `uExtra.z` 1 = enemy.
 */
export const OPAL_GROUND_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    float mode = uParam.y;
    float w = max(fwidth(r) * 1.5, 0.006);
    float rim = 1.0 - smoothstep(0.0, w * 2.0, abs(r - 0.965));
    float hair = 1.0 - smoothstep(0.0, w, abs(r - 0.885));
    float ang = fract(atan(p.x, -p.y) / 6.2831853 + 0.5);
    if (mode > 1.5) rim *= 0.25 + 0.75 * step(ang, uExtra.x);

    float n = texture2D(uNoise, p * 0.32 + vec2(uTime * 0.02, -uTime * 0.013)).r;
    float n2 = texture2D(uNoise, p * 0.71 - vec2(uTime * 0.016, 0.3)).g;
    float mist = uExtra.y * smoothstep(1.0, 0.45, r) * (0.10 + 0.34 * n * n2 * 2.0) * smoothstep(0.0, 0.25, age);

    float emblem = 0.0;
    float shine = 0.0;
    if (mode > 0.5 && mode < 1.5) {
      vec2 q = p / vec2(0.34, 0.52);
      float e = length(q);
      emblem = 1.0 - smoothstep(0.0, 0.05, abs(e - 1.0));
      shine = (1.0 - smoothstep(0.0, 0.5, length((q - vec2(-0.3, 0.42)) * vec2(1.0, 2.2)))) * step(e, 1.0);
      hair = max(hair, 1.0 - smoothstep(0.0, w, abs(r - 0.78)));
    }

    vec3 pearl = opalSheen(ang + r * 0.4 + uTime * 0.03);
    vec3 col = mix(pearl, uTeam, rim * 0.85);
    col = mix(col, vec3(1.0), shine * 0.7);
    float alpha = rim * 0.9 + hair * 0.5 + mist + emblem * 0.75 + shine * 0.5;
    alpha *= uParam.w * mix(0.08, 1.0, figureWindow());
    if (alpha < 0.008) discard;
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
