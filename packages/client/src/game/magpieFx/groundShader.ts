// What MAGPIE leaves on the road: cracked pavement with a saw-toothed rim on the exact radius, fissures, gouges,
// a gear that counts her Uplink, a stamped hex nut, a wrecked gear. Lines are hard and a little crooked; seams run
// hot rust and cool to ink. The middle of every mark stays open: that is where figures stand.
// Premultiplied alpha on the unit ground plane (UV 0..1 across [-1, 1] x [-1, 1]).
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";

/**
 * `uParam.x` age 0..1, `uParam.y` one of `GROUND`, `uParam.z` intensity, `uParam.w` a seed.
 * `uExtra` xyz per mode (see `GROUND` in `palette.ts`), w the mark's half size in metres. `uTeam` paints every edge that marks an area of effect.
 */
export const GROUND_FRAG = /* glsl */ `
  uniform sampler2D uNoise;
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${FIGURE_WINDOW_FRAG}

  const float TAU = 6.2831853;
  float fill(float d) { return 1.0 - smoothstep(0.0, max(fwidth(d) * 1.4, 0.004), d); }
  float hash1(float n) { return fract(sin(n * 91.3458) * 47453.5453); }
  // A triangle wave 0..1..0 with period 1.
  float tri(float x) { return abs(fract(x) - 0.5) * 2.0; }
  // A saw: rises over most of the period, drops at once.
  float saw(float x) { float f = fract(x); return f < 0.78 ? f / 0.78 : (1.0 - f) / 0.22; }

  // Jagged cracks running outward: n spokes, each with its own kinks; 1 on a crack.
  float cracks(float uAng, float r, float n, float seed, float width) {
    float k = uAng * n;
    float id = floor(k);
    float bend = (hash1(id + seed) - 0.5) * 0.5 + (tri(r * (3.0 + 3.0 * hash1(id + seed + 3.0)) + hash1(id + seed + 7.0)) - 0.5) * 0.2;
    float d = abs(fract(k) - 0.5 + bend * 0.5) * r * TAU / n;
    float reach = 0.55 + 0.42 * hash1(id + seed + 11.0);
    return fill(d - width * (1.15 - r)) * step(r, reach);
  }

  float hexagon(vec2 p, float radius) {
    vec2 q = abs(p);
    return max(q.x * 0.8660254 + q.y * 0.5, q.y) - radius;
  }

  float glint(vec2 p, float size) {
    vec2 q = abs(p) / size;
    return fill(q.x * q.y * 9.0 + max(q.x, q.y) - 1.0);
  }

  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    float ang = atan(p.y, p.x);
    float uAng = fract((ang + TAU) / TAU);
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float hdr = uParam.z;
    float seed = uParam.w;
    float fade = min(1.0, (1.0 - age) * 2.6);
    float rise = 1.0 - pow(1.0 - min(1.0, age * 5.0), 3.0);
    float cool = smoothstep(0.03, 0.4, age);
    // Lines keep their width on the road however large the mark is drawn.
    float thin = 1.0 / max(1.0, uExtra.w * 0.6);
    float grit = texture2D(uNoise, p * 0.9 + seed).r;

    // What each mode fills in: ink (dark), seam (rust, hot while young), edge (team colour), spark (white-hot).
    float ink = 0.0;
    float seam = 0.0;
    float edge = 0.0;
    float spark = 0.0;

    if (mode == 0) {
      if (r > 1.06) discard;
      float teeth = saw(uAng * 22.0 + hash1(floor(uAng * 22.0) + seed) * 0.2);
      float teethDepth = 0.07 * thin;
      float rimR = 1.0 - teethDepth * (1.0 - teeth);
      edge = fill(abs(r - rimR * rise) - 0.016 * thin) + fill(abs(r - (1.0 - 2.0 * teethDepth) * rise) - 0.006 * thin) * 0.6;
      float open = smoothstep(0.26, 0.4, r);
      float big = cracks(uAng, r / max(rise, 0.05), 9.0, seed, 0.03 * thin);
      float fine = cracks(uAng, r / max(rise, 0.05), 17.0, seed + 31.0, 0.016 * thin) * step(0.45, r);
      seam = max(big, fine * 0.8) * open;
      // Broken slabs between the cracks: a few of them sink and read darker.
      float slab = step(0.62, hash1(floor(uAng * 9.0) + floor(r * 3.0) * 13.0 + seed));
      ink = max(seam, slab * 0.34 * open * step(r, 0.9)) * (0.55 + 0.45 * grit);
      spark = exp(-pow((r - rise * 0.96) * 16.0, 2.0)) * (1.0 - smoothstep(0.0, 0.35, age));
    } else if (mode == 1) {
      float along = vUv.y;
      if (abs(p.x) > 1.02) discard;
      float front = min(1.0, age * 4.5);
      float shown = step(1.0 - along, front + 0.02);
      float zig = (tri(along * 6.0 + seed) - 0.5) * 0.55 + (tri(along * 15.0 + seed * 3.0) - 0.5) * 0.18;
      float core = fill(abs(p.x - zig) - 0.10 * (0.5 + grit));
      float branch = fill(abs(p.x - zig - sign(p.x - zig) * tri(along * 9.0 + seed) * 0.5) - 0.04) * step(0.5, hash1(floor(along * 9.0) + seed));
      seam = max(core, branch * 0.7) * shown;
      ink = seam;
      float sideTeeth = 0.94 + 0.05 * saw(along * 14.0);
      edge = fill(abs(abs(p.x) - sideTeeth) - 0.03) * shown * smoothstep(0.0, 0.06, along) * smoothstep(1.0, 0.94, along);
      spark = shown * exp(-pow(((1.0 - along) - front) * 9.0, 2.0)) * core * (1.0 - age);
    } else if (mode == 2) {
      float halfA = max(0.2, uExtra.x);
      float cAng = abs(atan(p.x, -p.y));
      if (r > 1.06 || cAng > halfA + 0.05) discard;
      float inside = fill(cAng - halfA);
      float sweep = min(1.0, age * 4.0);
      // The shovel went from her right to her left: the gouges appear in that order.
      float across = (atan(p.x, -p.y) + halfA) / (2.0 * halfA);
      float shown = step(1.0 - across, sweep + 0.03);
      float rimR = 1.0 - 0.07 * thin * (1.0 - saw(across * 15.0));
      edge = (fill(abs(r - rimR) - 0.016 * thin) + fill(abs(cAng - halfA) * max(r, 0.12) - 0.012 * thin) * step(0.1, r) * step(r, 0.96)) * inside * shown;
      float lane = r * 6.0 + (hash1(floor(across * 5.0) + seed) - 0.5) * 0.8;
      float gouge = fill(abs(fract(lane) - 0.5) - 0.09 * thin) * step(0.5, hash1(floor(lane) + floor(across * 5.0) * 7.0 + seed)) * step(0.22, r) * step(r, 0.9);
      seam = gouge * inside * shown;
      ink = seam;
      spark = shown * exp(-pow((1.0 - across - sweep) * 10.0, 2.0)) * inside * step(0.2, r) * (1.0 - age) * 0.7;
    } else if (mode == 3) {
      if (r > 1.04) discard;
      float progress = clamp(uExtra.x, 0.0, 1.0);
      float lock = clamp(uExtra.y, 0.0, 1.0);
      float enemy = step(0.5, uExtra.z);
      float turn = uTime * (0.10 + 0.5 * lock);
      float cw = fract((atan(p.x, -p.y) + TAU) / TAU);
      float toothId = floor(cw * 16.0);
      float tooth = step(0.2, fract(cw * 16.0)) * step(fract(cw * 16.0), 0.8);
      float body = fill(abs(r - 0.74) - 0.05);
      float cog = fill(abs(r - 0.86) - 0.07) * tooth;
      float lit = step(toothId / 16.0, progress - 0.001);
      edge = max(cog, body * 0.55) * lit;
      ink = max(cog, body) * (1.0 - lit) * 0.6;
      seam = fill(abs(r - 0.74) - 0.012) * (1.0 - lit);
      vec2 q = vec2(p.x * cos(turn * 4.0) - p.y * sin(turn * 4.0), p.x * sin(turn * 4.0) + p.y * cos(turn * 4.0));
      float nut = fill(abs(hexagon(q, 0.42 - 0.1 * lock)) - 0.02);
      seam = max(seam, nut);
      spark = cog * lit * lock * 0.6 + fill(abs(r - mix(0.7, 0.3, lock * lock)) - 0.03) * lock;
      edge = max(edge, enemy * fill(abs(r - mix(1.0, 0.9, fract(uTime * 2.0))) - 0.03) * step(0.5, tri(cw * 8.0)));
    } else if (mode == 4) {
      if (r > 1.04) discard;
      float stamp = 1.0 - pow(1.0 - min(1.0, age * 7.0), 3.0);
      vec2 q = p / max(stamp, 0.05);
      float nut = fill(abs(hexagon(q, 0.5)) - 0.05) + fill(abs(length(q) - 0.26) - 0.03);
      float tooth = step(0.25, fract(uAng * 12.0)) * step(fract(uAng * 12.0), 0.75);
      float ring = fill(abs(length(q) - 0.88) - 0.05) * tooth + fill(abs(length(q) - 0.8) - 0.02);
      seam = max(nut, ring * 0.9);
      ink = seam * 0.5;
      float tw = 0.6 + 0.4 * sin(uTime * 9.0);
      spark = (glint(p - vec2(0.42, 0.5), 0.22) + glint(p - vec2(-0.55, 0.2), 0.16) * tw + glint(p - vec2(0.1, -0.62), 0.18)) * step(0.15, age) * (1.0 - age);
      spark += nut * (1.0 - smoothstep(0.0, 0.25, age));
    } else if (mode == 5) {
      if (r > 1.06) discard;
      float apart = 1.0 - pow(1.0 - min(1.0, age * 2.2), 2.0);
      float id = floor(uAng * 10.0);
      float drift = 0.62 + apart * (0.1 + 0.28 * hash1(id + seed));
      float piece = step(0.12, fract(uAng * 10.0)) * step(fract(uAng * 10.0), 0.78 - 0.3 * hash1(id + seed + 5.0));
      float body = fill(abs(r - drift) - 0.07) * piece;
      float lying = smoothstep(0.34, 0.5, r);
      seam = cracks(uAng, r, 11.0, seed, 0.022 * thin) * lying * 0.8;
      ink = max(body, seam) * lying;
      edge = fill(abs(r - drift - 0.07) - 0.012) * piece * lying * 0.7;
      spark = body * lying * (1.0 - smoothstep(0.0, 0.2, age)) * 0.5;
    } else {
      if (r > 1.14) discard;
      float close = mix(1.22, 1.0, min(1.0, age * 1.25));
      float march = uAng * 14.0 - uTime * 1.2;
      float tooth = saw(march);
      float inner = close - 0.13 * tooth;
      edge = step(inner, r) * step(r, close) * (0.5 + 0.5 * step(0.35, tooth)) + fill(abs(r - close) - 0.012);
      fade = min(1.0, age * 6.0) * min(1.0, (1.0 - age) * 8.0);
    }

    vec3 hotSeam = mix(vec3(1.0, 0.66, 0.26) * 1.5, uAccent * 0.6, cool);
    vec3 col = vec3(0.0);
    float alpha = 0.0;
    // Ink first (it darkens the road), then the seam's glow in it, then the team's edge, then sparks.
    alpha = max(alpha, max(ink * 0.78, clamp(seam, 0.0, 1.0) * 0.7));
    col = mix(col, hotSeam * hdr, clamp(seam * (1.0 - 0.85 * cool), 0.0, 1.0));
    col = mix(col, uTeam * 1.4 * hdr, clamp(edge, 0.0, 1.0));
    alpha = max(alpha, clamp(edge, 0.0, 1.0) * 0.9);
    col += vec3(1.0, 0.92, 0.74) * spark * 1.6 * hdr;
    alpha = max(alpha, clamp(spark, 0.0, 1.0) * 0.6);
    alpha *= fade;
    if (alpha < 0.01) discard;

    // Inside a team ring and under a body the mark stands back, so the ring reads.
    float open = mix(0.12, 1.0, figureWindow());
    gl_FragColor = vec4(col * alpha * open, alpha * open);
    #include <colorspace_fragment>
  }
`;
