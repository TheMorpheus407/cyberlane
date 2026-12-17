// LUX's flat signs, each drawn on one quad from distance fields so they stay exact at any size: the ring light
// (her one perfect circle), the camera shutter, the Lux eye, the GLOSS lip print, PIP's viewfinder brackets and
// the record dot. A quad lies on the road, stands in the world or faces the camera; the drawing is the same.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { LUX_PALETTE_GLSL } from "./palette.ts";

/** Values of `uParam.y`. */
export const GLYPH = {
  /** `ex0`: share of the circle that is lit, clockwise from the top (0 = all of it). `ex3`: 1 = a team LED, its line in the team colour. */
  ring: 0,
  /**
   * Iris of six blades. `ex0`: aperture, 1 open to 0 closed, or `SHUTTER_CLOSES` / `SHUTTER_OPENS` to run with
   * the mesh's age. `ex3`: darkness of the blades (0 = lines only).
   */
  shutter: 1,
  eye: 2,
  lips: 3,
  /** `ex0`: 1 once the lock is on (gold, with the centre ring). */
  brackets: 4,
  recDot: 5,
} as const;

/** `ex0` of a shutter that closes over the first half of its life and stays shut. */
export const SHUTTER_CLOSES = -1;
/** `ex0` of a shutter that opens over the first half of its life. */
export const SHUTTER_OPENS = -2;

/**
 * `uParam.x` age 0..1, `uParam.y` one of `GLYPH`, `uParam.z` intensity, `uParam.w` 1 = held (no fade with age).
 * `uExtra.y`: line weight (0 = 1). `uExtra.z`: 1 = lies on the road and stands back inside team rings.
 */
export const LUX_GLYPH_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${LUX_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  const float TAU = 6.2831853;
  float stroke(float d, float w) {
    float aa = fwidth(d) * 1.1 + 0.002;
    return 1.0 - smoothstep(w - aa, w + aa, abs(d));
  }
  float fill(float d) {
    float aa = fwidth(d) * 1.1 + 0.002;
    return 1.0 - smoothstep(-aa, aa, d);
  }

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float weight = uExtra.y > 0.0 ? uExtra.y : 1.0;
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    vec3 gold = goldOf(uAccent);
    vec3 led = ledColor(uTeam);

    // x: hot line, y: glow in the LED colour, z: gold, w: ink.
    vec4 m = vec4(0.0);
    vec3 tint = LUX_WHITE_L * 2.0;

    if (mode == 0) {
      float d = r - 0.9;
      float lit = 1.0;
      if (uExtra.x > 0.0) {
        float a = atan(p.x, p.y) / TAU;
        a = a < 0.0 ? a + 1.0 : a;
        lit = mix(0.16, 1.0, 1.0 - smoothstep(uExtra.x - 0.004, uExtra.x + 0.004, a));
      }
      m.x = stroke(d, 0.022 * weight) * lit;
      m.y = exp(-abs(d) * 16.0) * 0.55 * lit;
      m.w = stroke(d - 0.05 * weight, 0.014 * weight) * 0.55;
      tint = mix(tint, led * 1.7 + LUX_WHITE_L * 0.45, clamp(uExtra.w, 0.0, 1.0));
    } else if (mode == 1) {
      float aperture = uExtra.x < -1.5 ? smoothstep(0.0, 0.6, age) : uExtra.x < -0.5 ? 1.0 - smoothstep(0.0, 0.55, age) : uExtra.x;
      float open = clamp(aperture, 0.0, 1.0) * 0.78;
      float swirl = (1.0 - aperture) * 0.9;
      float poly = -1.0;
      float seams = 0.0;
      for (int i = 0; i < 6; i++) {
        float th = float(i) * TAU / 6.0 + swirl;
        vec2 n = vec2(cos(th), sin(th));
        vec2 t = vec2(-n.y, n.x);
        float dn = dot(p, n) - open;
        poly = max(poly, dn);
        // Each blade's edge runs on from its corner of the aperture out to the rim.
        seams = max(seams, stroke(dn, 0.012 * weight) * step(open * 0.577, dot(p, t)));
      }
      float inRim = fill(r - 0.9);
      m.x = stroke(r - 0.9, 0.020 * weight);
      m.z = max(seams, stroke(poly, 0.016 * weight) * step(0.03, open)) * inRim;
      m.w = fill(-poly) * inRim * uExtra.w;
    } else if (mode == 2) {
      m.x = max(stroke(r - 0.60, 0.034 * weight), fill(r - 0.11));
      m.y = exp(-abs(r - 0.60) * 14.0) * 0.5;
      m.z = stroke(r - 0.40, 0.016 * weight);
      // The single lash: a tapering flick from the upper outer edge of the iris.
      vec2 a = vec2(0.43, 0.43);
      vec2 b = vec2(0.97, 0.80);
      vec2 ab = b - a;
      float h = clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
      vec2 bend = vec2(-ab.y, ab.x) * 0.16 * sin(h * 3.14159);
      float dl = length(p - a - ab * h - bend) - mix(0.060, 0.004, h) * weight;
      m.x = max(m.x, fill(dl));
    } else if (mode == 3) {
      float x = p.x / 0.86;
      float arch = pow(max(0.0, 1.0 - x * x), 0.8);
      float top = 0.40 * arch * (0.58 + 0.42 * smoothstep(0.0, 0.26, abs(x)));
      float bottom = -0.50 * pow(arch, 0.75);
      float mid = -0.02 + 0.05 * cos(x * 3.3) * arch;
      float upper = min(fill(p.y - top), fill(mid + 0.04 - p.y));
      float lower = min(fill(bottom - p.y), fill(p.y - mid + 0.04));
      // A print, not a drawing: fine creases break the colour.
      float crease = 1.0 - 0.55 * smoothstep(0.90, 0.99, abs(sin(p.x * 58.0 + sin(p.y * 11.0) * 1.3)));
      float lips = max(upper, lower) * step(abs(x), 1.0) * crease;
      float shine = max(upper * smoothstep(0.45, 0.85, p.y / max(top, 0.01)), lower * fill(length((p - vec2(-0.20, -0.24)) * vec2(1.0, 2.2)) - 0.16));
      m.z = lips;
      m.x = lips * shine;
    } else if (mode == 4) {
      vec2 box = vec2(0.92, 0.70);
      vec2 q = abs(p);
      float t = 0.030 * weight;
      float inside = step(q.x, box.x) * step(q.y, box.y);
      float corner = max(step(box.x - t, q.x) * step(box.y - 0.30, q.y), step(box.y - t, q.y) * step(box.x - 0.30, q.x)) * inside;
      float cross = max(step(q.x, t * 0.5) * step(0.05, q.y) * step(q.y, 0.13), step(q.y, t * 0.5) * step(0.05, q.x) * step(q.x, 0.13));
      float lock = clamp(uExtra.x, 0.0, 1.0);
      m.x = max(corner, cross) * (1.0 - lock) + stroke(r - 0.20, 0.018) * lock;
      m.z = max(corner, cross) * lock;
      // The record dot in the frame's upper corner blinks while PIP films.
      float rec = fill(length(p - vec2(box.x - 0.16, box.y - 0.16)) - 0.055) * step(0.0, sin(uTime * 9.0));
      tint = mix(tint, vec3(1.0, 0.05, 0.08) * 2.6, rec);
      m.x = max(m.x, rec);
    } else {
      float blink = 0.35 + 0.65 * step(0.0, sin(uTime * 5.0));
      m.x = fill(r - 0.42) * blink;
      m.y = exp(-max(0.0, r - 0.42) * 7.0) * 0.6 * blink;
      tint = vec3(1.0, 0.05, 0.08) * 2.4;
      led = vec3(1.0, 0.05, 0.08);
    }

    float fade = uParam.w > 0.5 ? 1.0 : 1.0 - smoothstep(0.55, 1.0, age);
    float window = uExtra.z > 0.5 ? figureWindow() : bodyWindow();
    float light = max(max(m.x, m.z), m.y * 0.6);
    float alpha = max(light, m.w * (1.0 - light)) * fade * mix(0.18, 1.0, window);
    if (alpha < 0.008) discard;
    vec3 col = led * 1.3 * m.y;
    col = mix(col, gold * 1.35, m.z);
    col = mix(col, tint, m.x);
    col *= step(m.w * (1.0 - light), light);
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
