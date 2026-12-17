// Per-Operative basic-attack projectile silhouettes rendered with one shared quad geometry and
// cached materials per (figureId, teamColor) so shots allocate nothing at runtime.
import * as THREE from "three";
import { figureFxOf } from "./catalog.ts";
import type { BoltStyleId } from "./types.ts";

let sharedGeo: THREE.BufferGeometry | null = null;
const materialCache = new Map<string, THREE.ShaderMaterial>();

export function figureBoltGeometry(): THREE.BufferGeometry {
  if (!sharedGeo) {
    sharedGeo = new THREE.PlaneGeometry(1, 1);
    sharedGeo.boundingSphere = new THREE.Sphere(new THREE.Vector3(), 2.2);
  }
  return sharedGeo;
}

const VERT = /* glsl */ `
  uniform float uLength;
  uniform float uWidth;
  varying vec2 vUv;
  void main() {
    vUv = uv;
    vec3 axis = modelViewMatrix[2].xyz;
    vec2 normal = normalize(vec2(-axis.y, axis.x) + vec2(0.00001, 0.0));
    vec4 eye = modelViewMatrix[3];
    eye.xyz += axis * (uv.x - 1.0) * uLength;
    eye.xy += normal * position.y * uWidth * length(modelViewMatrix[1].xyz);
    gl_Position = projectionMatrix * eye;
  }
`;

const FRAG = /* glsl */ `
  uniform vec3 ink;
  uniform vec3 accent;
  uniform float opacity;
  uniform float burning;
  uniform float uStyle;
  varying vec2 vUv;

  float fill(float d) {
    float aa = max(fwidth(d) * 1.3, 0.015);
    return 1.0 - smoothstep(-aa, aa, d);
  }

  void main() {
    float x = vUv.x;
    float y = vUv.y * 2.0 - 1.0;
    int st = int(uStyle + 0.5);
    float mask = 0.0;
    float core = 0.0;
    float accentMask = 0.0;

    if (st == 0) {
      // SUDO: razor multi-strand HDR cyber-packet energy lance with electric magenta slipstreams, fiery apricot sheath & hot needle core!
      float head = exp(-dot(vec2((x - 0.88) * 5.6, y * 2.6), vec2((x - 0.88) * 5.6, y * 2.6)));
      float taperW = mix(0.05, 0.46, smoothstep(0.0, 0.88, x)) * smoothstep(1.0, 0.89, x);
      float body = exp(-pow(y / max(taperW, 0.03), 2.0) * 2.4) * smoothstep(0.0, 0.32, x);
      float slip1 = exp(-pow((abs(y) - mix(0.14, 0.56, smoothstep(0.08, 0.78, x))) / 0.11, 2.0)) * smoothstep(0.02, 0.30, x) * smoothstep(0.95, 0.70, x) * 0.85;
      float slip2 = exp(-pow((abs(y) - mix(0.32, 0.82, smoothstep(0.15, 0.72, x))) / 0.09, 2.0)) * smoothstep(0.06, 0.35, x) * smoothstep(0.88, 0.60, x) * 0.58;
      mask = clamp(max(max(body, head), max(slip1, slip2)), 0.0, 1.0);
      core = clamp(exp(-pow(y / max(taperW * 0.32, 0.02), 2.0) * 3.8) * smoothstep(0.15, 0.88, x) + head * 1.15, 0.0, 1.0);
      accentMask = clamp(slip1 * 0.78 + body * (1.0 - core) * 0.55, 0.0, 1.0);
    } else if (st == 1) {
      float width = mix(0.10, 0.80, smoothstep(0.0, 0.86, x));
      vec2 q = vec2(max(0.0,x-0.82)/0.18,y/width);
      float r2 = dot(q,q);
      mask = exp(-2.5*r2)*smoothstep(0.0,0.65,x);
      core = exp(-8.0*r2)*smoothstep(0.35,0.9,x);
      accentMask = mask * (1.0-core) * 0.45;
    } else if (st == 2) {
      // LUX: glossy S-curve diamond dart framed by a crisp circular ring-light halo.
      float sCurve = 0.22 * sin((x - 0.1) * 7.5) * (1.0 - smoothstep(0.55, 0.95, x));
      float dart = abs(y - sCurve) - min(x * 0.72, (1.0 - x) * 2.1) * 0.58;
      float ring = abs(length(vec2((x - 0.62) * 2.4, y * 1.15)) - 0.68) - 0.12;
      mask = max(fill(dart), fill(ring));
      core = fill(abs(y - sCurve) - 0.16) * step(0.35, x);
      accentMask = fill(ring);
    } else if (st == 3) {
      // MAGPIE: jagged sawtooth scrap bolt with crooked teeth and welding-spark wake.
      float teeth = 0.24 * abs(fract(x * 7.0) - 0.5) * 2.0;
      float body = abs(y) - (min(x * 0.95, (1.0 - x) * 2.3) * 0.58 + teeth * step(0.25, x) * step(x, 0.82));
      mask = fill(body);
      core = fill(abs(y) - 0.18) * step(0.42, x);
      accentMask = fill(abs(y) - 0.46) * step(0.20, x) * step(x, 0.72) * (1.0 - core);
    } else if (st == 4) {
      // VOLTY: crisp jagged electric zigzag lightning bolt with fizzy bubbles.
      float zig = 0.36 * (abs(fract(x * 3.8 + 0.15) - 0.5) * 4.0 - 1.0) * (1.0 - smoothstep(0.75, 1.0, x));
      float bolt = abs(y - zig) - mix(0.14, 0.34, x);
      float b1 = length(vec2((x - 0.18) * 3.0, y - 0.48)) - 0.18;
      float b2 = length(vec2((x - 0.38) * 3.0, y + 0.52)) - 0.15;
      mask = max(fill(bolt), max(fill(b1), fill(b2)));
      core = fill(abs(y - zig) - 0.11);
      accentMask = max(fill(b1), fill(b2));
    } else if (st == 5) {
      // HALO: smooth looping sine soundwave pulse with twin silver phase bars.
      float wave = 0.44 * sin(x * 12.566) * sin(x * 3.14159);
      float ribbon = abs(y - wave) - mix(0.14, 0.30, x);
      float head = length(vec2((x - 0.80) * 2.8, y)) - 0.46;
      mask = max(fill(ribbon), fill(head));
      core = fill(abs(y - wave) - 0.10);
      accentMask = fill(abs(abs(y) - 0.58) - 0.08) * step(0.35, x) * step(x, 0.85);
    } else if (st == 6) {
      // AFK: right-angled keycap data-packet block with straight segmented laser wake.
      float keycap = max(abs(x - 0.74) - 0.22, abs(y) - 0.54);
      float inner = max(abs(x - 0.74) - 0.13, abs(y) - 0.34);
      float dash = step(0.35, fract(x * 9.0)) * fill(abs(y) - 0.14) * step(x, 0.52);
      mask = max(fill(keycap), dash);
      core = fill(inner);
      accentMask = fill(abs(keycap + 0.05) - 0.05);
    } else if (st == 7) {
      // OMA: ultra-clean precision drafting needle with ruler tick marks along the shaft.
      float shaft = abs(y) - mix(0.08, 0.20, x) * step(x, 0.96);
      float tip = abs(y) - max(0.0, (1.0 - x) * 3.2) * 0.48 * step(0.72, x);
      float ticks = step(0.72, fract(x * 10.0)) * fill(abs(y) - 0.48) * step(0.12, x) * step(x, 0.72);
      mask = max(fill(shaft), max(fill(tip) * step(0.72, x), ticks));
      core = fill(abs(y) - 0.08) * step(0.30, x);
      accentMask = ticks;
    } else if (st == 8) {
      // OPAL: flawless geometric oval prism spear with trailing iridescent mist dots.
      float oval = length(vec2((x - 0.68) * 1.9, y * 1.15)) - 0.54;
      float ring = abs(oval) - 0.11;
      float spear = abs(y) - min((x - 0.15) * 0.8, (1.0 - x) * 2.2) * 0.42;
      float dot1 = length(vec2((x - 0.18) * 3.2, y - 0.22)) - 0.13;
      float dot2 = length(vec2((x - 0.32) * 3.2, y + 0.26)) - 0.11;
      mask = max(max(fill(ring), fill(spear) * step(0.15, x)), max(fill(dot1), fill(dot2)));
      core = fill(length(vec2((x - 0.72) * 2.8, y * 1.8)) - 0.26);
      accentMask = max(fill(ring), max(fill(dot1), fill(dot2)));
    } else {
      // MVP: toothed brass gear head + rhythmic dotted clockwork escapement trail.
      vec2 g = vec2((x - 0.72) * 2.3, y * 1.15);
      float gr = length(g);
      float ga = atan(g.y, g.x);
      float tooth = 0.09 * step(0.0, sin(ga * 8.0));
      float gear = abs(gr - (0.44 + tooth)) - 0.13;
      float hub = gr - 0.18;
      float ticks = step(0.45, fract(x * 8.5)) * fill(abs(y) - 0.16) * step(x, 0.48);
      mask = max(max(fill(gear), fill(hub)), ticks);
      core = fill(hub);
      accentMask = fill(gear);
    }

    if (mask < 0.02) discard;
    // Team colour dominates readability; dark crisp edge keeps contrast on bright floors; subtle character accent.
    vec3 col = mix(ink * 0.28, ink, smoothstep(0.05, 0.45, mask));
    if (st == 0) {
      float mn = min(ink.r, min(ink.g, ink.b));
      vec3 neonInk = max(ink - vec3(mn * 0.90), vec3(0.0));
      if (neonInk.r > neonInk.g * 2.0 && neonInk.b > neonInk.g * 1.5) neonInk.b = min(1.0, neonInk.b * 1.38);
      vec3 fieryAcc = max(accent - vec3(min(accent.r, min(accent.g, accent.b)) * 0.85), vec3(0.0));
      col = mix(neonInk * 1.35, fieryAcc * 1.65, accentMask * 0.65);
      col = mix(col, vec3(1.0, 0.97, 0.92) * 2.2, core * 0.94);
    } else {
      col = mix(col, accent, accentMask * 0.48);
      col = mix(col, vec3(1.0), core * 0.82);
    }
    if (x < 0.62 && burning > 0.5) col = mix(col, vec3(1.0, 0.24, 0.05), 0.72);
    gl_FragColor = vec4(col, mask * opacity);
    #include <colorspace_fragment>
  }
`;

/** Creates a pooled/cached material for an Operative's basic-attack bolt (team colour + signature silhouette). */
export function figureBoltMaterial(figureId: string | null, teamColor: number, uniqueInstance = false): THREE.ShaderMaterial {
  const profile = figureFxOf(figureId);
  const styleId: BoltStyleId = profile ? profile.shot.styleId : 0;
  const accentHex = profile ? profile.accentHex : 0xffffff;
  const length = profile ? profile.shot.length : 1.60;
  const width = profile ? profile.shot.width : 0.34;
  const key = `${profile?.id ?? "default"}:${teamColor}`;

  if (!uniqueInstance) {
    const cached = materialCache.get(key);
    if (cached) return cached;
  }

  const mat = new THREE.ShaderMaterial({
    uniforms: {
      ink: { value: new THREE.Color(teamColor) },
      accent: { value: new THREE.Color(accentHex) },
      opacity: { value: 1 },
      burning: { value: 0 },
      uStyle: { value: styleId },
      uLength: { value: length },
      uWidth: { value: width },
    },
    transparent: true,
    depthWrite: false,
    side: THREE.DoubleSide,
    vertexShader: VERT,
    fragmentShader: FRAG,
  });

  if (!uniqueInstance) materialCache.set(key, mat);
  return mat;
}
