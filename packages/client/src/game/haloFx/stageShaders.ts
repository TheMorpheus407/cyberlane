// The stage half of HALO's shaders: equaliser bars, the follow-spot, his autograph, the arcs of his arm and
// cable, and the barcode. Conventions and common uniforms as in `shaders.ts`.
import { HALO_FRAG_HEAD as HEAD } from "./shaders.ts";

/** Values of `uParam.w` for `HALO_BARS_FRAG`. */
export const BARS = {
  /** Bars stand up, dance and fall over the life. */
  beat: 0,
  /** Bars up to `uExtra.x` (0..1 of the row) are live, the rest are stubs; for as long as it is refreshed. */
  level: 1,
  /** A dancing row that goes flat. */
  flatline: 2,
} as const;

/**
 * Equaliser bars. UV.x = bar index + position across the bar, UV.y = height 0..1.
 * The envelope over the row is SIRENE's smile: low in the middle, high toward both ends.
 * `uParam.y` bar count, `uParam.w` one of `BARS`. `uExtra.x` level (see `BARS.level`), `uExtra.y` 1 = the
 * envelope is a mound instead of a smile (a waveform that stands on the ground).
 */
export const HALO_BARS_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float count = max(1.0, uParam.y);
    float hdr = uParam.z;
    float mode = uParam.w;
    float idx = floor(vUv.x);
    float across = fract(vUv.x);
    float h = vUv.y;
    float s = (idx + 0.5) / count;

    float smile = 0.34 + 0.66 * pow(abs(s * 2.0 - 1.0), 1.4);
    float mound = 0.25 + 0.75 * pow(1.0 - abs(s * 2.0 - 1.0), 1.2);
    float envelope = mix(smile, mound, step(0.5, uExtra.y));
    float dance = 0.55 + 0.45 * sin(uTime * (7.0 + 5.0 * hash1(idx)) + idx * 2.4);
    float level = envelope * dance;
    float live = 1.0;
    float fade = 1.0;
    if (mode < 0.5) {
      float rise = smoothstep(0.0, 0.16, age - hash1(idx + 3.0) * 0.06);
      float fall = 1.0 - smoothstep(0.62, 0.96, age + hash1(idx + 7.0) * 0.08);
      level *= rise * fall;
    } else if (mode < 1.5) {
      live = step(s, uExtra.x);
      level = mix(0.07, level, live);
    } else {
      level = mix(level, 0.035, smoothstep(0.05, 0.55, age));
      fade = 1.0 - smoothstep(0.75, 1.0, age);
    }
    level = max(level, 0.03);

    float bar = smoothstep(0.14, 0.2, across) * smoothstep(0.86, 0.8, across);
    float body = bar * step(h, level);
    float cap = bar * smoothstep(0.045, 0.0, abs(h - level));
    if ((body + cap) * fade < 0.02) discard;

    vec3 team = electricTeam(uTeam);
    vec3 col = mix(team * 0.45, mix(team, uAccent * 1.3, 0.5), smoothstep(0.0, max(level, 0.05), h));
    col = mix(col, team * 0.35, 1.0 - live);
    col = mix(col, SILVER * 2.0, cap * live);
    float a = max(body * mix(0.3, 0.74, live), cap * mix(0.4, 1.0, live)) * fade;
    a *= mix(0.12, 1.0, bodyWindow());
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;

/**
 * A follow-spot: a cone of light from above, sheer enough that the figure inside stays the picture, and fading
 * out toward the lamp so that it never ends in an edge over a name plate.
 * UV.x around the cone, UV.y 0 at the ground to 1 at the lamp. `uParam.y` 1 = held (no fade over the life),
 * `uParam.w` strength of the light shafts. `uExtra.x` 0..1 dims the cone (a lamp going out).
 */
export const HALO_SPOT_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float held = step(0.5, uParam.y);
    float hdr = uParam.z;
    float h = vUv.y;

    vec3 viewDir = normalize(cameraPosition - vWorldPos);
    float facing = abs(dot(normalize(vNormalW), viewDir));
    // Thick in the middle, gone at the silhouette: a volume, not a shell. The middle is the white core.
    float depth = pow(facing, 1.6);
    float core = pow(facing, 5.0);
    // The cobalt edge: a thin line just inside the silhouette, so the cone has a drawn contour in his colour.
    float edge = smoothstep(0.1, 0.24, facing) * smoothstep(0.46, 0.3, facing);
    float shafts = 0.75 + 0.25 * sin(vUv.x * TAU * 9.0 + uTime * 0.7) * uParam.w;
    float along = smoothstep(0.0, 0.06, h) * mix(0.45, 1.0, h) * (1.0 - smoothstep(0.5, 1.0, h));
    // Haze where the cone meets the ground: slow uneven wisps in the lowest part.
    float wisp = 0.6 + 0.4 * sin(vUv.x * TAU * 3.0 - uTime * 0.9) * sin(vUv.x * TAU * 7.0 + uTime * 0.5 + h * 20.0);
    float haze = smoothstep(0.2, 0.0, h) * smoothstep(0.0, 0.02, h) * wisp;
    float fade = mix(smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.6, 1.0, age)), 1.0, held);
    float lit = (1.0 - clamp(uExtra.x, 0.0, 1.0)) * fade;
    float body = depth * shafts * along * 0.22;
    float a = (body + edge * along * 0.3 + haze * 0.3) * lit;
    a *= mix(0.35, 1.0, bodyWindow());
    if (a < 0.008) discard;
    vec3 cobalt = uAccent * 1.5;
    vec3 col = mix(cobalt, vec3(1.0, 1.0, 1.0) * 1.5, core * 0.85);
    col = mix(col, cobalt * 1.3, edge * (1.0 - core));
    col = mix(col, mix(cobalt, electricTeam(uTeam), 0.35) * 1.2, haze * 0.6);
    gl_FragColor = vec4(col * hdr * a, a * 0.3);
    #include <colorspace_fragment>
  }
`;

/**
 * His autograph: one looping line written on the ground from start to end, then left to fade.
 * UV.x along the line, UV.y across it. `uParam.y` share of the life the writing takes.
 */
export const HALO_SIGN_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float hdr = uParam.z;
    float writeFor = max(0.05, uParam.y);
    float pen = age / writeFor;
    float written = smoothstep(pen + 0.004, pen - 0.01, vUv.x);
    float nib = written * smoothstep(pen - 0.07, pen, vUv.x) * step(pen, 1.05);
    float across = abs(vUv.y * 2.0 - 1.0);
    float core = smoothstep(0.55, 0.3, across);
    float edge = smoothstep(1.0, 0.8, across);
    float fade = 1.0 - smoothstep(0.72, 1.0, age);
    float a = written * edge * fade;
    a *= mix(0.2, 1.0, figureWindow());
    if (a < 0.012) discard;
    vec3 col = mix(uAccent * 1.4, SILVER * 1.9, core);
    col = mix(col, SILVER * 3.0, nib);
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;

/** Values of `uParam.w` for `HALO_ARC_FRAG`. */
export const ARC = {
  /** The coiled microphone cable: whips out from tail to tip and is pulled back in. */
  cable: 0,
  /** A harmonic ribbon: a wave line riding the arc, wiping in from tail to tip. */
  ribbon: 1,
} as const;

/**
 * An arc band around the figure. UV.x along the arc from tail to tip, UV.y from the inner to the outer edge.
 * `uParam.y` coils (cable) or cycles (ribbon) along the arc, `uParam.w` one of `ARC`.
 */
export const HALO_ARC_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float turns = uParam.y;
    float hdr = uParam.z;
    float mode = uParam.w;
    float u = vUv.x;
    float v = vUv.y * 2.0 - 1.0;
    vec3 team = electricTeam(uTeam);
    vec3 col;
    float a;

    float held = step(0.5, uExtra.x);
    float reach = mix(smoothstep(0.0, 0.3, age) * 1.04, 1.04, held);
    float lead = smoothstep(reach, reach - 0.04, u);
    if (mode < 0.5) {
      // Pulled back in: the tail lets go after the snap.
      float let = mix(smoothstep(0.45, 1.0, age) * 1.05, -1.0, held);
      float span = lead * smoothstep(let - 0.02, let + 0.05, u);
      float taper = mix(mix(0.72, 0.36, u), uExtra.y, held);
      float cord = smoothstep(taper, taper - 0.12, abs(v));
      // The coil: slanted windings, lit on their upper side.
      float wind = fract(u * turns + v * 0.35);
      float groove = smoothstep(0.0, 0.18, wind) * smoothstep(1.0, 0.82, wind);
      float shine = smoothstep(0.25, 0.0, abs(v + 0.12)) * groove;
      float tip = smoothstep(reach - 0.07, reach, u) * lead * (1.0 - held);
      col = mix(uAccent * 0.35, uAccent * 1.25, groove);
      col = mix(col, SILVER * 1.7, shine * 0.8);
      col = mix(col, SILVER * 2.6, tip);
      a = cord * span * mix(0.92, 1.0, groove);
      // A thin line in the team colour runs outside the cable, so the swing belongs to a side.
      float rim = smoothstep(0.1, 0.0, abs(abs(v) - 0.7)) * span * (1.0 - smoothstep(0.5, 0.9, age)) * (1.0 - held);
      col = mix(col, team * 1.2, rim * (1.0 - a)); a = max(a, rim * 0.8);
    } else {
      float fade = 1.0 - smoothstep(0.5, 1.0, age);
      float ends = pow(max(sin(u * 3.14159), 0.0), 0.5);
      float y = 0.55 * ends * sin(TAU * turns * u - age * 22.0);
      float core = lineOf(v - y, 1.3);
      float sheath = lineOf(v - y, 3.4);
      float inside = step(min(0.0, y), v) * step(v, max(0.0, y));
      float edge = lineOf(abs(v) - 0.92, 0.9) * 0.6;
      col = team * 0.9 * inside; a = inside * 0.24;
      col = mix(col, team * 1.15, edge * (1.0 - a)); a = max(a, edge * 0.7);
      col = mix(col, uAccent * 1.5, sheath); a = max(a, sheath * 0.8);
      col = mix(col, SILVER * 2.1, core); a = max(a, core);
      a *= lead * fade;
    }

    float open = figureWindow();
    // A held cable runs to his own wrist: it keeps most of its weight over his body, or it would end in the air.
    a *= mix(mix(0.2, 0.7, held), 1.0, open);
    if (a < 0.012) discard;
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;

/**
 * The barcode from his wrist, as a strip on the ground: bars of uneven width, read once by a bright line.
 * UV.x along the strip, UV.y across.
 */
export const HALO_CODE_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float hdr = uParam.z;
    float cell = floor(vUv.x * 46.0);
    float bar = step(0.46, hash1(cell)) * step(0.08, vUv.x) * step(vUv.x, 0.92);
    float frame = step(0.1, vUv.y) * step(vUv.y, 0.9);
    float scan = smoothstep(0.06, 0.0, abs(vUv.x - age * 1.5));
    float fade = smoothstep(0.0, 0.08, age) * (1.0 - smoothstep(0.6, 1.0, age));
    float a = bar * frame * fade * 0.85;
    a = max(a, scan * frame * fade);
    a *= mix(0.15, 1.0, figureWindow());
    if (a < 0.012) discard;
    vec3 col = mix(SILVER * 1.1, SILVER * 2.6, scan);
    col = mix(col, uAccent * 1.3, 0.25 * (1.0 - scan));
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;
