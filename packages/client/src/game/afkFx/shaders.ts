// Fragment shaders of AFK's effect pools. His shapes are right angles and pixels, so edges are hard steps: nothing
// here is soft plasma. All four write premultiplied colour like the shared pools and thin out over figures
// (`sudoFx/figureWindow.ts`) so bodies, rings and bars stay the easiest things to find.
//
// Uniforms come from the effect manager's pools: `uParam` = (age 0..1, `p1`, `p2` as brightness, `p3`), `uExtra` =
// (`ex0`..`ex3`), `uTeam`, `uAccent`, `uTime`.
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";
import { SUDO_PALETTE_GLSL } from "../sudoFx/shaders.ts";

const HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}
  const vec3 KEY_WHITE = vec3(1.0, 0.95, 0.9);
`;

/**
 * A square plate (`shapes.ts`, `makePlateGeo`). `p1`:
 * 0 brackets: four corner brackets close in from the plate's edge to `ex0` of it, flash, hold and fade
 *   (`ex1` line width, `ex2` arm length as a share of the side);
 * 1 square ring: the plate's outline, thinning with age (`ex0` line width, `ex1` dashes per side or 0, `ex2` dash
 *   scroll, `ex3` strength of a faint fill);
 * 2 progress: the outline lit clockwise up to `ex0` (0..1), corners always lit (`ex1` line width).
 * Line widths are in screen pixels: a plate that grows keeps a thin line, and the line reads the same at every zoom.
 */
export const AFK_PLATE_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float mode = uParam.y;
    vec2 p = vUv * 2.0 - 1.0;
    float d = max(abs(p.x), abs(p.y));
    float px = fwidth(d) + 0.0005;
    float aa = px * 1.2;
    float line = 0.0;
    float fill = 0.0;
    float hot = 0.0;
    float fade = 1.0;
    if (mode < 0.5) {
      float close = 1.0 - pow(1.0 - clamp(age / 0.42, 0.0, 1.0), 3.0);
      float r = mix(0.94, uExtra.x, close);
      float th = uExtra.y * px * 0.5;
      float frame = 1.0 - smoothstep(th, th + aa, abs(d - r));
      float corner = step(r * (1.0 - uExtra.z), min(abs(p.x), abs(p.y)));
      float pip = (1.0 - smoothstep(2.0 * px, 2.0 * px + aa, d)) * step(0.42, age);
      line = max(frame * corner, pip);
      hot = smoothstep(0.36, 0.44, age) * (1.0 - smoothstep(0.44, 0.64, age));
      fade = 1.0 - smoothstep(0.72, 1.0, age);
    } else if (mode < 1.5) {
      float th = uExtra.x * px * 0.5 * (1.0 - 0.5 * age);
      float frame = 1.0 - smoothstep(th, th + aa, abs(d - (0.97 - th)));
      float along = abs(p.x) > abs(p.y) ? p.y : p.x;
      float dash = uExtra.y > 0.5 ? step(0.45, fract(along * uExtra.y * 0.5 + uTime * uExtra.z)) : 1.0;
      line = frame * dash;
      fill = step(d, 0.97) * 0.06 * (1.0 - age) * uExtra.w;
      hot = (1.0 - smoothstep(0.0, 0.2, age)) * 0.6;
      fade = 1.0 - age * age;
    } else {
      float th = uExtra.y * px * 0.5;
      float frame = 1.0 - smoothstep(th, th + aa, abs(d - (0.97 - th)));
      float turn = atan(p.x, -p.y) / 6.2831853 + 0.5;
      float lit = step(turn, uExtra.x);
      float corner = step(0.62, min(abs(p.x), abs(p.y)));
      line = frame * max(corner, mix(0.2, 1.0, lit));
      hot = lit * 0.3;
    }
    float alpha = (line + fill) * fade * mix(0.3, 1.0, figureWindow());
    if (alpha < 0.01) discard;
    vec3 col = mix(electricTeam(uTeam) * 1.15, KEY_WHITE * 2.2, hot * line);
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * A plate of pixels. `p1`:
 * 0 grid: `ex0` cells per side; `ex1` 0 = all lit, cells drop out at random as it ages, 1 = cells light up from
 *   the rim inward and stop short of the middle, 2 = only a band at the rim, dropping out; `ex2` 1 = clipped to
 *   the inscribed disc; `ex3` > 0 = clipped to a wedge of that half angle (radians) about the plate's +Z; `p3`
 *   reseeds the pattern. The middle stays dark in 1 and 2: that is where the figures stand;
 * 1 emote: an 8 by 8 glyph (`ex0`, see `Emote` in `palette.ts`) on a dark display, as on his chest.
 */
export const AFK_PIXEL_FRAG = /* glsl */ `
  ${HEAD}
  const float GLYPHS[32] = float[32](
    0.0, 36.0, 36.0, 0.0, 66.0, 60.0, 0.0, 0.0,
    0.0, 165.0, 66.0, 165.0, 0.0, 60.0, 0.0, 0.0,
    24.0, 24.0, 24.0, 24.0, 0.0, 24.0, 0.0, 0.0,
    32.0, 48.0, 56.0, 60.0, 56.0, 48.0, 32.0, 0.0
  );
  float hash21(vec2 c) {
    return fract(sin(dot(c, vec2(127.1, 311.7))) * 43758.5453);
  }
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    vec3 team = electricTeam(uTeam);
    if (uParam.y < 0.5) {
      float n = max(2.0, uExtra.x);
      vec2 g = vUv * n;
      vec2 cell = floor(g);
      vec2 f = fract(g);
      float square = step(0.14, f.x) * step(f.x, 0.86) * step(0.14, f.y) * step(f.y, 0.86);
      vec2 c = (cell + 0.5) / n * 2.0 - 1.0;
      float h = hash21(cell + uParam.w * 17.0);
      float shape = 1.0;
      float out01 = uExtra.z > 0.5 ? length(c) : max(abs(c.x), abs(c.y));
      shape *= step(out01, 1.0);
      if (uExtra.w > 0.001) shape *= step(abs(atan(c.x, c.y)), uExtra.w);
      float on;
      float bright;
      if (uExtra.y < 0.5) {
        on = step(age * 1.2, h);
        bright = 1.0 - age;
      } else if (uExtra.y < 1.5) {
        on = step(max(0.62, 1.0 - age * 0.6), out01 + h * 0.2) * (1.0 - smoothstep(0.85, 1.0, age));
        bright = 0.3;
      } else {
        on = step(0.62, out01 + h * 0.12) * step(age * 1.2, h);
        bright = 1.0 - age;
      }
      float alpha = square * shape * on * (0.12 + 0.45 * bright) * mix(0.15, 1.0, figureWindow());
      if (alpha < 0.01) discard;
      vec3 col = mix(team, uAccent, step(0.82, h));
      col = mix(col, KEY_WHITE * 1.8, step(0.94, h) * bright);
      gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    } else {
      // one cell of margin around the glyph; the plate's far edge (v = 0) is the top of the display
      vec2 g = vUv * 10.0 - 1.0;
      vec2 cell = floor(g);
      vec2 f = fract(g);
      float inside = step(0.0, cell.x) * step(cell.x, 7.0) * step(0.0, cell.y) * step(cell.y, 7.0);
      float square = step(0.1, f.x) * step(f.x, 0.9) * step(0.1, f.y) * step(f.y, 0.9);
      int index = int(uExtra.x + 0.5) * 8 + int(clamp(cell.y, 0.0, 7.0));
      float lit = floor(mod(GLYPHS[index] / pow(2.0, 7.0 - clamp(cell.x, 0.0, 7.0)), 2.0)) * inside * square;
      // the display flickers on
      lit *= age < 0.1 ? step(0.5, fract(uTime * 28.0)) : 1.0;
      float fade = 1.0 - smoothstep(0.78, 1.0, age);
      vec2 p = vUv * 2.0 - 1.0;
      float border = step(0.92, max(abs(p.x), abs(p.y)));
      vec3 col = mix(team, KEY_WHITE, 0.6) * uParam.z * lit + team * 0.9 * border;
      float alpha = max(0.78, border) * fade;
      gl_FragColor = vec4(col * fade, alpha);
    }
    #include <colorspace_fragment>
  }
`;

/**
 * A rail (`makeRailGeo`) along its +Z. `p1`: 0 dashes, 1 a solid line with square pulses running along it.
 * `ex0` length in metres (so dashes keep their size), `ex1` dash length in metres, `ex2` scroll in metres per
 * second, `ex3` > 0: the rail grows from its start and is complete at age 1 / `ex3`.
 */
export const AFK_RAIL_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float across = abs(vUv.y * 2.0 - 1.0);
    float metres = vUv.x * max(uExtra.x, 0.01);
    float cell = fract((metres - uTime * uExtra.z) / max(uExtra.y, 0.02));
    float grown = uExtra.w > 0.001 ? step(vUv.x, age * uExtra.w) : 1.0;
    float width = 1.0 - smoothstep(0.4, 1.0, age);
    float body;
    float core;
    if (uParam.y < 0.5) {
      float dash = step(cell, 0.55);
      body = step(across, 0.62 * width) * dash;
      core = step(across, 0.22 * width) * dash;
    } else {
      float pulse = step(cell, 0.3);
      body = step(across, 0.5 * width);
      core = step(across, mix(0.14, 0.36, pulse) * width);
    }
    float alpha = body * grown * 0.9 * mix(0.4, 1.0, bodyWindow());
    if (alpha < 0.01) discard;
    vec3 col = mix(electricTeam(uTeam), KEY_WHITE * 2.3, core);
    gl_FragColor = vec4(col * uParam.z * alpha, alpha);
    #include <colorspace_fragment>
  }
`;

/**
 * A keycap block (`makeKeycapGeo`): dark sides, a lit top with the play triangle of his emblem. It flashes when it
 * appears and fades over its last third; `ex0` 1 keeps it solid to the end (a block that is replaced on landing).
 */
export const AFK_KEYCAP_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    vec3 team = electricTeam(uTeam);
    vec3 col;
    if (vUv.x < 1.5) {
      vec2 q = vUv * 2.0 - 1.0;
      float tri = step(-0.34, q.x) * step(q.x, 0.5) * step(abs(q.y), (0.5 - q.x) * 0.62);
      float edge = step(0.8, max(abs(q.x), abs(q.y)));
      col = mix(team * 0.95, KEY_WHITE * 2.0, tri);
      col = mix(col, uAccent * 1.3, edge * (1.0 - tri));
    } else {
      col = team * mix(0.26, 0.5, vUv.y);
      col = mix(col, uAccent * 0.9, step(0.86, vUv.y));
    }
    float fade = uExtra.x > 0.5 ? 1.0 : 1.0 - smoothstep(0.68, 1.0, age);
    float flash = 1.0 + 1.6 * (1.0 - smoothstep(0.0, 0.14, age));
    float alpha = 0.96 * fade * mix(0.55, 1.0, bodyWindow());
    gl_FragColor = vec4(col * uParam.z * flash * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
