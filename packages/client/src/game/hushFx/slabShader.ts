// The shader of everything upright in HUSH's kit: monoliths, seal frames, the confessional grille, bronze door
// leaves, stepped ribbons and walls of candle light. Stone is drawn opaque and dark with a bone edge, so a slab
// reads as a body on the road and not as a glow; only edges, inlay lines and lit openings feed the bloom.
import { HUSH_FRAG_HEAD } from "./shaderCommon.ts";

/**
 * `uParam.x` age 0..1, `uParam.y` one of `SLAB`, `uParam.z` intensity, `uParam.w` 1 = held (no stamp-in, no
 * dissolve: the caller refreshes it every frame).
 * `uExtra.x`, `uExtra.y`: per mode (frame: inner line inset in metres; grille: pitch in metres and lit share;
 * steps: number of steps; light: brightness of the foot). `uExtra.z` fill opacity (0 keeps the mode's own),
 * `uExtra.w` share of its life for which it flashes in candle light at birth (0 = no flash).
 */
export const SLAB_FRAG = /* glsl */ `
  ${HUSH_FRAG_HEAD}

  void main() {
    float age = clamp(uParam.x, 0.0, 1.0);
    float mode = uParam.y;
    float hdr = uParam.z;
    float held = step(0.5, uParam.w);
    vec2 p = vM;
    vec2 h = vHalf;
    float px = pxM();
    float edge = -boxD(p, h);
    float up = clamp((p.y + h.y) / max(2.0 * h.y, 1e-4), 0.0, 1.0);
    vec3 team = electricTeam(uTeam);

    float outT = (1.0 - held) * smoothstep(0.6, 1.0, age);
    // A slab leaves in square blocks, the top ones first, as if it were taken down course by course.
    vec2 cell = floor((p + h) / 0.17);
    float keep = step(outT * 1.25 - 0.1, hash21(cell) * 0.6 + (1.0 - up) * 0.5);
    float flash = (1.0 - held) * step(1e-4, uExtra.w) * (1.0 - smoothstep(0.0, max(uExtra.w, 1e-3), age));

    // The edge never takes more than a fifth of a narrow face, or a thin slab would be all edge.
    float bw = max(min(0.05, 0.2 * min(h.x, h.y)), px * 2.2);
    float border = 1.0 - smoothstep(bw, bw + px, edge);
    vec3 col = INK;
    float fill = 0.0;
    float lines = border;
    vec3 lineCol = BONE * 1.15;

    if (mode < 0.5) {
      // Monolith: oxblood stone, lit by the candles at its foot and darker toward the top; black would vanish on
      // the night road. A team line is let into it.
      col = mix(OXBLOOD * 1.9, OXBLOOD * 0.6, smoothstep(0.0, 0.85, up)) * vShade;
      // The top is a bone-white cap stone: from above, a slab reads by its lid.
      col = mix(col, BONE * 0.5, vFace);
      float inlay = lineD(edge - 0.15, 0.02) * (1.0 - vFace) * step(0.26, min(h.x, h.y));
      col = mix(col, team * 1.35, inlay);
      fill = 0.93;
      lines = max(border, inlay * 0.9);
    } else if (mode < 1.5) {
      // Frame: the edge, and a second rectangle inside it in the team colour.
      float inner = uExtra.x > 0.0 ? lineD(edge - uExtra.x - 0.03, 0.016) : 0.0;
      col = mix(OXBLOOD, team, 0.35);
      lineCol = mix(lineCol, team * 1.4, inner * (1.0 - border));
      fill = 0.07;
      lines = max(border, inner);
    } else if (mode < 2.5) {
      // Grille: square openings lit from behind between dark bars; they light from the middle outward.
      float g = max(uExtra.x, 0.08);
      vec2 q = p / g;
      vec2 f = abs(fract(q) - 0.5);
      float bar = smoothstep(0.30, 0.30 + px / g, max(f.x, f.y));
      vec2 id = floor(q) + 0.5;
      float order = max(abs(id.x) * g / max(h.x, 1e-3), abs(id.y) * g / max(h.y, 1e-3));
      float lit = step(order, mix(age * 4.0, 1.5, held) * max(uExtra.y, 0.05) + 0.1) * step(hash21(id), 0.92);
      vec3 open = mix(CANDLE * 1.5, team * 1.2, smoothstep(0.35, 1.0, order));
      col = mix(open * lit, INK, bar);
      fill = mix(lit * 0.85, 0.88, bar);
      lines = max(border, 0.0);
    } else if (mode < 3.5) {
      // Door leaf: a heavy bronze frame with a middle rail; the two panels between are open but for a breath of
      // glass and their bevel, so bodies, rings and bars behind a leaf stay clear.
      vec2 ph = vec2(h.x - 0.15, h.y * 0.5 - 0.12);
      float upper = boxD(p - vec2(0.0, h.y * 0.5 - 0.035), ph);
      float lower = boxD(p + vec2(0.0, h.y * 0.5 - 0.035), ph);
      float opening = fillD(min(upper, lower));
      col = mix(OXBLOOD * 1.2, BRONZE * 1.25, 0.5 + 0.5 * up);
      col = mix(col, CANDLE * 0.5, opening);
      float bevel = lineD(min(upper, lower), 0.012);
      // The leaf is edged in bronze, not in bone: it is metal, and beside his stone it should read as such.
      lineCol = mix(BRONZE * 2.4, CANDLE * 1.6, bevel * (1.0 - border));
      fill = mix(0.94, 0.05, opening);
      lines = max(border, bevel);
    } else if (mode < 4.5) {
      // Steps: blocks that rise toward the head (+x), set down one after the other.
      float n = max(uExtra.x, 2.0);
      float u = clamp((p.x + h.x) / max(2.0 * h.x, 1e-4), 0.0, 0.9999);
      float k = floor(u * n);
      float top = (k + 1.0) / n;
      float laid = step(k / n, mix(age * 3.2, 1.0, held)) * step(outT * 1.1, (k + 0.5) / n);
      float riser = min(fract(u * n), 1.0 - fract(u * n)) * 2.0 * h.x / n;
      float tread = (top - up) * 2.0 * h.y;
      float inside = step(0.0, tread) * laid;
      float stepEdge = (1.0 - smoothstep(bw, bw + px, min(riser, tread))) * inside;
      col = mix(OXBLOOD * 1.3, INK, 0.35 + 0.4 * up);
      lineCol = mix(BONE * 1.15, CANDLE * 1.9, step(n - 1.5, k));
      fill = 0.8 * inside;
      lines = stepEdge;
      keep = 1.0;
    } else {
      // Light: candle light standing as a wall, brightest at its foot, with two thin bone edges.
      float foot = pow(1.0 - up, 1.6);
      float sideFade = smoothstep(0.0, h.x * 0.7, h.x - abs(p.x));
      col = mix(CANDLE * 1.4, team, 0.1 + 0.3 * up) * (0.35 + max(uExtra.x, 0.2) * foot);
      // Four walls and a lid lie over one another on screen: each is thin, and the lid is left open.
      fill = 0.2 * (0.2 + 0.8 * foot) * mix(0.55, 1.0, sideFade) * (1.0 - vFace);
      lines = (1.0 - smoothstep(bw, bw + px, h.x - abs(p.x))) * (0.35 + 0.65 * foot) * (1.0 - vFace);
      keep = 1.0 - outT;
    }

    if (uExtra.z > 0.0) fill *= uExtra.z;
    col = mix(col, lineCol, lines);
    col = mix(col, mix(CANDLE, vec3(1.0, 0.93, 0.82), 0.5) * 2.2, flash * max(lines, 0.55));
    float alpha = max(fill, lines) * keep;
    if (alpha < 0.02) discard;

    // On a body the stone opens up and only its lines stay, thinned: the figure behind a slab must read.
    float open = bodyWindow();
    alpha *= mix(mix(0.16, 0.5, lines), 1.0, open);

    gl_FragColor = vec4(col * hdr * alpha, alpha);
    #include <colorspace_fragment>
  }
`;
