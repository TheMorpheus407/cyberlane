// Shared by HUSH's three fragment shaders. Everything he draws is a rectangle measured in metres: the vertex
// shader hands each face its own coordinates in metres from the face's middle and the face's half size, so edges,
// inlay lines and lattices keep their real width however a box or plate is scaled.
import { FIGURE_WINDOW_FRAG, FIGURE_WINDOW_VERT_DECL, FIGURE_WINDOW_VERT_MAIN } from "../sudoFx/figureWindow.ts";
import { SUDO_PALETTE_GLSL } from "../sudoFx/shaders.ts";

/**
 * Works for boxes, upright quads and ground plates whose faces carry UVs from 0 to 1. `vM.y` runs up on upright
 * faces and along the shape's +Z on lying ones; `vFace` is 1 on lying faces.
 */
export const HUSH_VERT = /* glsl */ `
  ${FIGURE_WINDOW_VERT_DECL}
  varying vec2 vM;
  varying vec2 vHalf;
  varying float vFace;
  varying float vShade;
  varying vec3 vWorldPos;
  void main() {
    vec3 s = vec3(length(modelMatrix[0].xyz), length(modelMatrix[1].xyz), length(modelMatrix[2].xyz));
    vec3 n = abs(normal);
    vec2 size = n.y > 0.5 ? s.xz : n.x > 0.5 ? s.zy : s.xy;
    vFace = step(0.5, n.y);
    // A box needs two tones to read as a body: the faces across its depth are the darker ones.
    vShade = n.x > 0.5 ? 0.55 : 1.0;
    vHalf = size * 0.5;
    vM = vec2(uv.x - 0.5, mix(uv.y - 0.5, 0.5 - uv.y, vFace)) * size;
    vec4 wp = modelMatrix * vec4(position, 1.0);
    vWorldPos = wp.xyz;
    gl_Position = projectionMatrix * viewMatrix * wp;
    ${FIGURE_WINDOW_VERT_MAIN}
  }
`;

/** Uniforms, varyings, his colours in linear light and the rectangle helpers. */
export const HUSH_FRAG_HEAD = /* glsl */ `
  uniform vec3 uTeam;
  uniform vec3 uAccent;
  uniform vec4 uParam;
  uniform vec4 uExtra;
  uniform float uTime;
  varying vec2 vM;
  varying vec2 vHalf;
  varying float vFace;
  varying float vShade;
  varying vec3 vWorldPos;
  ${SUDO_PALETTE_GLSL}
  ${FIGURE_WINDOW_FRAG}

  const vec3 INK = vec3(0.016, 0.010, 0.014);
  const vec3 OXBLOOD = vec3(0.30, 0.016, 0.034);
  const vec3 BRONZE = vec3(0.46, 0.20, 0.05);
  const vec3 BONE = vec3(0.85, 0.79, 0.68);
  const vec3 CANDLE = vec3(1.0, 0.50, 0.11);

  /** Signed distance to a rectangle, negative inside; corners stay square. */
  float boxD(vec2 p, vec2 h) {
    vec2 d = abs(p) - h;
    return max(d.x, d.y);
  }
  /** One pixel in metres at this fragment. */
  float pxM() {
    return max(length(dFdx(vM)), length(dFdy(vM)));
  }
  /** Coverage of the inside of a distance given in metres. The pixel size comes from the face's own coordinates,
      which are smooth, so lattices and repeated shapes get no seams where their distance jumps. */
  float fillD(float d) {
    float w = max(pxM() * 0.7, 1e-4);
    return 1.0 - smoothstep(-w, w, d);
  }
  /** A line of half width \`w\` metres along d = 0, never thinner than about two pixels: at the match camera a
      figure is 55 px tall and a 5 cm line would be a single pixel. */
  float lineD(float d, float w) {
    return fillD(abs(d) - max(w, pxM() * 1.1));
  }
  float hash21(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
  }
  /** A candle flame: a round body drawn up into a small round tip, nothing pointed. Fits |x| < 0.3, -0.6 < y < 0.57. */
  float flameD(vec2 q) {
    const float r1 = 0.30;
    const float r2 = 0.05;
    const float h = 0.82;
    vec2 p = vec2(abs(q.x), q.y + 0.30);
    float b = (r1 - r2) / h;
    float a = sqrt(1.0 - b * b);
    float k = dot(p, vec2(-b, a));
    if (k < 0.0) return length(p) - r1;
    if (k > a * h) return length(p - vec2(0.0, h)) - r2;
    return dot(p, vec2(a, b)) - r1;
  }
`;
