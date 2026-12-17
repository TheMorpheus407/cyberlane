// Fragment shaders of HALO's kit (`docs/characters/halo.md`: clean arcs and a sound-wave line, cobalt and silver
// with white). Everything is a thin clean line with a cobalt sheath and a silver-white core over a sheer body in
// the team colour, so the team reads from the body and the figure from the line. Premultiplied alpha like the
// substrate's shaders; all of them thin out over bodies and team rings (`figureWindow`).
// Common uniforms: `uParam.x` age 0..1, `uParam.z` intensity; `uTeam` team colour, `uAccent` cobalt.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { SUDO_PALETTE_GLSL } from "../sudoFx/shaders.ts";

/** Uniforms, varyings and helpers every shader of the kit starts with. */
export const HALO_FRAG_HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  varying vec3 vNormalW;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}
  const float TAU = 6.2831853;
  // Silver-white; brighter than 1 so only the core line blooms.
  const vec3 SILVER = vec3(0.86, 0.92, 1.0);

  // Coverage of a line of half-width \`px\` pixels around the zero set of \`f\`.
  float lineOf(float f, float px) {
    float w = max(length(vec2(dFdx(f), dFdy(f))), 1e-5);
    return 1.0 - smoothstep(px - 0.75, px + 0.75, abs(f) / w);
  }

  float hash1(float n) {
    return fract(sin(n * 127.1) * 43758.5453);
  }
`;

/** Values of `uParam.w` for `HALO_WAVE_FRAG`. */
export const WAVE = {
  /** A wave packet runs from tail to tip over the life. */
  pulse: 0,
  /** The whole line at once, ringing out like a plucked string. */
  pluck: 1,
  /** The whole line at once and flowing, for as long as it is refreshed. */
  held: 2,
  /** A waveform that goes flat. */
  flatline: 3,
} as const;

/**
 * The sound-wave line on a strip: the fundamental with its silver core, one overtone in the team colour.
 * UV.x along the strip, UV.y across. `uParam.y` cycles along the strip, `uParam.w` one of `WAVE`.
 * `uExtra.x` amplitude (share of the half width), `uExtra.y` overtone strength, `uExtra.z` packet length (pulse).
 */
export const HALO_WAVE_FRAG = /* glsl */ `
  ${HALO_FRAG_HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float cycles = uParam.y;
    float hdr = uParam.z;
    float mode = uParam.w;
    float u = vUv.x;
    float v = vUv.y * 2.0 - 1.0;
    float amp = uExtra.x;
    float overtone = uExtra.y;

    float ends = pow(max(sin(u * 3.14159), 0.0), 0.55);
    float env = ends;
    float present = 1.0;
    float flow = uTime * 5.5;
    if (mode < 0.5) {
      float head = age * (1.0 + uExtra.z) ;
      float back = head - uExtra.z;
      present = smoothstep(back - 0.02, back + uExtra.z * 0.6, u) * smoothstep(head + 0.015, head - 0.03, u);
      env *= 0.35 + 0.65 * smoothstep(back, head, u);
    } else if (mode < 1.5) {
      // Plucked: full swing at once, then a quick decay; the phase runs on so the line shivers.
      env *= exp(-age * 3.2);
      present = 1.0 - smoothstep(0.7, 1.0, age);
      flow = age * 34.0;
    } else if (mode < 2.5) {
      present = 1.0;
    } else {
      env *= 1.0 - smoothstep(0.08, 0.62, age);
      present = 1.0 - smoothstep(0.78, 1.0, age);
    }

    float phase = TAU * cycles * u - flow;
    float y1 = amp * env * sin(phase);
    float y2 = amp * 0.42 * env * overtone * sin(phase * 2.0 + 1.3);
    float f1 = v - y1;
    float f2 = v - y1 - y2;

    float core = lineOf(f1, 1.3);
    float sheath = lineOf(f1, 3.6);
    float over = lineOf(f2, 1.1) * step(0.01, overtone);
    // The body between the axis and the line: sheer team colour, so the wave has mass without hiding anything.
    float inside = step(min(0.0, y1), v) * step(v, max(0.0, y1));
    float axis = lineOf(v, 0.8) * 0.35;

    vec3 team = electricTeam(uTeam);
    vec3 col = team * 0.9 * inside;
    float a = inside * 0.22;
    col = mix(col, team * 1.2, over); a = max(a, over * 0.85);
    col = mix(col, uAccent * 1.5, sheath); a = max(a, sheath * 0.8);
    col = mix(col, SILVER * 2.1, core); a = max(a, core);
    col = mix(col, team, axis * (1.0 - a)); a = max(a, axis * 0.5);

    a *= present;
    float open = figureWindow();
    a *= mix(mix(0.08, 0.5, core), 1.0, open);
    if (a < 0.012) discard;
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;

/** Values of `uParam.w` for `HALO_RING_FRAG`. */
export const RING = {
  /** Rings leave the centre one after another and fade. */
  burst: 0,
  /** Rings travel outward for as long as the mesh is refreshed. */
  held: 1,
  /** Wave fronts: arcs of `uExtra.x` radians around the forward axis that leave the centre one after another. */
  fronts: 2,
  /** One ring that fills clockwise to `uExtra.x` (0..1), with a faint track. */
  progress: 3,
  /** Rings close in on the centre (a lock). */
  closing: 4,
} as const;

/**
 * Concentric sound rings on a flat quad. Perfect circles, except that the second ring has a gap and sits off
 * centre: the one detail that breaks his symmetry. UV centred on 0.5; forward is +v.
 * `uParam.y` ring count, `uParam.w` one of `RING`. `uExtra.x` span or progress, `uExtra.y` angle of the gap,
 * `uExtra.z` line weight (1 = normal), `uExtra.w` strength of the light pool inside.
 */
export const HALO_RING_FRAG = /* glsl */ `
  ${HALO_FRAG_HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float count = max(1.0, uParam.y);
    float hdr = uParam.z;
    float mode = uParam.w;
    vec2 p = vUv * 2.0 - 1.0;
    float weight = max(0.4, uExtra.z);

    vec3 team = electricTeam(uTeam);
    vec3 col = vec3(0.0);
    float a = 0.0;
    float fade = mode > 0.5 && mode < 1.5 ? 1.0 : mode > 2.5 && mode < 3.5 ? 1.0 : 1.0 - smoothstep(0.55, 1.0, age);

    if (mode > 2.5 && mode < 3.5) {
      float r = length(p);
      float ang = fract(atan(p.x, p.y) / TAU);
      float track = lineOf(r - 0.9, 1.0);
      float fill = lineOf(r - 0.9, 2.4 * weight) * step(ang, uExtra.x);
      float tip = fill * smoothstep(uExtra.x - 0.05, uExtra.x, ang);
      float ticks = lineOf(r - 0.9, 5.0) * step(0.9, fract(ang * 16.0 + 0.05)) * 0.6;
      col = team * 0.8 * (track + ticks);
      a = (track + ticks) * 0.5;
      col = mix(col, uAccent * 1.5, fill); a = max(a, fill * 0.9);
      col = mix(col, SILVER * 2.2, tip); a = max(a, tip);
    } else {
      for (int i = 0; i < 6; i++) {
        float fi = float(i);
        if (fi >= count) break;
        float local;
        if (mode > 0.5 && mode < 1.5) local = fract(uTime * 0.9 - fi / count);
        else local = clamp((age * (1.0 + 0.16 * count) - fi * 0.16) / 1.0, 0.0, 1.0);
        float grow = 1.0 - pow(1.0 - local, 2.6);
        if (mode > 3.5) grow = 1.0 - grow;
        float radius = mix(0.1, 0.96, grow) * (1.0 - fi * 0.035);
        // The second ring is the broken one: off centre and open at one place.
        vec2 q = i == 1 ? p - vec2(0.045, -0.03) : p;
        float r = length(q);
        float ang = atan(q.x, q.y);
        float cut = 1.0;
        if (i == 1) cut = smoothstep(0.26, 0.4, abs(mod(ang - uExtra.y + 3.14159, TAU) - 3.14159));
        if (mode > 1.5 && mode < 2.5) cut *= smoothstep(uExtra.x * 0.5, uExtra.x * 0.5 - 0.12, abs(ang));
        float life = (mode > 0.5 && mode < 1.5) ? sin(local * 3.14159) : step(0.001, local) * (1.0 - smoothstep(0.7, 1.0, local));
        float thick = weight * mix(2.6, 1.2, local);
        float sheath = lineOf(r - radius, thick + 1.8) * cut * life;
        float core = lineOf(r - radius, thick * 0.55) * cut * life;
        // Odd rings are the team's, even ones his own: the pair reads as one chord.
        vec3 body = mod(fi, 2.0) < 0.5 ? uAccent * 1.45 : team * 1.15;
        col = mix(col, body, sheath); a = max(a, sheath * 0.82);
        col = mix(col, SILVER * 2.1, core * (mod(fi, 2.0) < 0.5 ? 1.0 : 0.45)); a = max(a, core);
      }
      float pool = uExtra.w * (1.0 - smoothstep(0.0, 0.95, length(p))) * (1.0 - age);
      col += team * 0.6 * pool * (1.0 - a);
      a = max(a, pool * 0.3);
    }

    a *= fade;
    float open = figureWindow();
    a *= mix(0.14, 1.0, open);
    if (a < 0.012) discard;
    gl_FragColor = vec4(col * hdr * a, a);
    #include <colorspace_fragment>
  }
`;
