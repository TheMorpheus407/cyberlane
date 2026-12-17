// Captures a single-frame frozen pose snapshot directly from an Operative's real rigged Higgsfield SkinnedMesh
// into a pooled translucent holographic afterimage mesh (zero primitive geometry, exact cat-ear & tail silhouette!).
import * as THREE from "three";
import { CLOCK_SLACK } from "./fxKit.ts";
import { GHOST_FRAG, SUDO_MESH_VERT } from "./shaders.ts";

const MAX_GHOSTS = 3;
const MAX_VERTS_PER_GHOST = 141000;

interface GhostSlot {
  active: boolean;
  mesh: THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial>;
  posAttr: THREE.BufferAttribute;
  norAttr: THREE.BufferAttribute;
  posArr: Float32Array;
  norArr: Float32Array;
  born: number;
  life: number;
  hdr: number;
}

export class HologramGhostPool {
  private readonly slots: GhostSlot[];
  private cursor = 0;
  private readonly vPos = new THREE.Vector3();
  private readonly vNor = new THREE.Vector3();
  private readonly mNor = new THREE.Matrix3();
  private readonly cTeam = new THREE.Color();
  private readonly cAccent = new THREE.Color();

  /** `fragmentShader` draws the frozen pose; another figure's kit passes its own look and a smaller pool. */
  constructor(scene: THREE.Scene, fragmentShader: string = GHOST_FRAG, count: number = MAX_GHOSTS) {
    this.slots = Array.from({ length: count }, () => {
      const posArr = new Float32Array(MAX_VERTS_PER_GHOST * 3);
      const norArr = new Float32Array(MAX_VERTS_PER_GHOST * 3);
      const uvArr = new Float32Array(MAX_VERTS_PER_GHOST * 2);
      const geo = new THREE.BufferGeometry();
      const posAttr = new THREE.BufferAttribute(posArr, 3);
      const norAttr = new THREE.BufferAttribute(norArr, 3);
      posAttr.setUsage(THREE.DynamicDrawUsage);
      norAttr.setUsage(THREE.DynamicDrawUsage);
      geo.setAttribute("position", posAttr);
      geo.setAttribute("normal", norAttr);
      geo.setAttribute("uv", new THREE.BufferAttribute(uvArr, 2));
      geo.setDrawRange(0, 0);

      const mat = new THREE.ShaderMaterial({
        uniforms: {
          uTeam: { value: new THREE.Color(0xff4f9a) },
          uAccent: { value: new THREE.Color(0xffb482) },
          uParam: { value: new THREE.Vector4(0, 1.9, 0, 0) },
          uTime: { value: 0 },
        },
        vertexShader: SUDO_MESH_VERT,
        fragmentShader,
        transparent: true,
        depthWrite: false,
        blending: THREE.CustomBlending,
        blendEquation: THREE.AddEquation,
        blendSrc: THREE.OneFactor,
        blendDst: THREE.OneMinusSrcAlphaFactor,
        side: THREE.FrontSide,
      });
      const mesh = new THREE.Mesh(geo, mat);
      mesh.visible = false;
      mesh.frustumCulled = false;
      mesh.renderOrder = 8.4;
      scene.add(mesh);
      return { active: false, mesh, posAttr, norAttr, posArr, norArr, born: 0, life: 0.42, hdr: 1.9 };
    });
  }

  /**
   * Freezes the current world-space pose of a real rigged figure object (e.g. SUDO's Higgsfield GLB)
   * into one pooled hologram mesh at the exact moment she launches her Dash.
   */
  capture(now: number, sourceRoot: THREE.Object3D | null | undefined, teamHex: number, accentHex: number, life = 0.42, hdr = 1.85): boolean {
    if (!sourceRoot) return false;
    sourceRoot.updateMatrixWorld(true);

    const slot = this.slots[this.cursor++ % this.slots.length];
    const posArr = slot.posArr;
    const norArr = slot.norArr;
    let outVerts = 0;

    // Collect only primary front-facing SkinnedMeshes (skip BackSide outline hulls and transparent contact shadows).
    const skinned: THREE.SkinnedMesh[] = [];
    sourceRoot.traverse((obj) => {
      if (!(obj instanceof THREE.SkinnedMesh) || !obj.visible) return;
      const mat = Array.isArray(obj.material) ? obj.material[0] : obj.material;
      if (!mat || mat.side === THREE.BackSide || mat.transparent) return;
      skinned.push(obj);
    });
    if (skinned.length === 0) return false;

    // Stride triangles gracefully if a high-poly mesh exceeds the ghost vertex cap, keeping full silhouette fidelity.
    let totalTris = 0;
    for (const sm of skinned) {
      const idx = sm.geometry.index;
      totalTris += idx ? Math.floor(idx.count / 3) : Math.floor(sm.geometry.attributes.position.count / 3);
    }
    const maxTris = Math.floor(MAX_VERTS_PER_GHOST / 3);
    const triStride = Math.max(1, Math.ceil(totalTris / maxTris));

    for (const sm of skinned) {
      sm.skeleton?.update();
      const geo = sm.geometry;
      const pAttr = geo.attributes.position as THREE.BufferAttribute | undefined;
      if (!pAttr) continue;
      const nAttr = (geo.attributes.normal ?? geo.attributes.toonNormal) as THREE.BufferAttribute | undefined;
      const idxAttr = geo.index;
      const triCount = idxAttr ? Math.floor(idxAttr.count / 3) : Math.floor(pAttr.count / 3);
      this.mNor.getNormalMatrix(sm.matrixWorld);

      for (let t = 0; t < triCount && outVerts + 3 <= MAX_VERTS_PER_GHOST; t += triStride) {
        const i0 = idxAttr ? idxAttr.getX(t * 3) : t * 3;
        const i1 = idxAttr ? idxAttr.getX(t * 3 + 1) : t * 3 + 1;
        const i2 = idxAttr ? idxAttr.getX(t * 3 + 2) : t * 3 + 2;
        const triIdx = [i0, i1, i2];
        for (let k = 0; k < 3; k++) {
          const vi = triIdx[k];
          this.vPos.fromBufferAttribute(pAttr, vi);
          sm.applyBoneTransform(vi, this.vPos);
          this.vPos.applyMatrix4(sm.matrixWorld);
          posArr[outVerts * 3] = this.vPos.x;
          posArr[outVerts * 3 + 1] = this.vPos.y;
          posArr[outVerts * 3 + 2] = this.vPos.z;

          if (nAttr) {
            this.vNor.fromBufferAttribute(nAttr, vi).applyMatrix3(this.mNor).normalize();
          } else {
            this.vNor.set(0, 1, 0);
          }
          norArr[outVerts * 3] = this.vNor.x;
          norArr[outVerts * 3 + 1] = this.vNor.y;
          norArr[outVerts * 3 + 2] = this.vNor.z;
          outVerts++;
        }
      }
    }

    if (outVerts < 3) return false;
    slot.posAttr.clearUpdateRanges();
    slot.posAttr.addUpdateRange(0, outVerts * 3);
    slot.posAttr.needsUpdate = true;
    slot.norAttr.clearUpdateRanges();
    slot.norAttr.addUpdateRange(0, outVerts * 3);
    slot.norAttr.needsUpdate = true;
    slot.mesh.geometry.setDrawRange(0, outVerts);

    this.cTeam.setHex(teamHex);
    this.cAccent.setHex(accentHex);
    slot.mesh.material.uniforms.uTeam.value.copy(this.cTeam);
    slot.mesh.material.uniforms.uAccent.value.copy(this.cAccent);
    slot.born = now;
    slot.life = life;
    slot.hdr = hdr;
    slot.active = true;
    slot.mesh.visible = true;
    return true;
  }

  update(now: number): void {
    const tWrap = now % 600;
    for (const s of this.slots) {
      if (!s.active) continue;
      const age = (now - s.born) / s.life;
      if (age >= 1 || now - s.born < -CLOCK_SLACK) {
        s.active = false;
        s.mesh.visible = false;
        continue;
      }
      s.mesh.material.uniforms.uTime.value = tWrap;
      s.mesh.material.uniforms.uParam.value.set(Math.max(0, age), s.hdr, 0, 0);
    }
  }

  /** Exposes one pooled hologram mesh for upfront WebGL shader warm-up (zero first-dash stutter). */
  /** The afterimage material, for the shader warm-up. */
  get material(): THREE.Material {
    return this.slots[0].mesh.material;
  }

  clear(): void {
    for (const s of this.slots) {
      s.active = false;
      s.mesh.visible = false;
    }
  }

  dispose(): void {
    for (const s of this.slots) {
      s.mesh.removeFromParent();
      s.mesh.geometry.dispose();
      s.mesh.material.dispose();
    }
  }
}
