import { describe, it } from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { HUSH_VERT, HUSH_FRAG_HEAD } from "../src/game/hushFx/shaderCommon.ts";
import { SUDO_MESH_VERT, SPINNER_FRAG } from "../src/game/sudoFx/shaders.ts";
import { FxMeshEngine } from "../src/game/sudoFx/meshEngine.ts";
import { sortActiveBackToFront, toInstancedFxFragment, toInstancedFxVertex } from "../src/game/sudoFx/instancedShader.ts";

describe("instancedFxShader", () => {
  it("rewrites SUDO_MESH_VERT and HUSH_VERT to use fxModel guarded by USE_INSTANCING", () => {
    for (const src of [SUDO_MESH_VERT, HUSH_VERT]) {
      const out = toInstancedFxVertex(src);
      assert.ok(out.includes("attribute vec3 aFxTeam;"));
      assert.ok(out.includes("mat4 fxModel = modelMatrix * instanceMatrix;"));
      assert.ok(out.includes("fxModel * vec4(position, 1.0)"));
      assert.ok(!out.includes("modelMatrix * vec4(position"));
    }
  });

  it("rewrites declared per-instance uniforms into varyings and ignores missing ones", () => {
    const spinner = toInstancedFxFragment(SPINNER_FRAG);
    assert.ok(spinner.includes("varying vec3 vFxTeam;\n#define uTeam vFxTeam"));
    assert.ok(spinner.includes("varying vec4 vFxParam;\n#define uParam vFxParam"));
    assert.ok(!spinner.includes("uniform vec3 uTeam;"));

    const hush = toInstancedFxFragment(HUSH_FRAG_HEAD);
    assert.ok(hush.includes("#define uExtra vFxExtra"));
    assert.ok(hush.includes("uniform float uTime;"));

    const minimal = toInstancedFxFragment("void main() { gl_FragColor = vec4(1.0); }");
    assert.equal(minimal, "void main() { gl_FragColor = vec4(1.0); }");
  });

  it("sorts active instance indices back-to-front by squared distance", () => {
    const idx = new Int32Array([0, 1, 2, 3]);
    const dist = new Float32Array([10, 40, 25, 40]);
    sortActiveBackToFront(idx, dist, 4);
    assert.deepEqual(Array.from(idx), [1, 3, 2, 0]);
    assert.deepEqual(Array.from(dist), [40, 40, 25, 10]);
  });

  it("culls off-screen FX instances while still expiring them on time", () => {
    const scene = new THREE.Scene();
    const camera = new THREE.PerspectiveCamera(40, 16 / 9, 0.1, 100);
    camera.position.set(0, 20, 16);
    camera.lookAt(0, 0, 0);
    camera.updateMatrixWorld();
    const geo = new THREE.PlaneGeometry(1, 1);
    const engine = new FxMeshEngine<"p">(scene, {
      p: { geometry: geo, fragmentShader: "void main() { gl_FragColor = vec4(1.0); }", count: 4, renderOrder: 9 },
    }, new THREE.Texture());
    const mesh = scene.children[0] as THREE.InstancedMesh;
    engine.emit("p", 10, 1, 200, 0, 200, 0xffffff, 0xffffff, {});
    assert.equal(engine.step(10.2, 1, camera, true), 1);
    assert.equal(mesh.visible, false);
    assert.equal(mesh.count, 0);
    engine.emit("p", 10, 1, 0, 0.5, 0, 0xffffff, 0xffffff, {});
    assert.equal(engine.step(10.3, 1, camera, true), 2);
    assert.equal(mesh.visible, true);
    assert.equal(mesh.count, 1);
    assert.equal(engine.step(11.1, 1, camera, true), 0);
    assert.equal(mesh.visible, false);
    engine.dispose();
  });
});
