// Fragment shaders of MVP's own shapes, for the shared effect vertex shader and uniforms (`sudoFx/shaders.ts`,
// premultiplied alpha). Everything is drawn as enamelled metal: a navy keyline, brass in flat tones, an ivory edge,
// and the mainspring's team-coloured glow around it. The glow is added light (no alpha), so it never covers a body.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { MVP_PALETTE_GLSL } from "./palette.ts";

const HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${MVP_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  // d: signed distance to the metal (negative inside), tone 0..1 across it. Returns premultiplied colour.
  vec4 enamel(float d, float tone, float glowWidth, float hdr, float fade, float open) {
    float metal = aa(d);
    float keyline = aa(d - 0.022) - metal;
    float edge = aa(d + 0.02);
    vec3 col = brassTone(uAccent, tone);
    col = mix(col * 0.8, MVP_IVORY * 1.7, (metal - edge) * 0.8);
    float glow = exp(-max(d, 0.0) / max(glowWidth, 1e-3)) * (1.0 - metal);
    float a = (metal * 0.94 + keyline * 0.7) * fade * mix(0.16, 1.0, open);
    vec3 rgb = (col * metal * hdr + MVP_NAVY * keyline) * fade * mix(0.16, 1.0, open);
    rgb += springGlow(uTeam) * glow * 0.34 * hdr * fade * open;
    return vec4(rgb, a);
  }
`;

/** Values of `uExtra.y` for `MVP_GEAR_FRAG`. */
export const GEAR = {
  /** An open ring with teeth on its outside. */
  ring: 0,
  /** A wheel with hub and five spokes. */
  wheel: 1,
  /** A circle of pins, as on an escapement. */
  pins: 2,
} as const;

/**
 * A gear on a unit quad. `uParam`: x age, y phase (radians), z intensity. `uExtra`: x teeth, y one of `GEAR`,
 * z turn speed in teeth per second (signed), w 1 when it turns in ratchet steps instead of smoothly.
 */
export const MVP_GEAR_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    float age = clamp(uParam.x, 0.0, 1.0);
    float teeth = max(3.0, uExtra.x);
    float s = uTime * uExtra.z;
    float stepped = floor(s) + smoothstep(0.0, 0.22, fract(s));
    float turn = uParam.y + mix(s, stepped, step(0.5, uExtra.w)) * TAU / teeth;
    float a = atan(p.y, p.x) + turn;
    float style = uExtra.y;

    float d;
    float tone;
    if (style < 1.5) {
      float tooth = smoothstep(-0.18, 0.18, cos(a * teeth));
      float outer = mix(0.70, 0.86, tooth);
      float inner = style < 0.5 ? 0.56 : 0.50;
      d = max(r - outer, inner - r);
      tone = 0.2 + 0.6 * smoothstep(inner, outer, r) + 0.15 * tooth;
      if (style > 0.5) {
        float spoke = abs(sin(a * 2.5)) * r - 0.055;
        float hub = min(abs(r - 0.15) - 0.06, max(spoke, r - 0.52));
        d = min(d, hub);
        tone = mix(0.45, tone, step(0.5, r));
      }
    } else {
      float cell = TAU / teeth;
      float local = (fract(a / cell) - 0.5) * cell;
      vec2 q = vec2(cos(local) * r - 0.76, sin(local) * r);
      d = min(length(q) - 0.06, abs(r - 0.76) - 0.008);
      tone = 0.85;
    }

    float fade = (1.0 - smoothstep(0.62, 1.0, age)) * smoothstep(0.0, 0.06, age + 0.03);
    vec4 c = enamel(d, tone, style > 1.5 ? 0.012 : 0.035, uParam.z, fade, bodyWindow());
    if (max(c.a, max(c.r, max(c.g, c.b))) < 0.012) discard;
    gl_FragColor = c;
    #include <colorspace_fragment>
  }
`;

/** Values of `uExtra.y` for `MVP_SEAL_FRAG`. */
export const SEAL = {
  /** Clock face: twelve ticks and one hand that sweeps `uExtra.z` radians from `uParam.y` in the first `uExtra.x` of the life. */
  dial: 0,
  /** The mainspring: a spiral of `uExtra.x` coils, turned by `uParam.y` and on at `uExtra.z` radians per second. */
  spring: 1,
  /** MAINSPRING's emblem, the wind-up key, turned by `uParam.y` and on by `uExtra.z` clicks of an eighth turn per second. */
  key: 2,
  /** A music box's pinned disc, turned by `uParam.y` and on at `uExtra.z` radians per second. */
  disc: 3,
  /** Cracks mended with gold, growing from the middle. */
  cracks: 4,
} as const;

/**
 * Flat emblems on a unit quad (ground decals and plates held up to the camera).
 * `uParam`: x age, y phase, z intensity. `uExtra`: x count, y one of `SEAL`, z speed or sweep, w 1 for a ground
 * decal that gives way inside team rings as well as on bodies.
 */
export const MVP_SEAL_FRAG = /* glsl */ `
  ${HEAD}
  float box(vec2 q, vec2 b) { vec2 e = abs(q) - b; return max(e.x, e.y); }

  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    float age = clamp(uParam.x, 0.0, 1.0);
    float style = uExtra.y;
    float a = atan(p.x, p.y);
    float d = 1.0;
    float tone = 0.6;
    float lit = 0.0;

    if (style < 0.5) {
      float rim = min(abs(r - 0.94) - 0.016, abs(r - 0.86) - 0.006);
      float cell = TAU / 12.0;
      float idx = floor(a / cell + 0.5);
      float local = a - idx * cell;
      float longTick = step(0.5, 1.0 - abs(sign(mod(idx, 3.0))));
      float tick = box(vec2(sin(local) * r, cos(local) * r - mix(0.78, 0.74, longTick)), vec2(mix(0.012, 0.022, longTick), mix(0.05, 0.09, longTick)));
      float run = clamp(age / max(uExtra.x, 0.02), 0.0, 1.0);
      float hand = uParam.y + uExtra.z * run;
      vec2 h = vec2(p.x * cos(hand) - p.y * sin(hand), p.x * sin(hand) + p.y * cos(hand));
      float needle = box(h - vec2(0.0, 0.33), vec2(0.03 * (1.0 - h.y * 0.8), 0.36));
      d = min(min(rim, tick), min(needle, r - 0.07));
      tone = 0.6 + 0.3 * step(needle, 0.0);
      float swept = mod(a - uParam.y + TAU, TAU);
      lit = step(swept, uExtra.z * run) * smoothstep(0.84, 0.3, r) * 0.22;
    } else if (style < 1.5) {
      float coils = max(2.0, uExtra.x);
      float w = fract(r * coils - (a + uParam.y + uTime * uExtra.z) / TAU);
      float band = abs(w - 0.5) - 0.085;
      d = max(band / coils, max(r - 0.95, 0.12 - r));
      d = min(d, abs(r - 0.07) - 0.035);
      tone = 0.35 + 0.5 * w;
    } else if (style < 2.5) {
      float clicks = uTime * uExtra.z;
      float t = uParam.y + (floor(clicks) + smoothstep(0.0, 0.3, fract(clicks))) * TAU / 8.0;
      vec2 q = vec2(p.x * cos(t) - p.y * sin(t), p.x * sin(t) + p.y * cos(t));
      float bows = min(abs(length(q - vec2(-0.36, 0.22)) - 0.25) - 0.085, abs(length(q - vec2(0.36, 0.22)) - 0.25) - 0.085);
      float stem = box(q - vec2(0.0, -0.22), vec2(0.075, 0.46));
      float collar = box(q - vec2(0.0, -0.42), vec2(0.16, 0.05));
      d = min(min(bows, stem), collar);
      tone = 0.45 + 0.4 * smoothstep(-0.6, 0.5, q.y);
    } else if (style < 3.5) {
      float t = a + uParam.y + uTime * uExtra.z;
      float track = floor(r * 7.0);
      float cells = 6.0 + track * 5.0;
      float ci = floor(t / TAU * cells);
      float on = step(0.52, hash1(ci + track * 17.0));
      vec2 q = vec2((fract(t / TAU * cells) - 0.5) * TAU * r / cells * 7.0, fract(r * 7.0) - 0.5);
      float pin = length(q) - 0.14 * on;
      d = min(pin / 7.0, min(abs(r - 0.96) - 0.014, abs(r - 0.14) - 0.012));
      d = max(d, r - 0.98);
      tone = 0.8;
    } else {
      float grow = smoothstep(0.0, 0.25, age);
      for (int i = 0; i < 5; i++) {
        float fi = float(i);
        float th = fi * 1.2566 + hash1(fi + uParam.y) * 0.7;
        float len = (0.5 + 0.45 * hash1(fi * 3.1 + uParam.y)) * grow;
        vec2 q = vec2(p.x * cos(th) - p.y * sin(th), p.x * sin(th) + p.y * cos(th));
        float zig = (abs(fract(q.y * 5.0 + hash1(fi)) - 0.5) - 0.25) * 0.09;
        float line = max(abs(q.x - zig) - 0.014 * (1.2 - q.y), max(q.y - len, 0.06 - q.y));
        d = min(d, line);
      }
      tone = 0.9;
    }

    float fade = (1.0 - smoothstep(0.6, 1.0, age)) * smoothstep(0.0, 0.08, age + 0.04);
    float open = uExtra.w > 0.5 ? figureWindow() : bodyWindow();
    vec4 c = enamel(d, tone, uExtra.w > 0.5 ? 0.02 : 0.03, uParam.z, fade, open);
    c.rgb += springGlow(uTeam) * lit * fade * open;
    if (max(c.a, max(c.r, max(c.g, c.b))) < 0.012) discard;
    gl_FragColor = c;
    #include <colorspace_fragment>
  }
`;

/** Values of `uExtra.y` for `MVP_RACK_FRAG`. */
export const RACK = {
  /** Escapement trail: `uExtra.x` separate ticks, the oldest fading first. */
  ticks: 0,
  /** A toothed rack on a needle: wipes forward, then lets go from the tail. */
  rack: 1,
  /** A feather-plate of the tutu, or a clock hand: a tapered blade. `uExtra.z` 1 for a navy plate with a brass rim. */
  plate: 2,
  /** A thin thread with `uExtra.x` beads running along it. */
  thread: 3,
} as const;

/**
 * A straight strip, UV.x from tail to tip, UV.y across. `uParam`: x age, y phase, z intensity.
 * `uExtra`: x count, y one of `RACK`, z variant.
 */
export const MVP_RACK_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float u = vUv.x;
    float across = vUv.y * 2.0 - 1.0;
    float style = uExtra.y;
    float count = max(1.0, uExtra.x);
    float d = 1.0;
    float tone = 0.6;
    float fade = 1.0 - smoothstep(0.7, 1.0, age);

    if (style < 0.5) {
      float cell = fract(u * count);
      d = max(abs(cell - 0.5) - 0.2, abs(across) - 0.42) * 0.5;
      // The trail is laid down from the tail forward; a tick lives for part of the age only.
      fade = (1.0 - smoothstep(u * 0.6 + 0.25, u * 0.6 + 0.5, age)) * step(u, age * 6.0 + 0.05);
      tone = 0.8;
    } else if (style < 1.5) {
      float front = smoothstep(0.0, 0.16, age) * 1.02;
      float tail = smoothstep(0.35, 1.0, age) * 0.98;
      float tooth = step(0.5, fract(u * count));
      float taper = smoothstep(1.0, 0.86, u / max(front, 1e-3));
      float needle = abs(across) - 0.10 * taper;
      float rack = abs(across + 0.34) - mix(0.10, 0.30, tooth) * taper;
      d = min(needle, rack) * 0.5;
      d = max(d, max(u - front, tail - u) * 0.5);
      tone = across > -0.1 ? 0.9 : 0.35 + 0.3 * tooth;
    } else if (style < 2.5) {
      float grow = smoothstep(0.0, 0.2, age);
      float uu = u / max(grow, 1e-3);
      float width = pow(max(sin(clamp(uu, 0.0, 1.0) * 3.14159), 0.0), 0.7) * (0.35 + 0.65 * uu);
      d = (abs(across) - width * 0.92) * 0.5;
      d = max(d, (uu - 1.0) * 0.5);
      float rib = abs(across) - 0.05;
      tone = uExtra.z > 0.5 ? (abs(across) > width * 0.72 ? 0.62 : 0.05) : (rib < 0.0 ? 0.12 : 0.3 + 0.3 * abs(across) / max(width, 1e-3));
    } else {
      float bead = length(vec2((fract(u * count - uTime * 1.5) - 0.5) * 2.0, across)) - 0.5;
      d = min(abs(across) - 0.12, bead) * 0.5;
      d = max(d, (u - smoothstep(0.0, 0.25, age) * 1.02) * 0.5);
      tone = 0.8;
    }

    vec4 c = enamel(d, tone, 0.06, uParam.z, fade, style > 1.5 && style < 2.5 ? figureWindow() : bodyWindow());
    if (max(c.a, max(c.r, max(c.g, c.b))) < 0.012) discard;
    gl_FragColor = c;
    #include <colorspace_fragment>
  }
`;

/** Values of `uExtra.y` for `MVP_RING_FRAG`. */
export const RING = {
  /** The tutu's feather-plates: `uExtra.z` scalloped plates, brass and navy in turn. */
  plates: 0,
  /** Two thin lines with `uExtra.z` ticks between them: a chime that travels outward. */
  chime: 1,
  /** A large gear's rim with `uExtra.z` teeth. */
  rim: 2,
} as const;

/**
 * An annulus, UV.x around (0.5 lies on the mesh's +Z), UV.y from the inner to the outer edge.
 * `uParam`: x age, y phase in turns, z intensity. `uExtra`: x the share of the circle that is drawn (1 whole),
 * y one of `RING`, z count, w 1 when it wipes around from one end, 2 when it opens from the middle to both sides.
 */
export const MVP_RING_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float u = vUv.x;
    float v = vUv.y;
    float style = uExtra.y;
    float count = max(2.0, uExtra.z);
    float share = clamp(uExtra.x, 0.02, 1.0);
    float side = abs(u - 0.5) * 2.0;
    float reveal = smoothstep(0.0, 0.3, age);
    float window = side - share * (uExtra.w > 1.5 ? reveal : 1.0);
    if (uExtra.w > 0.5 && uExtra.w < 1.5) window = max(window, (u - 0.5) * 2.0 + share - 2.0 * share * reveal);
    float cellU = fract((u + uParam.y) * count);
    float idx = floor((u + uParam.y) * count);
    float d;
    float tone;

    if (style < 0.5) {
      float scallop = 1.0 - 0.34 * pow(abs(cellU - 0.5) * 2.0, 2.4);
      d = max(v - scallop * 0.96, 0.16 - v) * 0.4;
      d = max(d, (0.04 - min(cellU, 1.0 - cellU)) * 0.3);
      float navy = mod(idx, 2.0);
      tone = navy > 0.5 ? (v > scallop * 0.8 ? 0.8 : 0.05) : 0.3 + 0.55 * v;
    } else if (style < 1.5) {
      float tick = max(abs(cellU - 0.5) - 0.06, abs(v - 0.7) - 0.2);
      d = min(min(abs(v - 0.93) - 0.035, abs(v - 0.5) - 0.02), tick) * 0.4;
      tone = 0.85;
    } else {
      float tooth = smoothstep(-0.15, 0.15, cos(cellU * TAU));
      d = max(v - mix(0.68, 0.97, tooth), 0.4 - v) * 0.4;
      tone = 0.25 + 0.5 * v + 0.15 * tooth;
    }
    d = max(d, window * 0.5);

    float fade = 1.0 - smoothstep(0.55, 1.0, age);
    vec4 c = enamel(d, tone, 0.02, uParam.z, fade, figureWindow());
    if (max(c.a, max(c.r, max(c.g, c.b))) < 0.012) discard;
    gl_FragColor = c;
    #include <colorspace_fragment>
  }
`;
