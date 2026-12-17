// HUSH's marks on the road: stamped seals, cracks that follow a square lattice, the exact outline of his round,
// cone and line casts, and the plaque of five candle pictograms. Lines carry the light; the pavement between
// them stays dark, and under bodies and inside team rings the marks stand back.
import { HUSH_FRAG_HEAD } from "./shaderCommon.ts";

/**
 * `uParam.x` age 0..1, `uParam.y` one of `PLATE`, `uParam.z` intensity, `uParam.w` fade (held, then a smooth tail).
 * `uExtra`: stamp: x lattice pitch, w heat; crack: x pitch, y density 0..1; circle: x 1 once released;
 * sector: x half angle in radians; lane: x speed of the slabs in m/s; plaque: x candles lit at birth, y at the end.
 * The plate's +Z (`vM.y`) points along the cast.
 */
export const GROUND_FRAG = /* glsl */ `
  ${HUSH_FRAG_HEAD}

  /** A line on a square lattice of pitch g: x = on a line, y = which stretch of line this is (for breaking it up). */
  vec2 latticeLine(vec2 p, float g, float w) {
    vec2 q = p / g;
    vec2 f = abs(fract(q) - 0.5);
    float onX = lineD((0.5 - f.x) * g, w);
    float onY = lineD((0.5 - f.y) * g, w);
    float segX = hash21(vec2(floor(q.x + 0.5) * 3.1, floor(q.y) + 17.0));
    float segY = hash21(vec2(floor(q.x) + 41.0, floor(q.y + 0.5) * 5.3));
    return onX > onY ? vec2(onX, segX) : vec2(onY, segY);
  }

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float mode = uParam.y;
    float hdr = uParam.z;
    float fade = uParam.w;
    vec2 p = vM;
    vec2 h = vHalf;
    float edge = -boxD(p, h);
    vec3 team = electricTeam(uTeam);

    float mask = 0.0;
    float warm = 0.0;
    float teamMix = 0.0;
    float glow = 0.0;

    if (mode < 0.5) {
      // Stamp: pressed in a little too large and exact a moment later; a faint lattice inside, square corner blocks.
      float press = mix(1.12, 1.0, smoothstep(0.0, 0.12, age));
      vec2 hp = h * 0.94 / press;
      float d = -boxD(p, hp);
      float outer = lineD(d, 0.030);
      float inner = lineD(d - 0.13, 0.014);
      vec2 c = abs(p) - (hp - vec2(0.13));
      float corner = fillD(max(abs(c.x), abs(c.y)) - 0.05);
      vec2 lat = latticeLine(p, max(uExtra.x, 0.2), 0.008);
      float inside = step(0.2, d) * (1.0 - smoothstep(0.1, 0.5, age));
      mask = max(max(outer, inner), max(corner, lat.x * inside * 0.5));
      teamMix = inner;
      warm = max(corner, uExtra.w * (1.0 - smoothstep(0.0, 0.25, age)));
      glow = step(0.0, d) * (1.0 - smoothstep(0.0, 0.3, age)) * 0.10 * uExtra.w;
    } else if (mode < 1.5) {
      // Crack: stretches of lattice line break open from the middle outward, fewer the further out.
      float g = max(uExtra.x, 0.15);
      float reach = max(abs(p.x) / h.x, abs(p.y) / h.y);
      vec2 lat = latticeLine(p, g, 0.012);
      float grown = step(reach, smoothstep(0.0, 0.16, age) * 1.05);
      float broke = step(lat.y, max(uExtra.y, 0.2) * (1.15 - reach));
      float middle = lineD(boxD(p, vec2(g * 0.5)), 0.022);
      mask = max(lat.x * broke * grown * (0.85 - 0.45 * reach), middle);
      warm = (1.0 - smoothstep(0.0, 0.55, reach)) * (1.0 - smoothstep(0.1, 0.7, age));
      glow = (1.0 - smoothstep(0.0, 0.6, reach)) * (1.0 - smoothstep(0.0, 0.35, age)) * 0.08;
    } else if (mode < 2.5) {
      // Round area: the exact radius in the team colour, a square set into it, the grille between them.
      float r = length(p) / max(h.x, 1e-3);
      float released = step(0.5, uExtra.x);
      float closing = mix(mix(1.25, 1.0, smoothstep(0.0, 0.7, age)), 1.0, released);
      float rim = lineD((r - closing) * h.x, 0.034);
      float rim2 = lineD((r - 0.93) * h.x, 0.010) * released;
      float sq = lineD(boxD(p, vec2(h.x * 0.66)), 0.018);
      vec2 lat = latticeLine(p, h.x * 0.22, 0.009);
      float field = step(r, 0.9) * smoothstep(0.30, 0.75, r);
      float wave = lineD(boxD(p, vec2(h.x * mix(0.1, 0.92, smoothstep(0.0, 0.3, age)))), 0.03) * released * (1.0 - smoothstep(0.2, 0.4, age)) * step(r, 0.95);
      mask = max(max(rim, rim2), max(max(sq * step(r, 0.98), wave), lat.x * field * mix(0.25, 0.6, released)));
      teamMix = max(rim, rim2);
      warm = max(wave, sq * 0.5);
      glow = step(r, 1.0) * released * (1.0 - smoothstep(0.0, 0.3, age)) * 0.10;
    } else if (mode < 3.5) {
      // Cone: both edges and the arc at the exact reach, thresholds like steps laid one after the other.
      float half_ = max(uExtra.x, 0.1);
      float r = length(p) / max(h.y, 1e-3);
      float ang = atan(p.x, p.y);
      float inside = step(abs(ang), half_) * step(r, 1.0);
      float side = lineD((abs(ang) - half_) * length(p), 0.028) * step(r, 1.0) * step(0.08, r);
      float arc = lineD((r - 1.0) * h.y, 0.030) * step(abs(ang), half_);
      float k = floor(r * 5.0);
      float laid = step(k / 5.0, age * 3.5);
      float tread = lineD((fract(r * 5.0) - 0.5) * h.y / 5.0, 0.012) * inside * laid * step(0.15, r);
      float rib = lineD(sin(ang * 2.5 / half_ * 1.5708) * length(p) * 0.4, 0.008) * inside * step(0.4, r) * 0.5;
      mask = max(max(side, arc), max(tread, rib));
      teamMix = max(side, arc);
      warm = tread * step(3.5, k);
      glow = inside * (1.0 - smoothstep(0.0, 0.35, age)) * 0.07;
    } else if (mode < 4.5) {
      // Lane: both long edges and the far end exact; slabs walk along it away from him.
      float sideL = lineD(h.x - abs(p.x), 0.026);
      float cap = lineD(h.y - p.y, 0.026) * step(abs(p.x), h.x);
      float v = p.y + h.y;
      float wipe = step(v, smoothstep(0.0, 0.25, age) * 2.0 * h.y + 0.01);
      float s = fract(v / 0.9 - uTime * uExtra.x / 0.9);
      float slab = step(s, 0.55) * step(abs(p.x), h.x - 0.10);
      float slabEdge = lineD(min(s, 0.55 - s) * 0.9, 0.010) * step(s, 0.56) * step(abs(p.x), h.x - 0.10);
      mask = max(max(sideL, cap), max(slabEdge * 0.7, slab * 0.10)) * wipe * step(-0.03, edge);
      teamMix = max(sideL, cap);
      warm = slabEdge * 0.4;
    } else {
      // Plaque: five boxed candle flames in a row; each one is lit or only its outline is left.
      float outer = lineD(edge, 0.028);
      float inner = lineD(edge - 0.10, 0.010);
      float lit = mix(uExtra.x, uExtra.y, smoothstep(0.15, 0.8, age));
      float cellW = (2.0 * h.x - 0.4) / 5.0;
      float slot = clamp(floor((p.x + h.x - 0.2) / cellW), 0.0, 4.0);
      vec2 c = vec2(-h.x + 0.2 + (slot + 0.5) * cellW, 0.0);
      float size = min(cellW * 0.42, h.y - 0.2);
      vec2 q = vec2(p.x - c.x, c.y - p.y) / max(size, 1e-3);
      float boxLine = lineD(boxD(q, vec2(0.92)) * size, 0.012);
      float fd = flameD(q * 1.25) * size / 1.25;
      float on = clamp(lit - slot, 0.0, 1.0);
      float flame = max(fillD(fd) * on, lineD(fd, 0.010) * 0.7);
      mask = max(max(outer, inner), max(boxLine * 0.8, flame));
      teamMix = inner;
      warm = fillD(fd) * on;
      glow = fillD(fd - 0.25 * size) * on * 0.12;
    }

    mask = clamp(mask, 0.0, 1.0);
    float body = max(mask, glow) * fade;
    if (body < 0.01) discard;
    vec3 col = mix(BONE * 1.1, team * 1.3, clamp(teamMix, 0.0, 1.0));
    col = mix(col, mix(CANDLE * 1.9, vec3(1.0, 0.9, 0.75) * 2.0, warm * 0.4), clamp(warm, 0.0, 1.0));
    col = mix(CANDLE * 0.9, col, step(0.001, mask) * clamp(mask / max(mask, glow), 0.0, 1.0));

    // Inside a team ring and under a body the mark stands back, so the pavement stays dark there and the ring reads.
    float open = mix(0.1, 1.0, figureWindow());
    vec3 rgb = col * body * hdr * open;
    float occ = clamp(mask * 0.42, 0.0, 0.5) * fade * open;
    gl_FragColor = vec4(rgb, occ);
    #include <colorspace_fragment>
  }
`;
