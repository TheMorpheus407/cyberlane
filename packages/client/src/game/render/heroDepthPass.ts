// Lightweight depth-only prepass for opted-in hero figures (layer 3) powering razor-crisp
// screen-space depth-offset rim lighting in both the match renderer (high tier) and close 3D stage.
import * as THREE from "three";
import { createHeroDepthMaterial, type HeroDepthRimUniforms } from "../figureShader.ts";
import { isVisibleInScene } from "./passVisibility.ts";

/** Dedicated Three.js layer enabled ONLY on opted-in hero figure surface meshes (excludes outlines/FX). */
export const HERO_DEPTH_LAYER = 3;

const heroDepthMeshes = new Set<THREE.Mesh>();

/** Enables `HERO_DEPTH_LAYER` on `mesh` and tracks it so `HeroDepthPass` can skip empty passes. */
export function enableHeroDepthLayer(mesh: THREE.Mesh): void {
  mesh.layers.enable(HERO_DEPTH_LAYER);
  heroDepthMeshes.add(mesh);
}

/** Removes a disposed mesh from the `HeroDepthPass` registry. */
export function unregisterHeroDepthMesh(mesh: THREE.Mesh): void {
  heroDepthMeshes.delete(mesh);
}

export class HeroDepthPass {
  private readonly target: THREE.WebGLRenderTarget;
  private readonly depthTex: THREE.DepthTexture;
  private readonly depthMat: THREE.ShaderMaterial;
  private readonly savedMask = new THREE.Layers();
  private readonly scale: number;
  private width = 1;
  private height = 1;

  constructor(scale = 1.0) {
    this.scale = scale;
    this.depthTex = new THREE.DepthTexture(1, 1, THREE.UnsignedIntType);
    this.depthTex.minFilter = THREE.NearestFilter;
    this.depthTex.magFilter = THREE.NearestFilter;
    this.target = new THREE.WebGLRenderTarget(1, 1, {
      depthBuffer: true,
      stencilBuffer: false,
      depthTexture: this.depthTex,
      minFilter: THREE.NearestFilter,
      magFilter: THREE.NearestFilter,
    });
    this.depthMat = createHeroDepthMaterial();
  }

  resize(bufferWidth: number, bufferHeight: number): void {
    const rw = Math.max(1, Math.round(bufferWidth * this.scale));
    const rh = Math.max(1, Math.round(bufferHeight * this.scale));
    if (rw === this.width && rh === this.height) return;
    this.width = rw;
    this.height = rh;
    this.target.setSize(rw, rh);
  }

  /**
   * Renders all meshes on `HERO_DEPTH_LAYER` into the depth texture and populates `uniforms`.
   * Zero world/drone/FX draw calls — typically < 0.1 ms even with 10 hero figures.
   */
  draw(
    renderer: THREE.WebGLRenderer,
    scene: THREE.Scene,
    camera: THREE.PerspectiveCamera,
    uniforms: HeroDepthRimUniforms,
    bufferWidth: number,
    bufferHeight: number,
    rimWidthPx: number,
    rimDepthThresh: number,
  ): void {
    let anyVisible = false;
    for (const mesh of heroDepthMeshes) {
      if (isVisibleInScene(mesh, scene)) {
        anyVisible = true;
        break;
      }
    }
    if (!anyVisible) {
      this.disable(uniforms);
      return;
    }
    this.resize(bufferWidth, bufferHeight);
    const prevTarget = renderer.getRenderTarget();
    const prevOverride = scene.overrideMaterial;
    const prevBg = scene.background;
    this.savedMask.mask = camera.layers.mask;

    camera.layers.set(HERO_DEPTH_LAYER);
    scene.overrideMaterial = this.depthMat;
    scene.background = null;
    renderer.setRenderTarget(this.target);
    renderer.clearDepth();
    renderer.render(scene, camera);

    camera.layers.mask = this.savedMask.mask;
    scene.overrideMaterial = prevOverride;
    scene.background = prevBg;
    renderer.setRenderTarget(prevTarget);

    uniforms.depthMap.value = this.depthTex;
    uniforms.hasDepthRim.value = 1.0;
    uniforms.viewportRes.value.set(Math.max(1, bufferWidth), Math.max(1, bufferHeight));
    uniforms.camNear.value = camera.near;
    uniforms.camFar.value = camera.far;
    uniforms.rimWidthPx.value = rimWidthPx;
    uniforms.rimDepthThresh.value = rimDepthThresh;
  }

  disable(uniforms: HeroDepthRimUniforms): void {
    uniforms.hasDepthRim.value = 0.0;
  }

  dispose(): void {
    this.depthTex.dispose();
    this.target.dispose();
    this.depthMat.dispose();
  }
}
