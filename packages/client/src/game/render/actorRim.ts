// The rim light of everything that fights. Figures, units and structures are drawn once, multisampled, into a
// target that holds their distance from the eye; their shaders then compare each fragment with that distance one
// and two pixels further towards the scene's key light. Where nothing of the fight stands there (or something
// clearly further away) the fragment lies on the lit side of a silhouette and takes a thin light in the colour of
// the key and of the street around it. The target is resolved and read with filtering, so the light has no steps.
// The low tier has no such pass and its shaders are compiled without this code.
import * as THREE from "three";
import { collapseUniformMaterials, isVisibleInScene } from "./passVisibility.ts";

export const ACTOR_LAYER = 4;

const actorMeshes = new Set<THREE.Mesh>();

/** Enables `ACTOR_LAYER` on `mesh` and tracks it so `ActorRim` can swap only live actor meshes without traversing the scene. */
export function enableActorLayer(mesh: THREE.Mesh): void {
  mesh.layers.enable(ACTOR_LAYER);
  actorMeshes.add(mesh);
}

/** Removes a disposed actor mesh from the `ActorRim` registry. */
export function unregisterActorMesh(mesh: THREE.Mesh): void {
  actorMeshes.delete(mesh);
}

const SKINNED_DISTANCE_VERT = /* glsl */ `
  #include <common>
  #include <skinning_pars_vertex>
  void main() {
    #include <skinbase_vertex>
    #include <begin_vertex>
    #include <skinning_vertex>
    gl_Position = projectionMatrix * viewMatrix * modelMatrix * vec4(transformed, 1.0);
  }
`;

const ACTOR_DISTANCE_FRAG = /* glsl */ `
  uniform vec2 actorClip;
  float actorViewZ(float d) {
    return actorClip.x * actorClip.y / (actorClip.y - d * (actorClip.y - actorClip.x));
  }
  void main() {
    gl_FragColor = vec4(vec3(actorViewZ(gl_FragCoord.z) / actorClip.y), 1.0);
  }
`;

/** How far towards the light a fragment looks, in pixels at a frame 900 pixels high. */
export const RIM_WIDTH_PX = 1.8;

export const actorRimUniforms = {
  actorDistance: { value: null as THREE.Texture | null },
  /** 1 / width, 1 / height of the target, the pass (-1 while the target is written, 1 while it can be read, 0 off), rim width in pixels. */
  actorRim: { value: new THREE.Vector4(1, 1, 0, RIM_WIDTH_PX) },
  /** Near and far plane of the eye. */
  actorClip: { value: new THREE.Vector2(0.1, 1000) },
  /** The light of lamps, windows and signs on the ground, baked over the map (set by the world view), and the map's size. */
  streetLight: { value: null as THREE.Texture | null },
  streetSpan: { value: new THREE.Vector2(1, 1) },
};

let passes = 0;

/** Shader defines for a material of an actor: the rim's code only where a pass exists to feed it. */
export function actorRimDefines(): Record<string, number> {
  return passes > 0 ? { ACTOR_RIM: 1 } : {};
}

/** How far towards the light the rim looks in a frame of the given height. */
export function rimWidthPx(frameHeight: number): number {
  return Math.max(1.2, (RIM_WIDTH_PX * frameHeight) / 900);
}

export class ActorRim {
  /** Distances need more than eight bits: the pass exists only where half-float targets do. */
  private readonly target: THREE.WebGLRenderTarget;
  private readonly layers = new THREE.Layers();
  private readonly far = new THREE.Color(1, 1, 1);
  private readonly clear = new THREE.Color();
  private readonly skinnedFront: THREE.ShaderMaterial;
  private readonly skinnedDouble: THREE.ShaderMaterial;
  private readonly unitDistanceOf = new WeakMap<THREE.Material, THREE.ShaderMaterial>();
  private readonly unitDistanceOwned: THREE.ShaderMaterial[] = [];
  private readonly activeSwaps: { mesh: THREE.Mesh; lit: THREE.Material | THREE.Material[] }[] = [];
  private readonly mappedScratch: THREE.Material[] = [];

  constructor() {
    this.target = new THREE.WebGLRenderTarget(1, 1, {
      type: THREE.HalfFloatType,
      colorSpace: THREE.LinearSRGBColorSpace,
      samples: 4,
      stencilBuffer: false,
      minFilter: THREE.LinearFilter,
      magFilter: THREE.LinearFilter,
    });
    this.skinnedFront = new THREE.ShaderMaterial({
      uniforms: { actorClip: actorRimUniforms.actorClip },
      vertexShader: SKINNED_DISTANCE_VERT,
      fragmentShader: ACTOR_DISTANCE_FRAG,
      side: THREE.FrontSide,
    });
    this.skinnedDouble = new THREE.ShaderMaterial({
      uniforms: { actorClip: actorRimUniforms.actorClip },
      vertexShader: SKINNED_DISTANCE_VERT,
      fragmentShader: ACTOR_DISTANCE_FRAG,
      side: THREE.DoubleSide,
    });
    this.layers.set(ACTOR_LAYER);
    passes++;
  }

  private distanceMaterial(lit: THREE.Material, isSkinned: boolean): THREE.Material | null {
    if (!(lit instanceof THREE.ShaderMaterial)) return null;
    if (!lit.fragmentShader.includes("ACTOR_DISTANCE_OUT")) return null;
    if (lit.uniforms.boneTex) {
      let dist = this.unitDistanceOf.get(lit);
      if (!dist) {
        dist = new THREE.ShaderMaterial({
          uniforms: { boneTex: lit.uniforms.boneTex, actorClip: actorRimUniforms.actorClip },
          vertexShader: lit.vertexShader,
          fragmentShader: ACTOR_DISTANCE_FRAG,
          side: lit.side,
        });
        this.unitDistanceOf.set(lit, dist);
        this.unitDistanceOwned.push(dist);
      }
      return dist;
    }
    if (isSkinned || lit.vertexShader.includes("#include <skinning_vertex>")) {
      return lit.side === THREE.DoubleSide ? this.skinnedDouble : this.skinnedFront;
    }
    return null;
  }

  resize(w: number, h: number): void {
    const rw = Math.max(1, Math.round(w));
    const rh = Math.max(1, Math.round(h));
    this.target.setSize(rw, rh);
    actorRimUniforms.actorRim.value.set(1 / rw, 1 / rh, actorRimUniforms.actorRim.value.z, rimWidthPx(rh));
  }

  draw(renderer: THREE.WebGLRenderer, scene: THREE.Scene, eye: THREE.PerspectiveCamera): void {
    let anyVisible = false;
    this.activeSwaps.length = 0;
    for (const mesh of actorMeshes) {
      if (!isVisibleInScene(mesh, scene)) continue;
      anyVisible = true;
      const lit = mesh.material;
      const isSkinned = (mesh as THREE.SkinnedMesh).isSkinnedMesh === true;
      if (Array.isArray(lit)) {
        let same: THREE.Material | null = null;
        let allSame = lit.length > 0;
        let anyChanged = false;
        this.mappedScratch.length = 0;
        for (let i = 0; i < lit.length; i++) {
          const orig = lit[i];
          const dist = this.distanceMaterial(orig, isSkinned) ?? orig;
          if (dist !== orig) anyChanged = true;
          if (i === 0) same = dist;
          else if (dist !== same) allSame = false;
          this.mappedScratch.push(dist);
        }
        if (anyChanged) {
          this.activeSwaps.push({ mesh, lit });
          mesh.material = allSame && same ? same : collapseUniformMaterials(this.mappedScratch);
        }
      } else {
        const dist = this.distanceMaterial(lit, isSkinned);
        if (dist) {
          this.activeSwaps.push({ mesh, lit });
          mesh.material = dist;
        }
      }
    }
    if (!anyVisible) {
      actorRimUniforms.actorDistance.value = null;
      actorRimUniforms.actorRim.value.z = 0;
      return;
    }
    // The actors' own shaders read this target: it must not be bound while it is being written.
    actorRimUniforms.actorDistance.value = null;
    actorRimUniforms.actorRim.value.z = -1;
    actorRimUniforms.actorClip.value.set(eye.near, eye.far);
    const previous = renderer.getRenderTarget();
    const mask = eye.layers.mask;
    const background = scene.background;
    const alpha = renderer.getClearAlpha();
    renderer.getClearColor(this.clear);
    eye.layers.mask = this.layers.mask;
    scene.background = null;
    renderer.setClearColor(this.far, 1);
    renderer.setRenderTarget(this.target);
    try {
      renderer.render(scene, eye);
    } finally {
      for (const s of this.activeSwaps) s.mesh.material = s.lit;
      this.activeSwaps.length = 0;
      renderer.setRenderTarget(previous);
      renderer.setClearColor(this.clear, alpha);
      scene.background = background;
      eye.layers.mask = mask;
    }
    actorRimUniforms.actorDistance.value = this.target.texture;
    actorRimUniforms.actorRim.value.z = 1;
  }

  dispose(): void {
    passes--;
    if (actorRimUniforms.actorDistance.value === this.target.texture) {
      actorRimUniforms.actorDistance.value = null;
      actorRimUniforms.actorRim.value.z = 0;
    }
    this.skinnedFront.dispose();
    this.skinnedDouble.dispose();
    for (const m of this.unitDistanceOwned) m.dispose();
    this.unitDistanceOwned.length = 0;
    this.target.dispose();
  }
}

/**
 * For an actor's fragment shader. `ACTOR_DISTANCE_OUT` goes first in `main`: in the actors' own pass the fragment
 * writes its distance and nothing else. `actorRimLight(key, base, lit, world)` is the light to add to a fragment
 * whose surface colour is `base` and whose shaded colour so far is `lit`, with `key` the direction to the key light:
 * strongest on dark surfaces, nothing on surfaces that are bright already (lit hair, white sleeves).
 * `actorStreetLight(world)` is what the street's lamps and windows add at a body's feet; multiply by the surface colour.
 */
export const ACTOR_RIM_GLSL = /* glsl */ `
  #ifdef ACTOR_RIM
    uniform sampler2D actorDistance;
    uniform vec4 actorRim;
    uniform vec2 actorClip;
    uniform sampler2D streetLight;
    uniform vec2 streetSpan;
    float actorViewZ(float d) {
      return actorClip.x * actorClip.y / (actorClip.y - d * (actorClip.y - actorClip.x));
    }
    #define ACTOR_DISTANCE_OUT if (actorRim.z < -0.5) { gl_FragColor = vec4(vec3(actorViewZ(gl_FragCoord.z) / actorClip.y), 1.0); return; }
    vec3 actorStreet(vec3 world) {
      vec3 light = texture2D(streetLight, world.xz / streetSpan).rgb;
      return light / (vec3(1.0) + light);
    }
    vec3 actorStreetLight(vec3 world) {
      if (actorRim.z < 0.5) return vec3(0.0);
      return actorStreet(world) * mix(1.0, 0.45, smoothstep(0.2, 2.2, world.y));
    }
    float actorOpen(vec2 at, float self) {
      float there = texture2D(actorDistance, at * actorRim.xy).r * actorClip.y;
      return smoothstep(0.16, 0.5, there - self);
    }
    vec3 actorRimLight(vec3 key, vec3 base, vec3 lit, vec3 world) {
      if (actorRim.z < 0.5 || cameraPosition.y < 0.0) return vec3(0.0);
      vec2 towards = (viewMatrix * vec4(key, 0.0)).xy;
      float lean = length(towards);
      if (lean < 1e-3) return vec3(0.0);
      towards /= lean;
      vec2 left = mat2(0.766, 0.643, -0.643, 0.766) * towards;
      vec2 right = mat2(0.766, -0.643, 0.643, 0.766) * towards;
      float self = actorViewZ(gl_FragCoord.z);
      float near = max(actorOpen(gl_FragCoord.xy + towards * actorRim.w * 0.5, self),
        max(actorOpen(gl_FragCoord.xy + left * actorRim.w * 0.5, self), actorOpen(gl_FragCoord.xy + right * actorRim.w * 0.5, self)));
      float wide = max(actorOpen(gl_FragCoord.xy + towards * actorRim.w, self),
        max(actorOpen(gl_FragCoord.xy + left * actorRim.w, self), actorOpen(gl_FragCoord.xy + right * actorRim.w, self)));
      float edge = near * 0.6 + wide * 0.4;
      // The key's own warm white, drawn towards the colour of the street's light where the body stands in it.
      vec3 street = actorStreet(world);
      float reach = max(street.r, max(street.g, street.b));
      vec3 tint = mix(vec3(1.0, 0.9, 0.74), street / max(reach, 1e-3), smoothstep(0.05, 0.4, reach) * 0.6);
      float bright = dot(lit, vec3(0.2126, 0.7152, 0.0722));
      return (base * 0.55 + vec3(0.2)) * tint * edge * 0.8 * (1.0 - smoothstep(0.4, 0.95, bright));
    }
  #else
    #define ACTOR_DISTANCE_OUT
    vec3 actorStreetLight(vec3 world) { return vec3(0.0); }
    vec3 actorRimLight(vec3 key, vec3 base, vec3 lit, vec3 world) { return vec3(0.0); }
  #endif
`;
