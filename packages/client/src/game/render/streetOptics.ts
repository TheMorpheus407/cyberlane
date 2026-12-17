// The planar mirror of the wet road and the cast shadow pass. The scene's lit architecture, signs, lamps and structure
// lights are drawn from a camera mirrored below the road plane into a linear HDR target with depth; unlit walls
// are drawn too, as occluders, so that light never reaches the road through a barrier.
import * as THREE from "three";
import type { WorldQuality } from "./quality.ts";
import { CelShadow } from "./celShadow.ts";
import { RoughReflection } from "./roughReflection.ts";
import type { PrecompileRenderer } from "./shaderPrecompile.ts";

export const OPTICS_LAYER = 2;
export const opticsUniforms = {
  mirrorView: { value: new THREE.Matrix4() },
  eyeViewProj: { value: new THREE.Matrix4() },
  mirrorMap: { value: null as THREE.Texture | null },
  mirrorRough: { value: null as THREE.Texture | null },
  hasMirror: { value: 0 },
};

export class StreetOptics {
  private readonly target: THREE.WebGLRenderTarget;
  private readonly rough: RoughReflection;
  private readonly camera = new THREE.PerspectiveCamera();
  private readonly clear = new THREE.Color();
  private readonly direction = new THREE.Vector3();
  private readonly checked = new WeakSet<THREE.Object3D>();
  private readonly maxW: number;
  private readonly maxH: number;
  private nextDiscovery = 0;
  private readonly lastEye = new THREE.Vector3(NaN, NaN, NaN);
  private frame = 0;
  private readonly shadow: CelShadow | null;
  private readonly darkened: { light: THREE.Light; intensity: number }[] = [];

  constructor(quality: WorldQuality = "high", hdr = true) {
    this.maxW = quality === "high" ? 1600 : 800;
    this.maxH = quality === "high" ? 900 : 450;
    const type = hdr ? THREE.HalfFloatType : THREE.UnsignedByteType;
    this.target = new THREE.WebGLRenderTarget(this.maxW, this.maxH, {
      type,
      colorSpace: THREE.LinearSRGBColorSpace,
      minFilter: THREE.LinearMipmapLinearFilter,
      magFilter: THREE.LinearFilter,
    });
    this.target.texture.generateMipmaps = true;
    this.target.depthTexture = new THREE.DepthTexture(this.maxW, this.maxH);
    this.rough = new RoughReflection(this.maxW, this.maxH, type);
    this.camera.layers.set(OPTICS_LAYER);
    this.shadow = quality === "high" ? new CelShadow() : null;
  }

  /** Precompiles the wet-road streak post-passes behind the loading screen. */
  precompile(renderer: PrecompileRenderer): void {
    this.rough.precompile(renderer);
  }

  /** Lights that reach every pass but were never seen in the mirror: it draws with them dark. */
  darkInMirror(lights: readonly THREE.Light[]): void {
    for (const light of lights) this.darkened.push({ light, intensity: 0 });
  }

  resize(w: number, h: number): void {
    const scale = Math.min(1, this.maxW / Math.max(1, w), this.maxH / Math.max(1, h));
    const rw = Math.max(256, Math.round(w * scale));
    const rh = Math.max(144, Math.round(h * scale));
    if (this.target.width === rw && this.target.height === rh) return;
    this.target.setSize(rw, rh);
    this.rough.setSize(rw, rh);
  }

  /**
   * While the camera travels the mirror is redrawn every frame (a reflection that lags the camera swims against the
   * road) and the unit shadow every third (up to two frames old); while it rests the two take turns (one frame
   * old). Drawing both every frame cost the ten-figure frame its 60 FPS on the CPU.
   */
  draw(renderer: THREE.WebGLRenderer, scene: THREE.Scene, eye: THREE.PerspectiveCamera, now: number): void {
    if (now >= this.nextDiscovery) {
      this.nextDiscovery = now + 250;
      scene.traverseVisible(obj => {
        if (!(obj instanceof THREE.Mesh) || this.checked.has(obj)) return;
        this.checked.add(obj);
        const m = obj.material;
        if (!(m instanceof THREE.ShaderMaterial) || m.side === THREE.BackSide) return;
        // Units stay out of the mirror (a figure's image on the road competes with the figure); structures show the
        // mirror their team lights near the foot, as the build does.
        if (!(obj instanceof THREE.SkinnedMesh) && !m.uniforms.boneTex && m.uniforms.teamColor && m.uniforms.ledMap) obj.layers.enable(OPTICS_LAYER);
      });
    }

    const travelling = Number.isNaN(this.lastEye.x) || eye.position.distanceToSquared(this.lastEye) > 1e-6;
    this.lastEye.copy(eye.position);
    this.frame++;
    const previous = renderer.getRenderTarget();
    const shadowTurn = travelling ? this.frame % 3 === 0 : this.frame % 2 === 0;
    if (shadowTurn || !opticsUniforms.hasMirror.value) this.shadow?.draw(renderer, scene, eye, now);
    if (!travelling && shadowTurn && this.shadow && opticsUniforms.hasMirror.value) {
      renderer.setRenderTarget(previous);
      return;
    }

    const mirror = this.camera;
    mirror.projectionMatrix.copy(eye.projectionMatrix);
    mirror.position.copy(eye.position);
    mirror.position.y *= -1;
    eye.getWorldDirection(this.direction);
    this.direction.y *= -1;
    mirror.up.set(0, -1, 0);
    mirror.lookAt(this.direction.add(mirror.position));
    mirror.updateMatrixWorld();
    opticsUniforms.mirrorView.value.multiplyMatrices(mirror.projectionMatrix, mirror.matrixWorldInverse);
    opticsUniforms.eyeViewProj.value.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);

    const background = scene.background;
    scene.background = null;
    renderer.setRenderTarget(this.target);
    const alpha = renderer.getClearAlpha();
    renderer.getClearColor(this.clear);
    renderer.setClearColor(0, 0);
    for (const d of this.darkened) {
      d.intensity = d.light.intensity;
      d.light.intensity = 0;
    }
    renderer.render(scene, mirror);
    for (const d of this.darkened) d.light.intensity = d.intensity;
    this.rough.draw(renderer, this.target, opticsUniforms.mirrorView.value, mirror.position);
    renderer.setClearColor(this.clear, alpha);
    renderer.setRenderTarget(previous);
    scene.background = background;
    opticsUniforms.mirrorMap.value = this.target.texture;
    opticsUniforms.mirrorRough.value = this.rough.texture;
    opticsUniforms.hasMirror.value = 1;
  }

  dispose(): void {
    if (opticsUniforms.mirrorMap.value === this.target.texture) {
      opticsUniforms.mirrorMap.value = null;
      opticsUniforms.mirrorRough.value = null;
      opticsUniforms.hasMirror.value = 0;
    }
    this.shadow?.dispose();
    this.target.depthTexture?.dispose();
    this.target.dispose();
    this.rough.dispose();
  }
}
