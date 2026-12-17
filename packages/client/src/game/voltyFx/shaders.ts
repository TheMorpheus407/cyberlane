// VOLTY's three drawn surfaces (`docs/characters/volty.md`: one huge sphere, stubby limbs, one zigzag; his sponsor's
// black and white with a pale lime). Everything he does is sticker graphics: fat white shapes with a black ink edge, a
// jagged lightning line, round fizz bubbles, the lid of a can seen from above, and his bolt on a rounded tile.
// Premultiplied alpha like the rest of the effect layer, so the black edge is real ink and not a gap.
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
  const vec3 WHITE = vec3(1.0, 0.99, 0.96);
  const vec3 INK = vec3(0.012, 0.016, 0.03);

  float hash(float n) { return fract(sin(n * 127.1) * 43758.5453); }
  float hash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

  // A line of half width w around d = 0, never thinner than about a pixel and a half.
  float ln(float d, float w) {
    float aa = max(fwidth(d), 1e-4);
    float half_ = max(w, aa * 0.75);
    return 1.0 - smoothstep(half_, half_ + aa * 1.25, abs(d));
  }
  float fillOf(float d) {
    float aa = max(fwidth(d), 1e-4);
    return 1.0 - smoothstep(0.0, aa * 1.25, d);
  }
  float easeOut(float t) {
    float u = 1.0 - clamp(t, 0.0, 1.0);
    return 1.0 - u * u * u;
  }
  // Overshoots and settles: a sticker slapped on.
  float popIn(float t) {
    float u = clamp(t, 0.0, 1.0);
    return 1.0 + 0.28 * sin(u * 3.9) * (1.0 - u) - (1.0 - u) * (1.0 - u) * (1.0 - u);
  }
  // Keeps a team colour saturated under tone mapping.
  vec3 pureTeam(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    vec3 pure = max(c - vec3(mn * 0.9), vec3(0.0));
    float pm = max(pure.r, max(pure.g, pure.b));
    return pm > 1e-4 ? pure * (mx / pm) : c;
  }
  // A sawtooth zigzag of period 1 and amplitude 1 along x.
  float zig(float x) { return abs(fract(x) - 0.5) * 4.0 - 1.0; }

  float sdSegment(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    return length(pa - ba * clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0));
  }
  void polyEdge(vec2 p, vec2 a, vec2 b, inout float d, inout float s) {
    vec2 e = a - b;
    vec2 w = p - b;
    vec2 q = w - e * clamp(dot(w, e) / dot(e, e), 0.0, 1.0);
    d = min(d, dot(q, q));
    bvec3 c = bvec3(p.y >= b.y, p.y < a.y, e.x * w.y > e.y * w.x);
    if (all(c) || all(not(c))) s = -s;
  }
  // His crest: the lightning bolt, about 2 tall and 1.3 wide round the origin. Negative inside.
  float sdBolt(vec2 p) {
    vec2 v0 = vec2(0.30, 1.00);
    vec2 v1 = vec2(-0.62, -0.08);
    vec2 v2 = vec2(-0.06, -0.08);
    vec2 v3 = vec2(-0.34, -1.00);
    vec2 v4 = vec2(0.64, 0.14);
    vec2 v5 = vec2(0.08, 0.14);
    float d = dot(p - v0, p - v0);
    float s = 1.0;
    polyEdge(p, v0, v5, d, s);
    polyEdge(p, v1, v0, d, s);
    polyEdge(p, v2, v1, d, s);
    polyEdge(p, v3, v2, d, s);
    polyEdge(p, v4, v3, d, s);
    polyEdge(p, v5, v4, d, s);
    return s * sqrt(d);
  }
  // A drinks can from the side: body 1 wide, about 1.7 tall, with a narrower neck. Negative inside.
  float sdCan(vec2 p) {
    vec2 q = abs(p) - vec2(0.5 - 0.14, 0.72 - 0.14);
    float body = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.14;
    vec2 n = abs(p - vec2(0.0, 0.80)) - vec2(0.34, 0.10);
    float neck = length(max(n, 0.0)) + min(max(n.x, n.y), 0.0) - 0.03;
    return min(body, neck);
  }

  // The rounded tile of his chest emblem, 1.6 across. Negative inside.
  float sdTile(vec2 p) {
    vec2 q = abs(p) - vec2(0.8 - 0.3);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.3;
  }

  // white: sticker fill, team: team-coloured line, accent: his pale lime, ink: the black edge, wash: soft glow.
  void compose(float white, float team, float accent, float ink, float wash, float window) {
    float hdr = uParam.z;
    float fade = smoothstep(1.0, 0.72, clamp(uParam.x, 0.0, 1.0));
    float lit = clamp(max(white, max(team, accent)), 0.0, 1.0);
    vec3 col = pureTeam(uTeam) * 1.25;
    col = mix(col, uAccent * 1.3, clamp(accent / max(lit, 1e-3), 0.0, 1.0));
    col = mix(col, WHITE * 1.85, clamp(white / max(lit, 1e-3), 0.0, 1.0));
    float seen = mix(0.24, 1.0, window);
    float a = lit * fade * seen;
    float edge = clamp(ink, 0.0, 1.0) * (1.0 - lit) * fade * seen;
    float w = wash * fade * window;
    if (a + edge + w < 0.004) discard;
    gl_FragColor = vec4(col * hdr * a + INK * edge + pureTeam(uTeam) * 0.6 * w, min(1.0, a + edge * 0.9 + w * 0.55));
    #include <colorspace_fragment>
  }
`;

/** Values of `p1` for `volty:sheets`. */
export const SHEET = {
  /** A can's lid from above. `ex1` radius in metres; flag 0 draws itself in (telegraph), 1 pops open (impact). */
  lid: 0,
  /** Cone of fizz: `ex0` half angle, `ex1` reach in metres; flag 0 outline, 1 the spray. */
  fan: 1,
  /** The bolt on its rounded tile: `ex0` 0 full (kill), 1 drained (death), 2 refilled (re-entry), 3 charging with `ex2` level 0..1. */
  emblem: 2,
  /** Track along +Z: `ex1` half length, `ex2` half width, metres; flag 0 guide, 1 scorch after the bolt. */
  lane: 3,
  /** Ground shock: a zigzag ring running out to `ex1` metres. */
  shock: 4,
} as const;

/** Ground sheet on the unit quad in XZ ([-1, 1]²); `p` = (right, forward). */
export const VOLTY_SHEET_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float flag = uParam.w;
    float m = 1.0 / max(uExtra.y, 0.2);
    float lw = 0.035 * m;
    float r = length(p);
    float ang = atan(p.x, p.y);
    float white = 0.0;
    float team = 0.0;
    float accent = 0.0;
    float ink = 0.0;
    float wash = 0.0;

    if (mode == 0) {
      if (flag < 0.5) {
        // The lid draws itself in: rim, step, and the pull-tab turning toward the middle.
        float drawn = step(fract(ang / TAU + 0.5), easeOut(age * 1.6));
        team = ln(r - 0.94, lw * 1.4) * drawn;
        accent = ln(r - 0.80, lw * 0.7) * drawn * 0.8;
        float turn = uTime * 1.6;
        vec2 q = vec2(p.x * cos(turn) - p.y * sin(turn), p.x * sin(turn) + p.y * cos(turn));
        float tab = max(ln(length(vec2(q.x, (q.y - 0.36) * 0.7)) - 0.17, lw), ln(sdSegment(q, vec2(0.0, 0.0), vec2(0.0, 0.22)), lw * 1.2));
        white = tab * smoothstep(0.15, 0.5, age);
        wash = (1.0 - smoothstep(0.0, 0.94, r)) * 0.10 * age;
      } else {
        // It pops: the rim jumps out as a zigzag, the opening flashes white, cracks run from the middle.
        float out_ = easeOut(age * 1.8);
        float rim = r - (0.55 + 0.42 * out_) - 0.05 * zig(ang / TAU * 14.0) * (1.0 - age);
        team = ln(rim, lw * (2.2 - 1.4 * age));
        ink = ln(rim, lw * 4.0) * (1.0 - age);
        white = fillOf(r - 0.42 * (1.0 - age * 2.2)) * step(age, 0.45);
        float crack = abs(fract(ang / TAU * 7.0) - 0.5) / 7.0 * TAU * r - 0.03 * m * zig(r * 5.0 + hash(floor(ang / TAU * 7.0)) * 3.0);
        accent = ln(crack, lw * 0.7) * step(r, 0.9 * out_) * step(0.18, r) * (1.0 - age);
        wash = (1.0 - smoothstep(0.0, 1.0, r)) * 0.35 * (1.0 - age);
      }
    } else if (mode == 1) {
      float half_ = uExtra.x;
      float inside = step(abs(ang), half_) * step(r, 1.0);
      float side = (abs(ang) - half_) * r;
      if (flag < 0.5) {
        float grown = easeOut(age * 1.5);
        team = max(ln(side, lw) * step(r, grown), ln(r - grown, lw * 1.2) * step(abs(ang), half_));
        accent = ln(r - grown * 0.5, lw * 0.6) * inside * 0.7;
        wash = inside * 0.07 * step(r, grown);
      } else {
        // The spray: streaks that race outward, a jagged front, bubbles left behind.
        float front = easeOut(age * 2.2);
        float lane_ = floor((ang + half_) / (2.0 * half_) * 9.0);
        float streak = step(0.35, hash(lane_ + floor(uTime * 14.0) * 0.37)) * (0.5 + 0.5 * sin(r * 26.0 - uTime * 30.0 + lane_));
        float body = inside * step(r, front) * smoothstep(front - 0.7, front, r);
        white = body * streak * (1.0 - age) * 0.9;
        float edge = r - front - 0.04 * zig(ang / (2.0 * half_) * 6.0);
        team = ln(edge, lw * 2.0) * step(abs(ang), half_) + ln(side, lw) * step(r, front) * (1.0 - age);
        ink = ln(edge, lw * 4.0) * step(abs(ang), half_) * (1.0 - age);
        vec2 cell = floor(p * 7.0);
        vec2 f = fract(p * 7.0) - 0.5;
        float bub = ln(length(f) - 0.22 - 0.12 * hash2(cell), lw * 4.0) * step(0.55, hash2(cell + 3.1));
        accent = bub * inside * step(r, front) * (1.0 - age);
        wash = inside * step(r, front) * 0.22 * (1.0 - age);
      }
    } else if (mode == 2) {
      // The emblem, printed on the road: the tile's outline, the bolt, and how full it is.
      float kind = uExtra.x;
      // The charging emblem is re-drawn every frame at age 0: it stands at full size instead of popping in.
      float s = kind > 2.5 ? 1.0 : popIn(age * 4.0);
      vec2 q = p / (0.62 * s);
      float can = sdTile(q);
      float bolt = sdBolt((q - vec2(0.0, -0.06)) / 0.52) * 0.52;
      float level = kind > 2.5 ? uExtra.z : kind > 0.5 && kind < 1.5 ? 1.0 - easeOut(age * 1.4) : 1.0;
      float filled = step(q.y, -0.8 + 1.6 * level);
      team = ln(can, lw * 1.8 / 0.62);
      ink = ln(can, lw * 4.6 / 0.62);
      accent = fillOf(can + 0.07) * filled * (0.35 + 0.1 * sin(q.y * 30.0 - uTime * 6.0));
      white = fillOf(bolt) * (kind > 0.5 && kind < 1.5 ? level : 1.0);
      ink = max(ink, ln(bolt, lw * 3.0 / 0.62));
      float ring = r - 0.95;
      team = max(team, ln(ring, lw) * (kind > 2.5 ? step(fract(ang / TAU + 0.5), uExtra.z) : 1.0));
      wash = (1.0 - smoothstep(0.2, 1.0, r)) * 0.14;
    } else if (mode == 3) {
      float halfLen = max(uExtra.y, 0.2);
      float halfWid = uExtra.z;
      float x = p.x * halfWid;
      float z = (p.y + 1.0) * halfLen;
      float w = 0.03;
      if (flag < 0.5) {
        float grown = easeOut(age * 1.4) * 2.0 * halfLen;
        team = ln(abs(x) - halfWid + w, w * 0.6) * step(z, grown);
        float chev = abs(fract((z - abs(x) * 1.2) * 0.9 - uTime * 2.6) - 0.5);
        accent = ln(chev - 0.5 + 0.06, 0.05) * step(abs(x), halfWid * 0.8) * step(z, grown) * 0.8;
        wash = step(abs(x), halfWid) * step(z, grown) * 0.06;
      } else {
        float zz = x - 0.12 * zig(z * 1.1 + 0.3);
        accent = ln(zz, w * 1.4) * (1.0 - age);
        team = ln(abs(x) - halfWid + w, w * 0.5) * (1.0 - age) * 0.6;
        wash = step(abs(x), halfWid) * 0.22 * (1.0 - age) * (1.0 - age);
      }
    } else {
      float out_ = easeOut(age * 1.5);
      float ring = r - (0.2 + 0.78 * out_) - 0.045 * zig(ang / TAU * 18.0);
      team = ln(ring, lw * (2.4 - 1.6 * age));
      ink = ln(ring, lw * 4.4) * (1.0 - age);
      accent = ln(r - (0.1 + 0.6 * out_), lw * 0.8) * (1.0 - age);
      wash = (1.0 - smoothstep(0.0, 0.2 + 0.78 * out_, r)) * 0.16 * (1.0 - age);
    }

    vec2 win = fxWindows();
    float window = (1.0 - win.x * 0.85) * (1.0 - win.y);
    compose(white, team, accent, ink, wash, window);
  }
`;

/** Values of `p1` for `volty:bolts`. */
export const BOLT = {
  /** Lightning: a jagged white core in a team-coloured edge, re-drawn every few frames. Flag 1: it travels. */
  lightning: 0,
  /** Fizz: thin wavy jets with bubbles. */
  fizz: 1,
  /** Lock line: marching zigzag dashes. */
  lock: 2,
} as const;

/** A line on the unit quad: `vUv.x` across (0..1), `vUv.y` along (0..1). `uExtra` = (width, length) in metres. */
export const VOLTY_BOLT_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float width = max(uExtra.x, 0.05);
    float len = max(uExtra.y, 0.1);
    float x = (vUv.x - 0.5) * width;
    float z = vUv.y * len;
    float white = 0.0;
    float team = 0.0;
    float accent = 0.0;
    float ink = 0.0;
    float wash = 0.0;
    float ends = smoothstep(0.0, 0.12, vUv.y) * smoothstep(1.0, 0.9, vUv.y);

    if (mode == 0) {
      float seed = floor(uTime * 22.0);
      float seg = z * 2.4;
      float k = floor(seg);
      float a = (hash(k + seed * 1.7) - 0.5) * 2.0;
      float b = (hash(k + 1.0 + seed * 1.7) - 0.5) * 2.0;
      float path = mix(a, b, fract(seg)) * width * 0.30 * ends;
      float d = x - path;
      float core = width * 0.085 * (1.0 - 0.6 * age);
      float seen = uParam.w > 0.5 ? step(vUv.y, easeOut(age * 3.0)) * smoothstep(age * 1.3 - 0.5, age * 1.3, vUv.y) : 1.0;
      white = ln(d, core) * seen;
      team = ln(d, core * 2.6) * seen;
      ink = ln(d, core * 4.2) * seen * (1.0 - age);
      // A branch that forks off and dies.
      float fork = x - path - (fract(seg) * width * 0.34) * (hash(k + seed) > 0.6 ? sign(a) : 0.0);
      accent = ln(fork, core * 0.7) * step(0.6, hash(k + seed)) * seen * (1.0 - age);
      wash = exp(-abs(d) / (width * 0.35)) * 0.35 * seen * (1.0 - age);
    } else if (mode == 1) {
      float grown = step(vUv.y, easeOut(age * 2.4));
      for (int i = 0; i < 3; i++) {
        float fi = float(i);
        float wob = sin(z * (5.0 + fi * 1.7) - uTime * (16.0 + fi * 3.0) + fi * 2.1) * width * 0.16 * vUv.y;
        float d = x - (fi - 1.0) * width * 0.22 * vUv.y - wob;
        white = max(white, ln(d, width * 0.03) * (i == 1 ? 1.0 : 0.0));
        accent = max(accent, ln(d, width * 0.035) * (i == 1 ? 0.0 : 1.0));
      }
      vec2 cell = vec2(floor(x / width * 5.0), floor(z * 3.0 - uTime * 9.0));
      vec2 f = vec2(fract(x / width * 5.0), fract(z * 3.0 - uTime * 9.0)) - 0.5;
      team = ln(length(f) - 0.2, 0.09) * step(0.62, hash2(cell)) * vUv.y;
      white *= grown * (1.0 - age);
      accent *= grown * (1.0 - age);
      team *= grown * (1.0 - age);
      wash = exp(-abs(x) / (width * 0.4)) * 0.16 * grown * (1.0 - age);
    } else {
      float d = x - width * 0.22 * zig(z * 2.0 - uTime * 3.0);
      float dash = step(0.35, fract(z * 2.0 - uTime * 3.0));
      team = ln(d, width * 0.06) * dash * ends;
      accent = ln(d, width * 0.14) * (1.0 - dash) * ends * 0.5;
    }

    float window = 1.0 - fxWindows().x * 0.55;
    compose(white, team, accent, ink, wash, window);
  }
`;

/** Values of `p1` for `volty:marks`. */
export const MARK = {
  /** Comic burst: a zigzag star that jumps out and thins to a ring. */
  pop: 0,
  /** A handful of fizz bubbles rising and bursting. `ex0` seeds them. */
  bubbles: 1,
  /** His bolt as a sticker. Flag 1: held (no pop-in, re-drawn every frame). */
  bolt: 2,
  /** The pull-tab snapping off: a ring on a stem, tumbling. */
  tab: 3,
  /** A small can, upright (the one he lobs). */
  can: 4,
} as const;

/** An upright sign on the unit quad ([-1, 1]²), facing the camera. */
export const VOLTY_MARK_FRAG = /* glsl */ `
  ${HEAD}
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float age = clamp(uParam.x, 0.0, 1.0);
    int mode = int(uParam.y + 0.5);
    float r = length(p);
    float ang = atan(p.x, p.y);
    float white = 0.0;
    float team = 0.0;
    float accent = 0.0;
    float ink = 0.0;
    float wash = 0.0;

    if (mode == 0) {
      // Hollow from the start: a white zigzag band with ink on both sides, so the body it lands on stays visible.
      float out_ = easeOut(age * 2.2);
      float spikes = 0.16 * zig(ang / TAU * 9.0 + 0.25);
      float size = 0.34 + 0.50 * out_;
      float edge = r - size * (1.0 + spikes);
      float hole = r - size * (0.60 + 0.32 * smoothstep(0.0, 0.5, age)) * (1.0 + spikes * 0.6);
      white = fillOf(edge) * (1.0 - fillOf(hole));
      team = ln(edge, 0.035);
      ink = max(ln(edge, 0.085), ln(hole, 0.05));
      accent = ln(hole + 0.07, 0.02);
      wash = (1.0 - smoothstep(0.0, 0.9, r)) * 0.22 * (1.0 - age);
    } else if (mode == 1) {
      for (int i = 0; i < 9; i++) {
        float fi = float(i) + uExtra.x * 7.3;
        float born = hash(fi) * 0.45;
        float t = clamp((age - born) / (1.0 - born), 0.0, 1.0);
        vec2 c = vec2((hash(fi + 1.3) - 0.5) * 1.5 + 0.08 * sin(t * 9.0 + fi), -0.85 + 1.6 * t * (0.6 + 0.4 * hash(fi + 2.9)));
        float size = (0.07 + 0.11 * hash(fi + 4.1)) * (0.6 + 0.6 * t);
        float alive = step(0.001, t) * step(t, 0.92);
        float d = length(p - c) - size;
        team = max(team, ln(d, 0.022) * alive);
        white = max(white, fillOf(length(p - c - vec2(-0.35, 0.35) * size) - size * 0.22) * alive);
        // The burst: a ring of short ticks where the bubble was.
        float burst = ln(d - size * 0.5, 0.02) * step(0.92, t) * step(abs(fract(atan(p.x - c.x, p.y - c.y) / TAU * 6.0) - 0.5), 0.2);
        accent = max(accent, burst);
      }
    } else if (mode == 2) {
      float s = uParam.w > 0.5 ? 1.0 : popIn(age * 3.2);
      float bolt = sdBolt(p / (0.82 * s)) * 0.82;
      white = fillOf(bolt);
      team = ln(bolt - 0.05, 0.035);
      ink = ln(bolt - 0.02, 0.1);
      wash = (1.0 - smoothstep(0.0, 1.0, r)) * 0.18;
    } else if (mode == 3) {
      float turn = age * 9.0;
      vec2 q = vec2(p.x * cos(turn) - p.y * sin(turn), p.x * sin(turn) + p.y * cos(turn));
      float ring = length(vec2(q.x, (q.y - 0.3) * 0.75)) - 0.34;
      float stem = sdSegment(q, vec2(0.0, -0.12), vec2(0.0, -0.62)) - 0.12;
      white = max(ln(ring, 0.06), fillOf(stem));
      ink = max(ln(ring, 0.13), ln(stem, 0.07));
      team = ln(stem, 0.03);
    } else {
      float can = sdCan(p / 0.56) * 0.56;
      float bolt = sdBolt((p - vec2(0.0, -0.04)) / 0.3) * 0.3;
      accent = fillOf(can) * (1.0 - fillOf(bolt));
      white = max(fillOf(bolt), ln(abs(p.y + 0.02) - 0.34, 0.025) * fillOf(can));
      team = ln(can, 0.03);
      ink = ln(can, 0.08);
    }

    compose(white, team, accent, ink, wash, 1.0);
  }
`;
