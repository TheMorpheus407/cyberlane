// Keeps figures and their team rings readable through effect meshes. Every Operative on screen is described to
// the effect shaders by two screen-space shapes: a capsule over the body (feet to head) and the ellipse of the
// team ring on the ground. Effects thin out inside both, so a bar leads to a body and a ring whatever is cast.
import * as THREE from "three";

export const MAX_FIGURE_WINDOWS = 12;
/** Height of the capsule's upper end above the ground; a little below the head so name plates stay framed. */
const FIGURE_TOP = 1.75;

const bodies: THREE.Vector4[] = Array.from({ length: MAX_FIGURE_WINDOWS }, () => new THREE.Vector4());
const rings: THREE.Vector4[] = Array.from({ length: MAX_FIGURE_WINDOWS }, () => new THREE.Vector4());

export const figureWindowUniforms = {
  fxFigSeg: { value: bodies },
  fxFigRing: { value: rings },
  fxFigCount: { value: 0 },
  fxAspect: { value: 16 / 9 },
};

export interface FigureSpot {
  x: number;
  z: number;
  /** Radius of the team ring on the ground, metres. */
  ring: number;
}

const foot = new THREE.Vector3();
const head = new THREE.Vector3();
const side = new THREE.Vector3();
const front = new THREE.Vector3();

/** Projects the given figures into the shapes the shaders read; call once per frame. */
export function updateFigureWindows(camera: THREE.Camera, spots: Iterable<FigureSpot>, aspect: number): void {
  let n = 0;
  for (const s of spots) {
    if (n >= MAX_FIGURE_WINDOWS) break;
    foot.set(s.x, 0.1, s.z).project(camera);
    if (foot.z > 1 || Math.abs(foot.x) > 1.3 || Math.abs(foot.y) > 1.3) continue;
    head.set(s.x, FIGURE_TOP, s.z).project(camera);
    side.set(s.x + s.ring, 0.1, s.z).project(camera);
    front.set(s.x, 0.1, s.z + s.ring).project(camera);
    bodies[n].set(foot.x, foot.y, head.x, head.y);
    rings[n].set(foot.x, foot.y, Math.max(1e-4, Math.abs(side.x - foot.x)), Math.max(1e-4, Math.abs(front.y - foot.y)));
    n++;
  }
  figureWindowUniforms.fxFigCount.value = n;
  figureWindowUniforms.fxAspect.value = aspect;
}

/** Vertex side: hands the clip position on, so the fragment knows where on screen it is. */
export const FIGURE_WINDOW_VERT_DECL = /* glsl */ `varying vec4 vFxClip;`;
export const FIGURE_WINDOW_VERT_MAIN = /* glsl */ `vFxClip = gl_Position;`;

/**
 * Fragment side. `figureWindow()` is 1 away from every figure and falls to 0 on a body or inside a team ring;
 * `bodyWindow()` leaves the rings out, for effects that lie above the ground and only have to spare the body.
 */
export const FIGURE_WINDOW_FRAG = /* glsl */ `
  uniform vec4 fxFigSeg[${MAX_FIGURE_WINDOWS}];
  uniform vec4 fxFigRing[${MAX_FIGURE_WINDOWS}];
  uniform int fxFigCount;
  uniform float fxAspect;
  varying vec4 vFxClip;

  vec2 fxWindows() {
    vec2 here = vFxClip.xy / max(vFxClip.w, 1e-4);
    float body = 1.0;
    float ring = 1.0;
    for (int i = 0; i < ${MAX_FIGURE_WINDOWS}; i++) {
      if (i >= fxFigCount) break;
      vec2 a = vec2(fxFigSeg[i].x * fxAspect, fxFigSeg[i].y);
      vec2 b = vec2(fxFigSeg[i].z * fxAspect, fxFigSeg[i].w);
      vec2 p = vec2(here.x * fxAspect, here.y);
      vec2 ab = b - a;
      float len2 = max(dot(ab, ab), 1e-6);
      float t = clamp(dot(p - a, ab) / len2, 0.0, 1.0);
      float rad = sqrt(len2) * 0.34;
      body = min(body, smoothstep(rad * 0.8, rad * 1.7, length(p - a - ab * t)));
      float e = length((here - fxFigRing[i].xy) / fxFigRing[i].zw);
      ring = min(ring, smoothstep(1.2, 1.55, e));
    }
    return vec2(body, ring);
  }

  float figureWindow() {
    vec2 w = fxWindows();
    return min(w.x, w.y);
  }

  float bodyWindow() {
    return fxWindows().x;
  }
`;
