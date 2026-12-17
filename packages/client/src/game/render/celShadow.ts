// The drawn shadow: one depth map from the key light, fitted to what the camera sees, received by every lit
// material and resolved to a hard, anti-aliased edge. A cast shadow takes the same flat tone as the form shadow of
// the material it falls on, so the two read as one shape. Where the map is off (medium and low tier) the contact
// ellipse under each body remains.
import * as THREE from "three";
import { toonLight } from "../toon.ts";
import { collapseUniformMaterials, isAttachedToScene } from "./passVisibility.ts";
import { MAX_PRESENCE } from "./presenceSelect.ts";

const SKINNED_DEPTH_VERT = /* glsl */ `
  #include <common>
  #include <skinning_pars_vertex>
  void main() {
    #include <skinbase_vertex>
    #include <begin_vertex>
    #include <skinning_vertex>
    gl_Position = projectionMatrix * viewMatrix * modelMatrix * vec4(transformed, 1.0);
  }
`;

export const CEL_SHADOW_LAYER = 5;
const RESOLUTION = 4096;
/** Receivers up to this height above the road lie inside the map. */
const RECEIVER_TOP = 10;
const LIGHT_DISTANCE = 120;
/** The map's side grows in these steps, so the texel size stays put while the camera travels. */
const SIDE_STEP = 8;

/**
 * A compared depth texture has to be bound even while no map is drawn: a shadow sampler on any other texture
 * makes the browser refuse the draw. It is uploaded like any texture, so it exists on the tiers without a map.
 */
const NO_MAP = new THREE.DepthTexture(1, 1);
NO_MAP.compareFunction = THREE.LessEqualCompare;
NO_MAP.needsUpdate = true;

export const celShadowUniforms = {
  celShadowMap: { value: NO_MAP },
  celShadowView: { value: new THREE.Matrix4() },
  /** x: 1 when the map is drawn; y: metres per texel; z: 1 / resolution; w: 1 draws shadows at all (the board's switch). */
  celShadowFit: { value: new THREE.Vector4(0, 1, 1 / RESOLUTION, 1) },
};

export function setCelShadows(on: boolean): void {
  celShadowUniforms.celShadowFit.value.w = on ? 1 : 0;
}

/** `celShadow` is 1 in the light and 0 in a cast shadow; `toLight` is the key light's direction. */
export const CEL_SHADOW_GLSL = /* glsl */ `
  uniform highp sampler2DShadow celShadowMap;
  uniform mat4 celShadowView;
  uniform vec4 celShadowFit;
  float celShadow(vec3 world, vec3 normal, vec3 toLight) {
    if (celShadowFit.x * celShadowFit.w < 0.5) return 1.0;
    // The receiver is moved off its own surface along the normal and towards the light: a form never shadows the
    // texel it stands on, and faces turned from the light are in the ramp's shadow already.
    vec3 at = world + normal * (celShadowFit.y * 2.0 + 0.012) + toLight * (celShadowFit.y * 1.5 + 0.02);
    vec3 p = (celShadowView * vec4(at, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.002))) || any(greaterThan(p, vec3(0.998)))) return 1.0;
    // Four compared, bilinear taps half a texel apart: a tent over three texels. Its half level is a smooth
    // contour through the texel grid, and the step around it is as wide as one screen pixel.
    float t = celShadowFit.z * 0.5;
    float lit = (texture(celShadowMap, vec3(p.xy + vec2(-t, -t), p.z)) + texture(celShadowMap, vec3(p.xy + vec2(t, -t), p.z))
      + texture(celShadowMap, vec3(p.xy + vec2(-t, t), p.z)) + texture(celShadowMap, vec3(p.xy + vec2(t, t), p.z))) * 0.25;
    float w = clamp(fwidth(lit) * 0.7, 0.03, 0.45);
    return smoothstep(0.5 - w, 0.5 + w, lit);
  }
  // The flat tone a cast shadow lays on a surface that has no ramp of its own (road, pavement, walls).
  vec3 celShadowTone(vec3 col, float lit) {
    return col * mix(vec3(0.24, 0.28, 0.50), vec3(1.0), lit);
  }
`;

/**
 * The two-step ramp of TOON_PARS with the cast shadow folded into its first step: one shadow shape, one tone. Needs
 * TOON_PARS and CEL_SHADOW_GLSL in scope.
 */
export const CEL_RAMP_GLSL = /* glsl */ `
  vec3 celRamp(vec3 base, vec3 nrm, vec3 world) {
    vec3 n = normalize(nrm) * (gl_FrontFacing ? 1.0 : -1.0);
    float ndl = dot(n, lightDir);
    float w = max(fwidth(ndl) * 0.75, 1e-4);
    float lit = smoothstep(th1 - w, th1 + w, ndl);
    if (lit > 0.0) lit *= celShadow(world, n, lightDir);
    float mid = smoothstep(th2 - w, th2 + w, ndl);
    return mix(mix(base * shadow2, base * shadow1, mid), base * lightColor, lit);
  }
`;

/**
 * The contact shadow under a body as a drawn shape: one flat ellipse, pushed away from the key light. Needs
 * PRESENCE_UNIFORMS_GLSL and CEL_SHADOW_GLSL in scope.
 */
export const CEL_CONTACT_GLSL = /* glsl */ `
  float celContact(vec2 xz, vec3 toLight) {
    float shade = 0.0;
    for (int i = 0; i < ${MAX_PRESENCE}; i++) {
      if (i >= presenceCount) break;
      vec4 s = presenceSpot[i];
      if (s.w > 0.5) continue;
      float r = min(s.z, 1.1) * 0.78;
      vec2 d = (xz - s.xy + toLight.xz * r * 0.22) / vec2(r, r * 0.74);
      float dist = length(d);
      float w = max(fwidth(dist), 0.01);
      shade = max(shade, 1.0 - smoothstep(1.0 - w, 1.0 + w, dist));
    }
    return shade * celShadowFit.w;
  }
  // Zones and telegraphs are drawn into the road: inside one, a shadow keeps a quarter of its depth, so the warning
  // stays one unbroken shape.
  float celGroundLit(vec3 world, vec3 toLight) {
    float lit = celShadow(world, vec3(0.0, 1.0, 0.0), toLight) * (1.0 - celContact(world.xz, toLight));
    float zone = 0.0;
    for (int i = 0; i < ${MAX_PRESENCE}; i++) {
      if (i >= presenceCount) break;
      vec4 s = presenceSpot[i];
      if (s.w > 0.5) zone = max(zone, 1.0 - smoothstep(s.z - 0.05, s.z + 0.3, length(world.xz - s.xy)));
    }
    return mix(lit, 1.0, zone * 0.75);
  }
`;

type Swap = { mesh: THREE.Mesh; lit: THREE.Material | THREE.Material[]; depth: THREE.Material | THREE.Material[] };

export class CelShadow {
  private readonly target = new THREE.WebGLRenderTarget(RESOLUTION, RESOLUTION);
  private readonly sun = new THREE.OrthographicCamera(-1, 1, 1, -1, 1, 2 * LIGHT_DISTANCE);
  private readonly turn = new THREE.Quaternion();
  private readonly back = new THREE.Quaternion();
  private readonly ray = new THREE.Vector3();
  private readonly point = new THREE.Vector3();
  private readonly depthOf = new WeakMap<THREE.Material, THREE.Material>();
  private readonly ownedDepth = new Set<THREE.Material>();
  private readonly checked = new WeakSet<THREE.Object3D>();
  private readonly casters: Swap[] = [];
  private readonly activeSwaps: Swap[] = [];
  private readonly solid = new THREE.MeshBasicMaterial({ colorWrite: false, side: THREE.DoubleSide });
  private readonly skinnedDepth = new THREE.ShaderMaterial({
    vertexShader: SKINNED_DEPTH_VERT,
    fragmentShader: "void main() { gl_FragColor = vec4(1.0); }",
    side: THREE.DoubleSide,
    colorWrite: false,
  });
  private nextDiscovery = 0;

  constructor() {
    const depth = new THREE.DepthTexture(RESOLUTION, RESOLUTION);
    depth.compareFunction = THREE.LessEqualCompare;
    depth.minFilter = THREE.LinearFilter;
    depth.magFilter = THREE.LinearFilter;
    this.target.depthTexture = depth;
    this.sun.layers.set(CEL_SHADOW_LAYER);
    this.turn.setFromRotationMatrix(new THREE.Matrix4().lookAt(toonLight.dir.value, new THREE.Vector3(), new THREE.Vector3(0, 1, 0)));
    this.back.copy(this.turn).invert();
  }

  private depthMaterial(lit: THREE.Material): THREE.Material | null {
    if (lit.transparent || lit.side === THREE.BackSide) return null;
    const known = this.depthOf.get(lit);
    if (known) return known;
    let depth: THREE.Material | null = null;
    if (lit instanceof THREE.ShaderMaterial) {
      const u = lit.uniforms;
      // Bodies, structures and street furniture: their own vertex stage (baked, skinned or instanced), nothing to
      // shade. Paving and clipped wall stock stay out: they are what the shadow falls on.
      const furniture = u.kindMask && lit.defines.CLIP === 0 && !lit.defines.PAVING;
      if (u.stageMode || (u.teamColor && u.ledMap)) {
        depth = this.skinnedDepth;
      } else if (u.boneTex && u.baseMap) {
        depth = new THREE.ShaderMaterial({
          uniforms: { boneTex: u.boneTex },
          vertexShader: lit.vertexShader,
          fragmentShader: "void main() { gl_FragColor = vec4(1.0); }",
          side: THREE.DoubleSide,
          colorWrite: false,
        });
        this.ownedDepth.add(depth);
      } else if (furniture) {
        depth = new THREE.ShaderMaterial({
          defines: lit.defines,
          uniforms: lit.uniforms,
          vertexShader: lit.vertexShader,
          fragmentShader: "void main() { gl_FragColor = vec4(1.0); }",
          side: THREE.DoubleSide,
          colorWrite: false,
        });
        this.ownedDepth.add(depth);
      }
    } else if (lit instanceof THREE.MeshStandardMaterial) {
      depth = this.solid;
    }
    if (depth) this.depthOf.set(lit, depth);
    return depth;
  }

  private discover(scene: THREE.Scene): void {
    let write = 0;
    for (let i = 0; i < this.casters.length; i++) {
      const c = this.casters[i];
      if (isAttachedToScene(c.mesh, scene)) this.casters[write++] = c;
    }
    this.casters.length = write;
    scene.traverseVisible(obj => {
      // A mesh marked for the picture only has a reduced twin that casts for it (world/kitVisibility.ts).
      if (!(obj instanceof THREE.Mesh) || this.checked.has(obj) || obj.userData.pictureOnly) return;
      this.checked.add(obj);
      const lit = obj.material as THREE.Material | THREE.Material[];
      const mapped = Array.isArray(lit) ? lit.map(m => this.depthMaterial(m)) : this.depthMaterial(lit);
      if (!mapped || (Array.isArray(mapped) && mapped.some(m => !m))) return;
      const depth = Array.isArray(mapped)
        ? collapseUniformMaterials(mapped as THREE.Material[])
        : mapped;
      obj.layers.enable(CEL_SHADOW_LAYER);
      this.casters.push({ mesh: obj, lit, depth });
    });
  }

  /** Fits the light's box to the part of the road and of what stands on it that the camera sees. */
  private fit(eye: THREE.PerspectiveCamera): void {
    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity, maxZ = -Infinity;
    for (const height of [0, RECEIVER_TOP]) {
      for (const [x, y] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
        this.ray.set(x, y, 0.5).unproject(eye).sub(eye.position).normalize();
        const reach = this.ray.y < -0.02 ? Math.min(140, (height - eye.position.y) / this.ray.y) : 140;
        this.point.copy(eye.position).addScaledVector(this.ray, Math.max(reach, 0)).applyQuaternion(this.back);
        minX = Math.min(minX, this.point.x);
        maxX = Math.max(maxX, this.point.x);
        minY = Math.min(minY, this.point.y);
        maxY = Math.max(maxY, this.point.y);
        maxZ = Math.max(maxZ, this.point.z);
      }
    }
    const side = Math.ceil((Math.max(maxX - minX, maxY - minY) + 2) / SIDE_STEP) * SIDE_STEP;
    const texel = side / RESOLUTION;
    const half = side / 2;
    this.sun.left = -half;
    this.sun.right = half;
    this.sun.top = half;
    this.sun.bottom = -half;
    this.sun.updateProjectionMatrix();
    // Whole texels only: an edge that slides against the texel grid crawls while the camera travels.
    this.sun.position.set(Math.round((minX + maxX) / 2 / texel) * texel, Math.round((minY + maxY) / 2 / texel) * texel, maxZ + LIGHT_DISTANCE)
      .applyQuaternion(this.turn);
    this.sun.quaternion.copy(this.turn);
    this.sun.updateMatrixWorld();
    celShadowUniforms.celShadowView.value.multiplyMatrices(this.sun.projectionMatrix, this.sun.matrixWorldInverse);
    celShadowUniforms.celShadowFit.value.y = texel;
  }

  draw(renderer: THREE.WebGLRenderer, scene: THREE.Scene, eye: THREE.PerspectiveCamera, now: number): void {
    if (now >= this.nextDiscovery) {
      this.nextDiscovery = now + 250;
      this.discover(scene);
    }
    this.fit(eye);
    this.activeSwaps.length = 0;
    for (const c of this.casters) {
      if (!c.mesh.visible) continue;
      c.lit = c.mesh.material;
      c.mesh.material = c.depth;
      this.activeSwaps.push(c);
    }
    const background = scene.background;
    scene.background = null;
    renderer.setRenderTarget(this.target);
    try {
      renderer.render(scene, this.sun);
    } finally {
      scene.background = background;
      for (const c of this.activeSwaps) c.mesh.material = c.lit;
      this.activeSwaps.length = 0;
    }
    celShadowUniforms.celShadowMap.value = this.target.depthTexture as THREE.DepthTexture;
    celShadowUniforms.celShadowFit.value.x = 1;
  }

  dispose(): void {
    if (celShadowUniforms.celShadowMap.value === this.target.depthTexture) {
      celShadowUniforms.celShadowMap.value = NO_MAP;
      celShadowUniforms.celShadowFit.value.x = 0;
    }
    this.solid.dispose();
    this.skinnedDepth.dispose();
    for (const m of this.ownedDepth) m.dispose();
    this.ownedDepth.clear();
    this.target.depthTexture?.dispose();
    this.target.dispose();
  }
}
