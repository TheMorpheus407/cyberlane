// Compiles the effect shaders before the first cast. A program is compiled when it is first drawn, and its
// variant depends on the pass it is drawn in (the game renders into its own HDR target), so compiling ahead with
// `renderer.compile` produced programs the match never used and the first cast of each kind stalled for up to
// 0.2 seconds. Here every material is drawn in the game's own pass during the first frames, on a triangle
// without area, and then taken out again.
import * as THREE from "three";

/** Frames the warm-up meshes stay in the scene; one would do, a few cover a pass that skips its first frames. */
const WARM_FRAMES = 12;

export class ShaderWarmup {
  private readonly meshes: THREE.Mesh[] = [];
  private readonly geometry = new THREE.BufferGeometry();
  private readonly instGeometry = new THREE.InstancedBufferGeometry();
  private frames = 0;

  constructor(scene: THREE.Scene, materials: readonly THREE.Material[]) {
    const pos = new THREE.Float32BufferAttribute(new Float32Array(9), 3);
    const norm = new THREE.Float32BufferAttribute(new Float32Array(9), 3);
    const uv = new THREE.Float32BufferAttribute(new Float32Array(6), 2);
    this.geometry.setAttribute("position", pos);
    this.geometry.setAttribute("normal", norm);
    this.geometry.setAttribute("uv", uv);

    this.instGeometry.setAttribute("position", pos);
    this.instGeometry.setAttribute("normal", norm);
    this.instGeometry.setAttribute("uv", uv);
    this.instGeometry.setAttribute("aFxTeam", new THREE.InstancedBufferAttribute(new Float32Array(3), 3));
    this.instGeometry.setAttribute("aFxAccent", new THREE.InstancedBufferAttribute(new Float32Array(3), 3));
    this.instGeometry.setAttribute("aFxParam", new THREE.InstancedBufferAttribute(new Float32Array(4), 4));
    this.instGeometry.setAttribute("aFxExtra", new THREE.InstancedBufferAttribute(new Float32Array(4), 4));

    const identity = new THREE.Matrix4();
    for (const material of materials) {
      let mesh: THREE.Mesh;
      if (material.userData.instancedFx === true) {
        const inst = new THREE.InstancedMesh(this.instGeometry, material, 1);
        inst.setMatrixAt(0, identity);
        inst.count = 1;
        mesh = inst;
      } else {
        mesh = new THREE.Mesh(this.geometry, material);
      }
      mesh.frustumCulled = false;
      mesh.matrixAutoUpdate = false;
      mesh.updateMatrix();
      scene.add(mesh);
      this.meshes.push(mesh);
    }
  }

  get done(): boolean {
    return this.frames >= WARM_FRAMES;
  }

  /** Call once per frame; removes the warm-up meshes when the programs exist. */
  step(): void {
    if (this.done) return;
    this.frames++;
    if (this.done) this.dispose();
  }

  dispose(): void {
    for (const mesh of this.meshes) {
      mesh.removeFromParent();
      if (mesh instanceof THREE.InstancedMesh) mesh.dispose();
    }
    this.meshes.length = 0;
    this.geometry.dispose();
    this.instGeometry.dispose();
  }
}
