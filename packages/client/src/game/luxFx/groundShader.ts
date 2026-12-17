// What LUX's light leaves on the road: the pool of a spotlight, the wedge a key light sweeps, and the runway
// her dash lays out. Each keeps the exact area of its Program as a hairline, and stands back inside team rings
// and under bodies (`figureWindow`).
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { LUX_PALETTE_GLSL } from "./palette.ts";

/** Values of `uParam.y`. */
export const GROUND = {
  /** Disc of radius 1. `ex0`: 1 = only the marks of the area (the wind-up), 0 = lit. */
  pool: 0,
  /** Wedge around +V with radius 1. `ex0`: half angle, rad. `ex1`: share of the life the sweep takes (0 = only the marks). `ex2`: sweep direction, +1 or -1. */
  sector: 1,
  /** Strip along +V, the whole quad. `ex0`: its length divided by its width, so the edge lamps stay round. */
  runway: 2,
} as const;

/** `uParam.x` age 0..1, `uParam.y` one of `GROUND`, `uParam.z` intensity, `uParam.w` fade of a ground decal. */
export const LUX_GROUND_FRAG = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${LUX_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  float stroke(float d, float w) {
    float aa = fwidth(d) * 1.1 + 0.001;
    return 1.0 - smoothstep(w - aa, w + aa, abs(d));
  }

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float fade = uParam.w;
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    vec3 gold = goldOf(uAccent);

    float lines = 0.0;
    float goldLines = 0.0;
    float wash = 0.0;

    if (mode == 0) {
      if (r > 1.03) discard;
      lines = stroke(r - 0.985, 0.010);
      goldLines = stroke(r - 0.93, 0.005);
      if (uExtra.x < 0.5) {
        // A stage lamp's pool: brightest in the middle, the faint rings of its lens, a flash as it snaps on.
        float flash = 1.0 - smoothstep(0.0, 0.16, age);
        float lens = 0.5 + 0.5 * cos(r * 44.0);
        wash = (pow(max(0.0, 1.0 - r * r), 1.4) * (0.16 + 0.05 * lens) + step(r, 0.985) * 0.05) * (1.0 + 2.2 * flash);
      }
    } else if (mode == 1) {
      if (r > 1.03) discard;
      float ang = atan(p.x, p.y);
      float half_ = uExtra.x;
      float inside = step(abs(ang), half_) * step(r, 0.99);
      lines = stroke(r - 0.985, 0.010) * step(abs(ang), half_);
      goldLines = stroke((abs(ang) - half_) * r, 0.006) * step(r, 0.99) * step(0.08, r);
      if (uExtra.y > 0.0) {
        float sweep = clamp(age / uExtra.y, 0.0, 1.0);
        float headAng = mix(-half_ - 0.2, half_ + 0.2, sweep) * uExtra.z;
        float behind = uExtra.z > 0.0 ? smoothstep(headAng + 0.02, headAng - 0.02, ang) : smoothstep(headAng - 0.02, headAng + 0.02, ang);
        float band = exp(-pow((ang - headAng) * 5.5, 2.0));
        float rays = 0.55 + 0.45 * pow(0.5 + 0.5 * cos(ang * 46.0), 3.0);
        wash = inside * (behind * 0.11 * rays * (1.0 - smoothstep(0.25, 0.9, age)) + band * 0.6 * (1.0 - step(1.0, sweep))) * smoothstep(0.05, 0.3, r);
      } else {
        wash = inside * 0.035;
      }
    } else {
      vec2 q = abs(p);
      float headV = mix(-1.1, 1.3, smoothstep(0.0, 0.45, age));
      goldLines = stroke(q.x - 0.78, 0.012) * step(p.y, headV) * smoothstep(-1.0, -0.8, p.y);
      // Edge lamps come on one after the other as the light runs down the strip.
      float lamp = 1.0 - smoothstep(0.07, 0.11, length(vec2(q.x - 0.90, (fract(p.y * 4.0) - 0.5) * 0.25 * uExtra.x)));
      lines = lamp * step(p.y, headV) * step(-0.98, p.y) * step(p.y, 0.98);
      float sheen = exp(-pow((p.y - headV + 0.25) * 2.2, 2.0));
      wash = step(q.x, 0.76) * (0.05 + 0.30 * sheen) * smoothstep(1.0, 0.8, p.y) * smoothstep(-1.0, -0.8, p.y);
    }

    float open = figureWindow();
    float line = max(lines, goldLines);
    float alpha = max(line * mix(0.3, 1.0, open), wash * open) * fade;
    if (alpha < 0.006) discard;
    vec3 col = LUX_PEARL_L * 1.15;
    col = mix(col, gold * 1.4, goldLines * (1.0 - lines));
    col = mix(col, LUX_WHITE_L * 1.9, lines);
    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
