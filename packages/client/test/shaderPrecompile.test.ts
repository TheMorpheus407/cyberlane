import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { compileWithTarget, type PrecompileRenderer } from "../src/game/render/shaderPrecompile.ts";
import { StreetBloom } from "../src/game/render/streetBloom.ts";
import { RoughReflection } from "../src/game/render/roughReflection.ts";
import { BarLayer } from "../src/game/bars.ts";

interface CompileCall {
  root: THREE.Object3D;
  target: THREE.WebGLRenderTarget | null;
  targetScene: THREE.Scene | null | undefined;
  colorSpace: string;
}

function makeFakeRenderer(initialTarget: THREE.WebGLRenderTarget | null = null): {
  renderer: PrecompileRenderer;
  calls: CompileCall[];
  current: () => THREE.WebGLRenderTarget | null;
} {
  let bound = initialTarget;
  const calls: CompileCall[] = [];
  const renderer: PrecompileRenderer = {
    getRenderTarget: () => bound,
    setRenderTarget: (t) => {
      bound = t;
    },
    compile: (root, _camera, targetScene) => {
      calls.push({
        root,
        target: bound,
        targetScene,
        colorSpace: bound ? bound.texture.colorSpace : "screen",
      });
      return new Set<THREE.Material>();
    },
  };
  return { renderer, calls, current: () => bound };
}

describe("shaderPrecompile", () => {
  it("binds the requested target during compile and always restores the previous target", () => {
    const initial = new THREE.WebGLRenderTarget(4, 4, { colorSpace: THREE.SRGBColorSpace });
    const hdr = new THREE.WebGLRenderTarget(4, 4, { colorSpace: THREE.LinearSRGBColorSpace });
    const fake = makeFakeRenderer(initial);
    const scene = new THREE.Scene();
    const sub = new THREE.Group();
    const camera = new THREE.PerspectiveCamera();

    compileWithTarget(fake.renderer, sub, camera, hdr, scene);
    assert.equal(fake.calls.length, 1);
    assert.equal(fake.calls[0].target, hdr);
    assert.equal(fake.calls[0].targetScene, scene);
    assert.equal(fake.calls[0].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.current(), initial);

    const throwing: PrecompileRenderer = {
      getRenderTarget: fake.renderer.getRenderTarget,
      setRenderTarget: fake.renderer.setRenderTarget,
      compile: () => {
        throw new Error("boom");
      },
    };
    assert.throws(() => compileWithTarget(throwing, sub, camera, hdr, scene), /boom/);
    assert.equal(fake.current(), initial);
    initial.dispose();
    hdr.dispose();
  });

  it("precompiles StreetBloom passes against linear mip targets and screen composite target", () => {
    const bloom = new StreetBloom({ quality: "high", hdr: true });
    const fake = makeFakeRenderer(null);
    bloom.precompile(fake.renderer);
    assert.equal(fake.calls.length, 4);
    assert.equal(fake.calls[0].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.calls[1].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.calls[2].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.calls[3].target, null);
    assert.equal(fake.current(), null);
    bloom.dispose();
  });

  it("precompiles RoughReflection and BarLayer against their exact render targets", () => {
    const rough = new RoughReflection(8, 8, THREE.HalfFloatType);
    const bars = new BarLayer();
    const initial = new THREE.WebGLRenderTarget(4, 4);
    const fake = makeFakeRenderer(initial);

    rough.precompile(fake.renderer);
    bars.precompile(fake.renderer, new THREE.PerspectiveCamera());

    assert.equal(fake.calls.length, 3);
    assert.equal(fake.calls[0].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.calls[1].colorSpace, THREE.LinearSRGBColorSpace);
    assert.equal(fake.calls[2].target, null);
    assert.equal(fake.current(), initial);

    rough.dispose();
    bars.dispose();
    initial.dispose();
  });
});
