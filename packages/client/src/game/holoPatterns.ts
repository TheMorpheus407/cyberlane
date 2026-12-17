// GLSL of the Program holograms (holograms.ts): one instanced quad per item, the shape drawn as a signed distance
// field in the fragment shader. Shape gives the geometry, the fill pattern the damage type (kinetic = diagonal
// hatching, tech = honeycomb, override = interference blocks, none = sparse dots), the colour the team. Patterns
// live in world metres, so they keep their size on screen whatever the shape; outlines and ticks are measured in
// screen pixels, so they stay thin and crisp at every zoom.
//
// Per-instance data (five vec4, see holograms.ts):
//   iPos  x, y, dx, dy           origin of the local frame on the ground and its unit +u axis
//   iBox  u0, v0, u1, v1         the quad in local metres (shape, ticks and glow margin)
//   iDim  shape parameters       line: length, half width, head length | cone: range, sin, cos of the half angle
//                                circle, target, range, shield: radius | ring: inner, outer | bolt: length, half width
//   iCol  r, g, b, opacity       linear team colour
//   iMode kind + 8 * look, progress (-1 = none), flags (1 warn, 2 invalid), flash (1 -> 0)

import { WARNING_CIRCLE } from "./vfxWarningCircle.ts";

export const HOLO_VERTEX = /* glsl */ `
attribute vec4 iPos;
attribute vec4 iBox;
attribute vec4 iDim;
attribute vec4 iCol;
attribute vec4 iMode;
varying vec2 vLocal;
varying vec2 vWorld;
varying vec4 vDim;
varying vec4 vCol;
varying vec4 vMode;

void main() {
  vec2 local = mix(iBox.xy, iBox.zw, position.xy);
  vec2 dir = iPos.zw;
  vec2 side = vec2(-dir.y, dir.x);
  vec2 world = iPos.xy + dir * local.x + side * local.y;
  vLocal = local;
  vWorld = world;
  vDim = iDim;
  vCol = iCol;
  vMode = iMode;
  gl_Position = projectionMatrix * viewMatrix * modelMatrix * vec4(world.x, mod(iMode.x, 8.0) == 6.0 ? iDim.z : 0.0, world.y, 1.0);
}
`;

const SDF = /* glsl */ `
const float PI = 3.14159265;

float hash12(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float sdSegment(vec2 p, vec2 a, vec2 b) {
  vec2 pa = p - a;
  vec2 ba = b - a;
  float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
  return length(pa - ba * h);
}

// Hexagon with a flat top, apothem r (iq's formulation).
float sdHexagon(vec2 p, float r) {
  const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
  p = abs(p);
  p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
  p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
  return length(p) * sign(p.y);
}

// p rotated so that the nearest of n evenly spaced spokes lies on +x.
vec2 spoke(vec2 p, float n) {
  float st = 2.0 * PI / n;
  float a = floor(atan(p.y, p.x) / st + 0.5) * st;
  float c = cos(a);
  float s = sin(a);
  return vec2(c * p.x + s * p.y, -s * p.x + c * p.y);
}

// Coverage of a stroke of half width hw pixels around distance 0, and of the inside of a signed distance.
float stroke(float dist, float hw, float px) {
  return clamp(hw + 0.5 - abs(dist) / px, 0.0, 1.0);
}
float inside(float d, float px) {
  return clamp(0.5 - d / px, 0.0, 1.0);
}

// Premultiplied "over".
void over(inout vec4 acc, vec3 c, float a) {
  acc = vec4(c * a, a) + acc * (1.0 - a);
}
`;

const PATTERNS = /* glsl */ `
// Kinetic: diagonal hatching "///", one line every 0.36 m, drifting slowly.
float patKinetic(vec2 w, float px, float t) {
  const float s = 0.36;
  float c = (w.x + w.y) * 0.70710678 / s + t * 0.35;
  return stroke((fract(c + 0.5) - 0.5) * s, 0.75, px);
}

// Tech: honeycomb, 0.5 m across the flats; a few cells light up and change twice a second.
float patTech(vec2 w, float px, float t, out float lit) {
  const float cell = 0.5;
  const vec2 s = vec2(1.0, 1.7320508);
  vec2 p = w / cell;
  vec4 hc = floor(vec4(p, p - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
  vec4 h = vec4(p - hc.xy * s, p - (hc.zw + 0.5) * s);
  vec4 hx = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? vec4(h.xy, hc.xy) : vec4(h.zw, hc.zw + 0.5);
  vec2 a = abs(hx.xy);
  float edge = (0.5 - max(a.x, dot(a, vec2(0.5, 0.8660254)))) * cell;
  lit = step(0.93, hash12(hx.zw * 1.7 + floor(t * 2.0) * 0.37));
  return stroke(edge, 0.6, px);
}

// Override: clumps of horizontal interference blocks that jump on a coarse clock.
float patOverride(vec2 w, float t) {
  float tq = floor(t * 7.0);
  vec2 clump = floor(vec2(w.x / 1.3, w.y / 0.62));
  float area = step(0.5, hash12(clump + 11.0));
  float row = floor(w.y / 0.13);
  float jump = step(0.86, hash12(vec2(row, tq))) * (hash12(vec2(tq, row)) - 0.5) * 0.9;
  float x = w.x + jump + hash12(vec2(row, 5.0)) * 9.0;
  float segW = mix(0.22, 0.85, hash12(vec2(row, 1.7)));
  float seg = floor(x / segW);
  float h = hash12(vec2(seg, row));
  float on = step(0.56, h);
  on = abs(on - step(0.93, hash12(vec2(seg + tq * 3.0, row))));
  float spark = step(0.97, hash12(vec2(seg * 1.3, row + tq * 7.0)));
  return max(on * area * mix(0.55, 1.0, fract(h * 13.0)), spark * 0.8);
}

// None (shields, heals, buffs, movement): a sparse lattice of dots, 0.6 m apart.
float patNone(vec2 w, float px) {
  const float s = 0.6;
  vec2 g = w / s;
  g.x += mod(floor(g.y), 2.0) * 0.5;
  vec2 f = (fract(g) - 0.5) * s;
  return clamp(1.5 - length(f) / px, 0.0, 1.0);
}
`;

export const HOLO_FRAGMENT = /* glsl */ `
uniform float uTime;
varying vec2 vLocal;
varying vec2 vWorld;
varying vec4 vDim;
varying vec4 vCol;
varying vec4 vMode;
${SDF}
${PATTERNS}

void main() {
  // Metres per screen pixel, taken before any branch or discard.
  float px = max(0.5 * (length(dFdx(vWorld)) + length(dFdy(vWorld))), 1e-4);
  float t = uTime;
  float m = floor(vMode.x + 0.5);
  float look = floor(m / 8.0);
  int kind = int(m - look * 8.0);
  float prog = vMode.y;
  float flags = floor(vMode.z + 0.5);
  bool warn = mod(flags, 2.0) > 0.5;
  bool invalid = flags > 1.5;
  float flash = vMode.w;
  vec2 p = vLocal;

  ${WARNING_CIRCLE}

  float d = 1e3;      // area (fill), signed metres
  float dO = 1e3;     // outline stroke distance
  float dT = 1e3;     // tick marks
  float fillK = 1.0;  // fill strength
  float rimK = 1.0;   // inner edge glow strength
  float outW = 1.0;   // outline width factor
  float rim = 0.0;    // extra glow (range)
  float pg = 0.0;     // progress coordinate and its full length
  float PG = 1.0;
  vec4 bolt = vec4(0.0);

  if (kind == 0) {
    // line: body from the caster, tapering to a point over the last vDim.z metres
    float L = vDim.x;
    float w2 = vDim.y;
    float h = vDim.z;
    vec2 q = vec2(p.x, abs(p.y));
    vec2 n = normalize(vec2(w2, h));
    d = max(max(-q.x, q.y - w2), dot(q - vec2(L, 0.0), n));
    dO = abs(d);
    float mid = (L - h) * 0.5;
    dT = min(sdSegment(q, vec2(0.0, w2 + 0.1), vec2(0.0, w2 + 0.42)), sdSegment(q, vec2(L + 0.18, 0.0), vec2(L + 0.18, 0.3)));
    dT = min(dT, sdSegment(q, vec2(mid, w2 + 0.12), vec2(mid, w2 + 0.4)));
    pg = p.x;
    PG = L;
  } else if (kind == 1) {
    // cone: sector around +u
    float R = vDim.x;
    float sA = vDim.y;
    float cA = vDim.z;
    vec2 q = vec2(p.x, abs(p.y));
    float l = length(p);
    d = max(l - R, dot(q, vec2(-sA, cA)));
    dO = abs(d);
    dT = sdSegment(q, vec2(R + 0.12, 0.0), vec2(R + 0.42, 0.0));
    vec2 mid = vec2(cA, sA) * R * 0.5;
    vec2 nn = vec2(-sA, cA);
    dT = min(dT, sdSegment(q, mid + nn * 0.12, mid + nn * 0.4));
    if (cA > 0.0) dT = min(dT, sdSegment(q, vec2(-0.14, 0.0), vec2(-0.44, 0.0)));
    pg = l;
    PG = R;
  } else if (kind == 2) {
    // circle
    float r = vDim.x;
    float l = length(p);
    vec2 q = abs(p);
    d = l - r;
    dO = abs(d);
    dT = min(sdSegment(q, vec2(r + 0.12, 0.0), vec2(r + 0.42, 0.0)), sdSegment(q, vec2(0.0, r + 0.12), vec2(0.0, r + 0.42)));
    pg = l;
    PG = r;
  } else if (kind == 3) {
    // ring band around the caster
    float ri = vDim.x;
    float ro = vDim.y;
    float l = length(p);
    vec2 q = abs(p);
    d = max(l - ro, ri - l);
    dO = abs(d);
    dT = min(sdSegment(q, vec2(ro + 0.12, 0.0), vec2(ro + 0.42, 0.0)), sdSegment(q, vec2(0.0, ro + 0.12), vec2(0.0, ro + 0.42)));
    if (ri > 0.8) {
      dT = min(dT, min(sdSegment(q, vec2(ri - 0.12, 0.0), vec2(ri - 0.36, 0.0)), sdSegment(q, vec2(0.0, ri - 0.12), vec2(0.0, ri - 0.36))));
    }
    pg = l - ri;
    PG = ro - ri;
  } else if (kind == 4) {
    // target: corner brackets that close in while the progress runs, a faint pattern disc under the unit
    float r = vDim.x;
    float s0 = r + 0.32;
    float s = s0 * (1.0 + 0.8 * (1.0 - (prog >= 0.0 ? prog : 1.0))) + 0.035 * sin(t * 5.0);
    float k = max(0.18, s * 0.4);
    vec2 q = abs(p);
    dO = min(sdSegment(q, vec2(s, s), vec2(s - k, s)), sdSegment(q, vec2(s, s), vec2(s, s - k)));
    d = length(p) - (r + 0.14);
    fillK = 0.55;
    rimK = 0.0;
    outW = 1.45;
    prog = -1.0;
  } else if (kind == 5) {
    // range: thin circle, ticks every 30 degrees pointing inwards, a faint glow inside the edge
    float r = vDim.x;
    float l = length(p);
    dO = abs(l - r);
    if (dO < 0.9) {
      vec2 sp = spoke(p, 12.0);
      float k = floor(atan(p.y, p.x) / (PI / 6.0) + 0.5);
      bool major = mod(k, 3.0) < 0.5;
      dT = sdSegment(sp, vec2(r - 0.1, 0.0), vec2(r - (major ? 0.55 : 0.3), 0.0));
    }
    rim = (1.0 - smoothstep(0.0, 0.9, r - l)) * step(l, r) * 0.12;
    prog = -1.0;
  } else if (kind == 6) {
    float len = max(0.1, vDim.x);
    float travel = clamp(1.0 + p.x / len, 0.0, 1.0);
    float width = max(0.045, vDim.y * mix(0.12, 0.55, travel));
    vec2 q = vec2(max(0.0,p.x) / width, p.y / width);
    float radius2 = dot(q,q);
    float plume = exp(-2.2*radius2)*travel*travel;
    bolt = vec4(plume, exp(-7.0*radius2)*pow(travel,4.0), 0.22*exp(-radius2)*travel, 0.0);
    prog = -1.0;
  } else {
    // shield: slowly turning hexagon, bright towards its edge, ticks at the corners
    float r = vDim.x;
    float a = t * 0.35;
    float c = cos(a);
    float s = sin(a);
    vec2 pr = vec2(c * p.x + s * p.y, -s * p.x + c * p.y);
    d = sdHexagon(pr, r);
    dO = abs(d);
    vec2 sp = spoke(pr, 6.0);
    float rc = r * 1.1547;
    dT = sdSegment(sp, vec2(rc + 0.08, 0.0), vec2(rc + 0.3, 0.0));
    fillK = 0.45;
    rimK = 2.0;
    prog = -1.0;
  }

  // Nothing near: leave early (most of a large range quad).
  float near = min(min(d, dO), dT);
  if (kind != 6 && near > 0.9 && flash <= 0.0 && rim <= 0.0) discard;

  vec3 col = invalid ? vec3(0.3, 0.32, 0.36) : vCol.rgb;
  float pulse = warn ? 0.5 + 0.5 * sin(t * 15.7) : 0.0;
  vec3 hot = mix(col, vec3(1.0), (warn ? 0.3 + 0.35 * pulse : 0.22) + flash * 0.45);
  float opacity = vCol.a;
  // Lines keep full strength down to a preview's opacity, fills follow the opacity directly; both reach 0 at 0.
  float lineK = min(1.0, opacity * 1.5);
  vec4 acc = vec4(0.0);
  #ifdef FALLEN_RIM
    if (!warn || kind > 3) discard;
    float contour = stroke(dO, 1.9 * outW, px) * lineK;
    if (contour < 0.004) discard;
    gl_FragColor = vec4(hot, contour);
    #include <colorspace_fragment>
    return;
  #endif

  if (kind == 6) {
    over(acc, col, bolt.z);
    over(acc, col, bolt.x);
    over(acc, hot, bolt.y);
    acc *= lineK;
  } else {
    // Warning: a dark halo outside the outline lifts it off any ground, friendly zones included.
    if (warn) {
      float dh = d < 999.0 ? d : dO;
      over(acc, vec3(0.0), 0.5 * (1.0 - smoothstep(0.0, 0.45, dh)) * step(0.0, dh));
    }
    float pat = 0.0;
    float lit = 0.0;
    float base = 0.1;
    if (look < 0.5) pat = patKinetic(vWorld, px, t) * 0.5;
    else if (look < 1.5) pat = patTech(vWorld, px, t, lit) * 0.45;
    else if (look < 2.5) pat = patOverride(vWorld, t) * 0.5;
    else {
      pat = patNone(vWorld, px) * 0.55;
      base = 0.07;
    }
    if (invalid) pat *= 0.5;
    float inA = inside(d, px);
    // Telegraph: the inner shape grows to the outline; its bright front shows when the hit lands. The part not yet
    // reached keeps only a dimmed pattern so that the two read apart.
    float front = pg - PG * max(prog, 0.0);
    float progIn = prog >= 0.0 ? inside(max(d, front), px) : 1.0;
    if (prog >= 0.0) pat *= mix(0.45, 1.0, progIn);
    float edge = 1.0 - smoothstep(0.0, 0.55, -d);
    float fillA = (base + pat + lit * 0.14 + edge * 0.2 * rimK + flash * 0.25) * inA * fillK;
    if (warn) fillA *= 0.8 + 0.45 * pulse;
    over(acc, col, (fillA + rim) * opacity);

    if (prog >= 0.0) {
      over(acc, col, (warn ? 0.3 + 0.12 * pulse : 0.22) * progIn * opacity);
      over(acc, hot, 0.95 * stroke(front, 1.2, px) * inA * lineK);
    }
    if (warn) {
      // Edges marching inwards.
      float k = -d;
      float b = fract((k - t * 1.3) / 0.55);
      float bd = min(b, 1.0 - b) * 0.55;
      over(acc, hot, 0.55 * stroke(bd, 0.9, px) * (1.0 - smoothstep(0.15, 1.5, k)) * inA * lineK);
    }

    float ow = (warn ? 1.9 : 1.1) * outW;
    float o = stroke(dO, ow, px);
    if (invalid) o *= 0.3 + 0.7 * step(0.45, fract((vWorld.x + vWorld.y) / 0.5));
    float glow = invalid ? 0.0 : exp(-dO / 0.14) * (warn ? 0.4 : 0.22);
    over(acc, col, glow * lineK);
    over(acc, hot, o * lineK);
    // A white core in the outline: where it crosses a team ring of its own colour the two lines stay apart.
    if (!invalid) over(acc, vec3(1.0), 0.8 * stroke(dO, ow * 0.36, px) * lineK);
    over(acc, hot, 0.8 * stroke(dT, warn ? 1.2 : 0.85, px) * lineK);
    if (flash > 0.0) {
      // Confirmation: a ripple leaves the outline.
      float ripple = stroke(dO - (1.0 - flash) * 0.7, 1.4, px) * step(0.0, d < 999.0 ? d : 1.0);
      over(acc, hot, ripple * flash);
    }
  }

  if (invalid) acc *= 0.75;
  if (acc.a < 0.004) discard;
  gl_FragColor = vec4(acc.rgb / acc.a, acc.a);
  #include <colorspace_fragment>
}
`;
