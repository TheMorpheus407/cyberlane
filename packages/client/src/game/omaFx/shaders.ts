// OMA's three drawn surfaces (`docs/characters/oma.md`: a chief structural engineer whose cane "draws every shape
// like a blueprint tool"). Everything is thin, exact line work of constant weight in metres: ruler ticks, compass
// arcs, dimension lines, the small rounds of a knitted row, and her emblem, the ball of wool with two needles.
// Premultiplied alpha like the rest of the effect layer; lines thin out over bodies and team rings.
// Per mesh: `uParam` = (age 0..1, mode, intensity, flag), `uExtra` = mode parameters (documented per mode).
import { FIGURE_WINDOW_FRAG } from "../sudoFx/figureWindow.ts";

const HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vUv;
  ${FIGURE_WINDOW_FRAG}

  const float TAU = 6.2831853;
  const vec3 CREAM = vec3(1.0, 0.93, 0.80);

  // A line of half width w around d = 0, never thinner than about a pixel and a half.
  float ln(float d, float w) {
    float aa = max(fwidth(d), 1e-4);
    float half_ = max(w, aa * 0.75);
    return 1.0 - smoothstep(half_, half_ + aa * 1.25, abs(d));
  }
  float halo = 0.0;
  // The same line, and it adds to the halo that is drawn around the main lines of a shape.
  float lnG(float d, float w) {
    halo = max(halo, exp(-pow(d / (w * 2.6), 2.0)));
    return ln(d, w);
  }
  float fillOf(float d) {
    float aa = max(fwidth(d), 1e-4);
    return 1.0 - smoothstep(0.0, aa * 1.25, d);
  }
  float easeOut(float t) {
    float u = 1.0 - clamp(t, 0.0, 1.0);
    return 1.0 - u * u * u;
  }
  // Keeps a team colour saturated under tone mapping.
  vec3 pureTeam(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    vec3 pure = max(c - vec3(mn * 0.9), vec3(0.0));
    float pm = max(pure.r, max(pure.g, pure.b));
    return pm > 1e-4 ? pure * (mx / pm) : c;
  }
  // Squared paper: lines every half metre, 1 on a line.
  float grid(vec2 p, float m, float lw) {
    vec2 cell = (0.5 - abs(fract(p / (0.5 * m)) - 0.5)) * 0.5 * m;
    return ln(min(cell.x, cell.y), lw * 0.35);
  }
  // Distance along the arc to the nearest of n evenly spaced rays.
  float rayDist(float ang, float r, float n) {
    return abs(fract(ang / TAU * n) - 0.5) / n * TAU * r;
  }
  // Her emblem; the ball has radius 0.5 in q.
  float woolBall(vec2 q, float w) {
    float rq = length(q);
    float inside = step(rq, 0.5);
    float ball = ln(rq - 0.5, w * 1.3);
    float t1 = ln(q.y - 0.2 + 0.5 * q.x * q.x, w) * inside;
    float t2 = ln(q.y + 0.1 + 0.4 * q.x * q.x - 0.12 * q.x, w) * inside;
    float t3 = ln(q.x - 0.08 - 0.6 * q.y * q.y, w) * inside;
    float outside = step(0.5, rq) * step(rq, 0.98);
    float n1 = ln((q.x - q.y) * 0.7071, w * 1.2) * outside;
    float n2 = ln((q.x + q.y) * 0.7071, w * 1.2) * outside;
    float caps = max(fillOf(length(q - vec2(0.7, 0.7)) - 0.08), fillOf(length(q - vec2(-0.7, 0.7)) - 0.08));
    return max(max(ball, max(t1, max(t2, t3))), max(max(n1, n2), caps));
  }
  // The small rounds of one knitted row on the circle of radius rr: n stitches.
  float knitRow(float ang, float r, float rr, float n, float w) {
    float along = (fract(ang / TAU * n) - 0.5) / n * TAU * rr;
    return ln(length(vec2(along, r - rr)) - 0.36 * TAU * rr / n, w);
  }

  void compose(float line, float accent, float hot, float wash, float window) {
    float hdr = uParam.z;
    float fade = 1.0 - smoothstep(0.7, 1.0, clamp(uParam.x, 0.0, 1.0));
    vec3 team = pureTeam(uTeam);
    float ink = clamp(max(line, max(accent, hot)), 0.0, 1.0);
    vec3 col = team * 1.45;
    col = mix(col, uAccent * 1.7, clamp(accent / max(ink, 1e-3), 0.0, 1.0));
    col = mix(col, CREAM * 2.5, clamp(hot / max(ink, 1e-3), 0.0, 1.0));
    float seen = mix(0.25, 1.0, window);
    float a = ink * fade * seen;
    float g = halo * 0.3 * fade * seen * (1.0 - ink);
    float w = wash * fade * window;
    if (a + g + w < 0.004) discard;
    vec3 glow = mix(team, uAccent, 0.5) * 1.3;
    gl_FragColor = vec4((col * a + glow * g) * hdr + uAccent * 0.9 * w, min(1.0, a + g * 0.35 + w * 0.45));
    #include <colorspace_fragment>
  }
`;

/** Values of `p1` for `oma:sheets`. */
export const SHEET = {
  /** Circle area: `ex0` unused, `ex1` radius in metres, flag 1 adds the stamp's shock ring. */
  stamp: 0,
  /** Cone: `ex0` half angle, `ex1` reach in metres, flag is the sweep direction (+1 / -1). */
  compass: 1,
  /** Self cast: `ex1` radius in metres, flag 1 for the ultimate. */
  plan: 2,
  /** Dash track along +Z: `ex1` half length, `ex2` half width, metres. */
  tape: 3,
  /** Uplink: `ex0` progress 0..1, `ex1` radius, `ex2` anticipation 0..1. */
  countdown: 4,
  /** Emblem seal: `ex0` 0 approved (kill), 1 struck out (death), 2 issued (re-entry); `ex1` radius. */
  seal: 5,
  /** Ring under a marked target: `ex1` radius. */
  mark: 6,
} as const;

/** Ground sheet on the unit quad in XZ ([-1, 1]²); `p` = (right, forward). */
export const OMA_SHEET_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float flag = uParam.w;
    float m = 1.0 / max(uExtra.y, 0.2);
    float lw = 0.042 * m;
    float r = length(p);
    float ang = atan(p.x, p.y);
    float line = 0.0;
    float accent = 0.0;
    float hot = 0.0;
    float wash = 0.0;

    if (mode == 0) {
      if (r > 1.03) discard;
      float pen = step(fract(ang / TAU + 0.5), smoothstep(0.0, 0.2, age) * 1.02);
      line = lnG(r - 0.975, lw * 1.3) * pen;
      halo *= pen;
      accent = ln(r - 0.9, lw * 0.6) * pen;
      float ticks = ln(rayDist(ang, r, 72.0), lw * 0.5) * step(0.93, r) * step(r, 0.975);
      ticks = max(ticks, ln(rayDist(ang, r, 24.0), lw * 0.7) * step(0.86, r) * step(r, 0.975));
      accent = max(accent, ticks * pen);
      float crossMark = max(ln(p.x, lw * 0.6) * step(abs(p.y), 0.16), ln(p.y, lw * 0.6) * step(abs(p.x), 0.16));
      accent = max(accent, max(crossMark, ln(r - 0.07, lw * 0.6)));
      wash = (0.1 + grid(p, m, lw) * 0.55) * step(r, 0.9) * pen * (1.0 - age * 0.5);
      if (flag > 0.5) {
        float shock = exp(-pow((r - mix(0.12, 0.97, easeOut(age * 4.0))) * 15.0, 2.0)) * (1.0 - smoothstep(0.0, 0.4, age));
        hot = shock * 0.8;
        hot = max(hot, ln(r - 0.975, lw * 1.6) * (1.0 - smoothstep(0.0, 0.22, age)));
      }
    } else if (mode == 1) {
      float half_ = max(0.2, uExtra.x);
      float ca = abs(ang);
      if (r > 1.03 || ca > half_ + 0.1) discard;
      float inS = fillOf((ca - half_) * max(r, 0.05)) * fillOf(r - 0.985);
      float arm = ang * (flag < 0.0 ? -1.0 : 1.0);
      float sweep = mix(-half_ - 0.02, half_ + 0.02, smoothstep(0.0, 0.26, age));
      float drawn = step(arm, sweep);
      line = lnG(r - 0.97, lw * 1.3) * inS * drawn;
      halo *= inS * drawn;
      line = max(line, ln((ca - half_) * r, lw) * step(0.05, r) * fillOf(r - 0.985));
      float ticks = ln(rayDist(ang, r, 72.0), lw * 0.5) * step(0.925, r) * step(r, 0.97);
      ticks = max(ticks, ln(rayDist(ang, r, 24.0), lw * 0.7) * step(0.86, r) * step(r, 0.97));
      accent = ticks * inS * drawn;
      accent = max(accent, ln(r - 0.52, lw * 0.5) * inS * drawn * step(0.5, fract(ang * 9.0)));
      accent = max(accent, ln(r - 0.17, lw * 0.6) * inS);
      hot = ln((arm - sweep) * r, lw * 0.8) * fillOf(r - 0.985) * step(0.03, r) * (1.0 - smoothstep(0.26, 0.42, age));
      hot = max(hot, fillOf(r - 0.035));
      wash = inS * drawn * (0.1 + grid(p, m, lw) * 0.55) * (1.0 - age * 0.5);
    } else if (mode == 2) {
      float grow = mix(0.25, 1.0, easeOut(age * 2.6));
      vec2 q = p / grow;
      float rq = length(q);
      if (rq > 1.03) discard;
      float turn = ang + uTime * 0.25;
      line = lnG(rq - 0.975, lw * 1.4);
      accent = ln(rq - 0.80, lw * 0.6);
      accent = max(accent, ln(rq - 0.42, lw * 0.8));
      float rays = ln(rayDist(ang, rq, 12.0), lw * 0.6) * step(0.42, rq) * step(rq, 0.80);
      accent = max(accent, rays * 0.7);
      accent = max(accent, knitRow(turn, rq, 0.885, 60.0, lw * 0.5));
      if (flag > 0.5) {
        accent = max(accent, knitRow(-turn, rq, 0.35, 30.0, lw * 0.5) * 0.8);
        float third = mod(ang + uTime * 0.12 + TAU, TAU / 3.0) - TAU / 6.0;
        vec2 e = vec2(sin(third), cos(third)) * rq - vec2(0.0, 0.61);
        hot = max(hot, woolBall(e / 0.2, lw * 3.2));
        line = max(line, ln(rayDist(ang + TAU / 48.0, rq, 24.0), lw * 0.9) * step(0.80, rq) * step(rq, 0.975));
      }
      float pulse = exp(-pow((rq - 0.975) * 14.0, 2.0)) * (1.0 - smoothstep(0.0, 0.5, age));
      hot = max(hot, pulse * 0.7);
      wash = step(rq, 0.975) * (0.05 + grid(q, m, lw) * 0.32 * step(0.42, rq)) * (1.0 - age * 0.6);
    } else if (mode == 3) {
      float mAlong = 1.0 / max(uExtra.y, 0.2);
      float mAcross = 1.0 / max(uExtra.z, 0.1);
      float along = (p.y + 1.0) * 0.5;
      float shown = step(along, age * 3.2) * smoothstep(1.0, 0.94, along);
      float ax = abs(p.x);
      line = lnG(ax - 0.82, 0.045 * mAcross) * shown;
      halo *= shown;
      float s = (p.y + 1.0) * uExtra.y;
      float tick = ln((fract(s / 0.5) - 0.5) * 0.5 * mAlong, 0.03 * mAlong) * step(0.58, ax) * step(ax, 0.82);
      tick = max(tick, ln((fract(s) - 0.5) * mAlong, 0.04 * mAlong) * step(0.34, ax) * step(ax, 0.82));
      accent = tick * shown;
      accent = max(accent, ln(p.x, 0.035 * mAcross) * step(0.5, fract(s / 0.4)) * shown);
      float head_ = ln(along - age * 3.2, 0.02) * step(ax, 0.82);
      hot = head_ * step(age * 3.2, 1.0);
      wash = step(ax, 0.82) * shown * 0.1;
    } else if (mode == 4) {
      if (r > 1.03) discard;
      float prog = clamp(uExtra.x, 0.0, 1.0);
      float lit = step(fract(ang / TAU + 0.5), prog);
      line = lnG(r - 0.95, lw * (1.0 + 0.6 * lit));
      float ticks = ln(rayDist(ang, r, 60.0), lw * 0.5) * step(0.86, r) * step(r, 0.95);
      accent = ticks * mix(0.35, 1.0, lit);
      accent = max(accent, ln(r - 0.62, lw * 0.6));
      hot = knitRow(ang - uTime * (0.4 + 1.6 * uExtra.z), r, 0.74, 36.0, lw * 0.55) * mix(0.45, 1.0, lit);
      hot = max(hot, ln(r - 0.95, lw * 2.0) * lit * uExtra.z);
      wash = step(r, 0.95) * (0.05 + grid(p, m, lw) * 0.25) * (0.4 + 0.6 * prog);
    } else if (mode == 5) {
      float pop = mix(1.5, 1.0, easeOut(age * 5.0));
      vec2 q = p * pop;
      float rq = length(q);
      if (rq > 1.05) discard;
      int kind = int(uExtra.x + 0.5);
      float broken = kind == 1 ? step(0.18, fract(atan(q.x, q.y) / TAU * 9.0 + age * 0.4)) : 1.0;
      line = max(lnG(rq - 0.96, lw * 1.4), ln(rq - 0.86, lw * 0.7)) * broken;
      halo *= broken;
      // The emblem lies under her feet on re-entry only: a fallen body gets nothing bright under it.
      hot = kind == 2 ? woolBall(vec2(q.x, -q.y) / 0.62, lw * 1.1) : 0.0;
      accent = knitRow(atan(q.x, q.y) + uTime * 0.2, rq, 0.91, 40.0, lw * 0.5) * broken;
      if (kind == 0) {
        float d1 = max(abs((q.x + q.y) * 0.7071 + 0.02) - 0.02, abs((q.x - q.y) * 0.7071 + 0.55) - 0.12);
        float d2 = max(abs((q.x - q.y) * 0.7071 + 0.43) - 0.02, abs((q.x + q.y) * 0.7071 - 0.2) - 0.24);
        line = max(line, fillOf(min(d1, d2)) * step(0.5, rq));
      } else if (kind == 1) {
        line = max(line, ln((q.x + q.y) * 0.7071, lw * 2.0) * step(0.5, rq) * step(rq, 1.0));
      } else {
        float pen = step(fract(atan(q.x, q.y) / TAU + 0.5), smoothstep(0.0, 0.3, age));
        line *= pen;
      }
      wash = step(rq, 0.86) * (kind == 1 ? 0.03 : 0.08);
    } else {
      float pop = mix(1.45, 1.0, easeOut(age * 4.0));
      vec2 q = p * pop;
      float rq = length(q);
      if (rq > 1.05) discard;
      float qa = atan(q.x, q.y) + (1.0 - easeOut(age * 4.0)) * 1.2;
      line = lnG(rq - 0.9, lw * 1.3) * step(0.12, fract(qa / TAU * 4.0 + 0.06));
      accent = ln(rayDist(qa, rq, 4.0), lw * 0.9) * step(0.66, rq) * step(rq, 1.0);
      accent = max(accent, ln(rayDist(qa, rq, 36.0), lw * 0.5) * step(0.82, rq) * step(rq, 0.9));
      hot = ln(rq - 0.9, lw * 1.4) * (1.0 - smoothstep(0.0, 0.3, age));
    }
    compose(line, accent, hot, wash, figureWindow());
  }
`;

/** Values of `p1` for `oma:lines`. */
export const LINE = {
  /** The dotted drafting trace her thrust leaves; wipes in from the cane. */
  dotted: 0,
  /** A dimension line with end ticks, arrowheads and metre marks. */
  dimension: 1,
  /** The sight line of a level: two rails, a hot centre, ruler ticks running outward. */
  sight: 2,
  /** A plain rule with half-metre marks that does not change over its life (redrawn per frame behind a shot). */
  rule: 3,
} as const;

/** Flat strip along +Z (UV.x across, UV.y along); `uExtra` = (width, length) in metres. */
export const OMA_LINE_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float W = max(uExtra.x, 0.05);
    float L = max(uExtra.y, 0.1);
    float q = (vUv.x - 0.5) * W;
    float s = vUv.y * L;
    float line = 0.0;
    float accent = 0.0;
    float hot = 0.0;

    if (mode == 0) {
      float shown = step(vUv.y, age * 4.0);
      float cell = 0.42;
      float dot_ = fillOf(length(vec2((fract(s / cell) - 0.5) * cell, q)) - 0.1);
      accent = dot_ * shown;
      line = lnG(q, 0.02) * shown * 0.8;
      halo *= shown;
      hot = dot_ * shown * step(age * 4.0 - 0.14, vUv.y);
    } else if (mode == 1) {
      float grow = easeOut(age * 4.0);
      float c = abs(vUv.y - 0.5) * L;
      float halfL = 0.5 * L * grow;
      float inside = step(c, halfL);
      accent = lnG(q, 0.022) * inside;
      halo *= inside;
      accent = max(accent, ln(c - halfL, 0.035) * step(abs(q), W * 0.48));
      float arrow = fillOf(abs(q) - (halfL - c) * 0.3) * step(halfL - c, 0.36) * inside;
      accent = max(accent, arrow);
      line = ln((fract(s) - 0.5), 0.03) * step(abs(q), W * 0.3) * inside;
    } else if (mode == 3) {
      accent = lnG(q, 0.03);
      line = ln((fract(s / 0.5) - 0.5) * 0.5, 0.025) * step(abs(q), W * 0.4);
      hot = ln(q, 0.05) * smoothstep(0.75, 1.0, vUv.y);
    } else {
      float collapse = 1.0 - smoothstep(0.35, 1.0, age);
      float rail = W * 0.36 * collapse;
      float shown = step(vUv.y, age * 6.0);
      line = ln(abs(q) - rail, 0.028) * shown;
      float tick = ln((fract(s / 0.33 - uTime * 4.0) - 0.5) * 0.33, 0.028) * step(rail * 0.4, abs(q)) * step(abs(q), rail);
      accent = tick * shown;
      hot = lnG(q, 0.018 + 0.024 * collapse) * shown;
      halo *= shown;
      hot = max(hot, ln(vUv.y - age * 6.0, 0.02) * step(abs(q), rail) * step(age * 6.0, 1.0));
    }
    float ends = smoothstep(0.0, 0.02, vUv.y) * smoothstep(1.0, 0.98, vUv.y);
    compose(line * ends, accent * ends, hot * ends, 0.0, bodyWindow());
  }
`;

/** Values of `p1` for `oma:marks`. */
export const MARK = {
  /** Vernier caliper jaws closing on the point of contact. */
  caliper: 0,
  /** A survey crosshair that drops onto a marked target. */
  crosshair: 1,
  /** The ball of wool with two needles. */
  emblem: 2,
  /** A burst of ruler ticks leaving a point, like a dial. */
  dial: 3,
  /** The vial of a spirit level; its bubble settles in the middle. */
  level: 4,
} as const;

/**
 * Upright sign on the unit quad, tilted to the match camera; `p` = (right, up); `uExtra.y` is its half size in
 * metres, so every sign is drawn with the same line weight. With the flag set a sign is held
 * (redrawn per frame): the emblem skips its pop, the level's bubble sits at `uExtra.x` (0 swinging, 1 settled).
 */
export const OMA_MARK_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    vec2 p = vec2(vUv.x * 2.0 - 1.0, 1.0 - vUv.y * 2.0);
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float lw = 0.034 / max(uExtra.y, 0.2);
    float r = length(p);
    float ang = atan(p.x, p.y);
    float line = 0.0;
    float accent = 0.0;
    float hot = 0.0;

    if (mode == 0) {
      float gap = mix(0.86, 0.46, easeOut(age * 3.4));
      float ax = abs(p.x);
      float jaw = lnG(ax - gap, lw * 1.3) * step(-0.55, p.y) * step(p.y, 0.5);
      halo *= step(-0.6, p.y) * step(p.y, 0.55);
      float tip = ln(p.y + 0.55, lw * 1.3) * step(gap - 0.14, ax) * step(ax, gap);
      float beam = ln(p.y - 0.5, lw * 1.5) * step(ax, 0.9);
      accent = max(jaw, max(tip, beam));
      line = ln((fract(p.x * 6.0) - 0.5) / 6.0, lw * 0.5) * step(0.5, p.y) * step(p.y, 0.5 + 0.1 + 0.06 * step(0.5, fract(p.x * 3.0))) * step(ax, 0.9);
      float snap = 1.0 - smoothstep(0.0, 0.16, abs(age - 0.3));
      hot = max(jaw * snap, fillOf(r - 0.07 * snap) * snap);
    } else if (mode == 1) {
      float e = easeOut(age * 3.6);
      float c = cos((1.0 - e) * 0.9);
      float sn = sin((1.0 - e) * 0.9);
      vec2 q = vec2(p.x * c - p.y * sn, p.x * sn + p.y * c) * mix(1.7, 1.0, e);
      float rq = length(q);
      line = lnG(rq - 0.52, lw * 1.3);
      float crossMark = max(ln(q.x, lw) * step(0.2, abs(q.y)) * step(abs(q.y), 0.86), ln(q.y, lw) * step(0.2, abs(q.x)) * step(abs(q.x), 0.86));
      line = max(line, crossMark);
      vec2 corner = abs(q) - vec2(0.8);
      accent = max(ln(corner.x, lw) * step(-0.22, corner.y) * step(corner.y, 0.0), ln(corner.y, lw) * step(-0.22, corner.x) * step(corner.x, 0.0));
      hot = fillOf(rq - 0.06) + line * (1.0 - smoothstep(0.0, 0.3, age));
    } else if (mode == 2) {
      float e = uParam.w > 0.5 ? 1.0 : easeOut(age * 4.0);
      vec2 q = p * mix(1.5, 1.0, e) / 0.92;
      hot = woolBall(q, lw * 1.1);
      accent = lnG(length(q) - 1.02, lw) * step(0.1, fract(ang / TAU * 3.0));
    } else if (mode == 3) {
      float e = easeOut(age * 2.2);
      float r0 = mix(0.12, 0.72, e);
      float len = mix(0.3, 0.12, e);
      float longer = step(0.5, fract(ang / TAU * 8.0 + 0.25));
      float rays = ln(rayDist(ang, r, 16.0), lw * 0.9) * step(r0, r) * step(r, r0 + len * (0.6 + 0.6 * longer));
      line = rays * (1.0 - longer);
      accent = rays * longer;
      hot = fillOf(r - 0.16 * (1.0 - e)) + ln(r - r0, lw) * 0.6 * (1.0 - e);
    } else {
      float e = uParam.w > 0.5 ? clamp(uExtra.x, 0.0, 1.0) : easeOut(age * 2.0);
      float vial = length(max(abs(p) - vec2(0.62, 0.0), 0.0)) - 0.17;
      accent = lnG(vial, lw * 1.2);
      line = max(ln(abs(p.x) - 0.17, lw * 0.8) * step(abs(p.y), 0.17), ln(p.y, lw * 0.4) * step(0.85, abs(p.x)) * step(abs(p.x), 1.0));
      float bx = sin(uTime * 11.0) * 0.3 * (1.0 - e);
      hot = ln(length(p - vec2(bx, 0.0)) - 0.11, lw * 1.2) + fillOf(vial) * 0.12 * e;
    }
    compose(line, accent, hot, 0.0, bodyWindow());
  }
`;
