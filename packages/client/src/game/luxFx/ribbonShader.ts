// The lacquered stroke of LUX's kit: every S-curve, sweep and trail is one calligraphic ribbon, pointed at both
// ends, in flat bands like a product shot of gloss: a black edge, a gold band, a pearl body, one travelling
// highlight. Black is drawn as black (premultiplied alpha), so the ribbon holds on a bright road as well.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { LUX_PALETTE_GLSL } from "./palette.ts";

/** Values of `uParam.w`. */
export const RIBBON = {
  /** Opaque lacquer: ink edge, gold band, pearl body, highlight. */
  gloss: 0,
  /** Three thin strands in the team colour with travelling points of light: the fibre of her ponytail. */
  fibre: 1,
  /** A sheer sweep of light between two gold hairlines. */
  light: 2,
} as const;

/**
 * `uParam.x` age 0..1, `uParam.y` share of the life in which the stroke wipes in from tail to tip (0 = present at
 * once, as for a trail that grows by itself), `uParam.z` intensity, `uParam.w` one of `RIBBON`.
 * UV.x runs along the stroke from tail to tip, UV.y across it.
 */
export const LUX_RIBBON_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform float uTime;
  varying vec2 vUv;
  ${LUX_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float share = uParam.y;
    float hdr = uParam.z;
    float variant = uParam.w;
    float u = clamp(vUv.x, 0.0, 1.0);
    float c = vUv.y * 2.0 - 1.0;

    float head = share > 0.001 ? smoothstep(0.0, share, age) * 1.06 : 1.06;
    float erase = smoothstep(0.58, 1.0, age) * 1.1 - 0.1;
    float along = smoothstep(erase, erase + 0.12, u) * (1.0 - smoothstep(head - 0.05, head, u));

    // Calligraphic width: a point at each end, full in the middle; the stroke thins as it leaves.
    float width = pow(sin(u * 3.14159), 0.55) * mix(1.0, 0.35, smoothstep(0.62, 1.0, age));
    float s = c / max(width, 0.03);
    float aa = fwidth(s) * 1.2 + 0.02;
    float body = (1.0 - smoothstep(1.0 - aa, 1.0, abs(s))) * along;
    if (body < 0.01) discard;

    vec3 gold = goldOf(uAccent);
    vec3 col;
    float alpha;
    if (variant < 0.5) {
      col = LUX_PEARL_L * 1.05;
      col = mix(col, gold * 1.15, 1.0 - smoothstep(-0.46, -0.40, s));
      col = mix(col, LUX_INK_L, 1.0 - smoothstep(-0.70, -0.64, s));
      col = mix(col, gold * 1.3, smoothstep(0.80, 0.86, s));
      // The highlight sits just behind the head while it runs and slides off the tip afterwards.
      float at = share > 0.001 ? mix(head - 0.2, 1.2, smoothstep(share, 1.0, age)) : 0.72;
      float shine = exp(-pow((u - at) * 7.0, 2.0)) * smoothstep(0.02, 0.10, s) * (1.0 - smoothstep(0.42, 0.52, s));
      col = mix(col, LUX_WHITE_L * 2.3, shine);
      alpha = body * 0.94;
    } else if (variant < 1.5) {
      float strand = 0.0;
      for (int i = -1; i <= 1; i++) strand = max(strand, 1.0 - smoothstep(0.10, 0.22, abs(s - float(i) * 0.58)));
      float points = pow(max(0.0, sin(u * 46.0 - uTime * 11.0 + s * 5.0)), 10.0);
      col = mix(ledColor(uTeam) * 1.5, LUX_WHITE_L * 2.4, points);
      alpha = body * strand * (0.55 + 0.45 * u);
    } else {
      float rim = smoothstep(0.80, 0.90, abs(s));
      col = mix(LUX_PEARL_L * 1.2, gold * 1.4, rim);
      alpha = body * mix(0.20, 0.85, rim);
    }

    // On a body the stroke gives way, so the figure it passes reads through it.
    alpha *= mix(0.14, 1.0, bodyWindow());
    if (alpha < 0.008) discard;
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
