import * as THREE from "three";
import { coreDepthWindow, type ProjectedBody } from "./vfxCoreWindow.ts";

export const coreUniforms = {
  bodyDepth: { value: null as THREE.DepthTexture | null },
  bodyColor: { value: null as THREE.Texture | null },
  depthOrigin: { value: new THREE.Vector2() },
  depthSize: { value: new THREE.Vector2(1, 1) },
  edgeWidth: { value: 2 },
  bodyHoles: { value: 0 },
  maskReady: { value: false },
};

interface Subject extends ProjectedBody {
  body: THREE.Object3D;
}

export class CoreOcclusion {
  private readonly target = new THREE.WebGLRenderTarget(1, 1, {
    depthTexture: new THREE.DepthTexture(1, 1),
    minFilter: THREE.NearestFilter,
    magFilter: THREE.NearestFilter,
  });
  private readonly clearCol = new THREE.Color();
  private readonly subjects: Subject[] = [];

  reset(): void {
    this.subjects.length = 0;
    coreUniforms.bodyHoles.value = 0;
    coreUniforms.maskReady.value = false;
  }

  add(body: THREE.Object3D, index: number, x: number, y: number, radius: number): void {
    coreUniforms.bodyHoles.value |= 1 << index;
    this.subjects.push({ body, x, y, radius });
  }

  draw(renderer: THREE.WebGLRenderer, eye: THREE.Camera): void {
    if (this.subjects.length === 0) return;
    const { width, height } = renderer.domElement;
    const crop = coreDepthWindow(this.subjects, width, height);
    if (!crop) return;
    // High-water-mark sizing avoids destroying and reallocating the GPU FBO/textures as fighters move.
    const capW = Math.ceil(width / 64) * 64;
    const capH = Math.ceil(height / 64) * 64;
    const wantW = this.target.width > capW ? crop.width : Math.max(this.target.width, crop.width);
    const wantH = this.target.height > capH ? crop.height : Math.max(this.target.height, crop.height);
    if (this.target.width !== wantW || this.target.height !== wantH) {
      this.target.setSize(wantW, wantH);
    }
    this.target.viewport.set(-crop.left, -crop.bottom, width, height);
    this.target.scissor.set(0, 0, crop.width, crop.height);
    this.target.scissorTest = true;
    const previous = renderer.getRenderTarget();
    const clear = renderer.autoClear;
    const prevAlpha = renderer.getClearAlpha();
    renderer.getClearColor(this.clearCol);
    renderer.setRenderTarget(this.target);
    renderer.autoClear = false;
    renderer.setClearColor(0x000000, 0);
    renderer.clear(true, true, false);
    // Reuse the meshes' own pose, detail level and depth writes; captures both exact body depth and colour for X-ray tinting.
    // The frame has placed every body before its passes: drawing one here must not compute its bones' matrices again.
    for (const { body } of this.subjects) {
      const auto = body.matrixWorldAutoUpdate;
      body.matrixWorldAutoUpdate = false;
      renderer.render(body, eye);
      body.matrixWorldAutoUpdate = auto;
    }
    renderer.setClearColor(this.clearCol, prevAlpha);
    renderer.autoClear = clear;
    renderer.setRenderTarget(previous);
    coreUniforms.bodyDepth.value = this.target.depthTexture;
    coreUniforms.bodyColor.value = this.target.texture;
    coreUniforms.depthOrigin.value.set(crop.left, crop.bottom);
    coreUniforms.depthSize.value.set(crop.width, crop.height);
    coreUniforms.edgeWidth.value = 2 * renderer.getPixelRatio();
    coreUniforms.maskReady.value = true;
  }

  dispose(): void {
    this.reset();
    coreUniforms.bodyDepth.value = null;
    coreUniforms.bodyColor.value = null;
    this.target.dispose();
  }
}
