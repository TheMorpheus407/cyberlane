// Pooled effect meshes: a fixed number of slots per named shape, rendered through one InstancedMesh
// per pool instead of individual scene nodes. Nothing is allocated after construction.
import * as THREE from "three";
import { figureWindowUniforms } from "./figureWindow.ts";
import { CLOCK_SLACK } from "./fxKit.ts";
import type { FxMeshConfig } from "./fxKit.ts";
import { sortActiveBackToFront, toInstancedFxFragment, toInstancedFxVertex } from "./instancedShader.ts";
import { SUDO_MESH_VERT } from "./shaders.ts";

/** Per-instance interleaved floats: aFxTeam(3) + aFxAccent(3) + aFxParam(4) + aFxExtra(4). */
const FX_STRIDE = 14;

export interface FxPoolSpec {
  geometry: THREE.BufferGeometry;
  fragmentShader: string;
  /** A shape that needs more than `SUDO_MESH_VERT` hands on brings its own vertex stage (same varyings). */
  vertexShader?: string;
  count: number;
  renderOrder: number;
  /** Binds the flow texture as `uNoise`. */
  noise?: boolean;
  /** A ground decal: `uParam.w` carries a fade over its life instead of the config's `p3`. */
  groundFade?: boolean;
}

/** World position of a named point of a unit; false when the unit or the point is not there. */
export type FxAnchor = (unitId: number, key: string, out: THREE.Vector3) => boolean;

interface MeshAnim {
  active: boolean;
  born: number;
  life: number;
  x: number; y: number; z: number;
  vx: number; vy: number; vz: number;
  sx0: number; sy0: number; sz0: number;
  sx1: number; sy1: number; sz1: number;
  rx: number; ry: number; rz: number;
  vrx: number; vry: number; vrz: number;
  p1: number; p2: number; p3: number;
  ex0: number; ex1: number; ex2: number; ex3: number;
  easePower: number;
  /** A slot with a tag is found again and updated in place; it expires `life` after its last update. */
  tag: number;
  anchorUnit: number;
  anchorKey: string;
  ax: number; ay: number; az: number;
  aims: boolean;
  aimX: number; aimY: number; aimZ: number;
  billboard: boolean;
  teamR: number; teamG: number; teamB: number;
  accR: number; accG: number; accB: number;
  curX: number; curY: number; curZ: number;
  curSx: number; curSy: number; curSz: number;
  curT: number; curElapsed: number;
}

interface PoolState {
  slots: MeshAnim[];
  groundFade: boolean;
  activeCount: number;
  mesh: THREE.InstancedMesh<THREE.InstancedBufferGeometry, THREE.ShaderMaterial>;
  geo: THREE.InstancedBufferGeometry;
  material: THREE.ShaderMaterial;
  dataBuf: THREE.InstancedInterleavedBuffer;
  activeIdx: Int32Array;
  activeDist: Float32Array;
}

function makeSlot(): MeshAnim {
  return {
    active: false, born: 0, life: 0.4,
    x: 0, y: 0, z: 0, vx: 0, vy: 0, vz: 0,
    sx0: 1, sy0: 1, sz0: 1, sx1: 1, sy1: 1, sz1: 1,
    rx: 0, ry: 0, rz: 0, vrx: 0, vry: 0, vrz: 0,
    p1: 0, p2: 1.5, p3: 0, ex0: 0, ex1: 0, ex2: 0, ex3: 0,
    easePower: 2.2, tag: 0, anchorUnit: -1, anchorKey: "",
    ax: 0, ay: 0, az: 0, aims: false, aimX: 0, aimY: 0, aimZ: 0, billboard: false,
    teamR: 1, teamG: 1, teamB: 1, accR: 1, accG: 1, accB: 1,
    curX: 0, curY: 0, curZ: 0, curSx: 1, curSy: 1, curSz: 1, curT: 0, curElapsed: 0,
  };
}

function allocFrom(pool: PoolState, tag: number): MeshAnim {
  const slots = pool.slots;
  if (tag !== 0) {
    for (let i = 0; i < slots.length; i++) if (slots[i].active && slots[i].tag === tag) return slots[i];
  }
  for (let i = 0; i < slots.length; i++) if (!slots[i].active) return slots[i];
  let oldest = slots[0];
  for (let i = 1; i < slots.length; i++) if (slots[i].born < oldest.born) oldest = slots[i];
  return oldest;
}

export class FxMeshEngine<P extends string> {
  private readonly pools: Record<P, PoolState>;
  private readonly all: PoolState[];
  private readonly geometries: THREE.BufferGeometry[];
  private readonly cTeam = new THREE.Color();
  private readonly cAccent = new THREE.Color();
  private readonly tmp = new THREE.Vector3();
  private readonly pose = new THREE.Object3D();
  private readonly proj = new THREE.Matrix4();
  private readonly frustum = new THREE.Frustum();
  private readonly cullSphere = new THREE.Sphere();
  private readonly anchor: FxAnchor | null;

  /** `anchor` resolves the points meshes may ride on (`FxMeshConfig.anchorUnit`); kits without sockets leave it out. */
  constructor(scene: THREE.Scene, specs: Record<P, FxPoolSpec>, noise: THREE.Texture, anchor: FxAnchor | null = null) {
    this.anchor = anchor;
    this.pose.rotation.order = "YXZ";
    const names = Object.keys(specs) as P[];
    this.geometries = [...new Set(names.map((n) => specs[n].geometry))];
    this.pools = Object.fromEntries(names.map((n) => [n, this.makePool(scene, specs[n], noise)])) as Record<P, PoolState>;
    this.all = names.map((n) => this.pools[n]);
  }

  private makePool(scene: THREE.Scene, spec: FxPoolSpec, noise: THREE.Texture): PoolState {
    const uniforms: Record<string, THREE.IUniform> = {
      uTime: { value: 0 },
      ...figureWindowUniforms,
    };
    if (spec.noise) uniforms.uNoise = { value: noise };
    // Premultiplied alpha: glow adds light without covering figures, bodies of strokes keep their colour.
    const material = new THREE.ShaderMaterial({
      uniforms,
      vertexShader: toInstancedFxVertex(spec.vertexShader ?? SUDO_MESH_VERT),
      fragmentShader: toInstancedFxFragment(spec.fragmentShader),
      transparent: true,
      depthWrite: false,
      blending: THREE.CustomBlending,
      blendEquation: THREE.AddEquation,
      blendSrc: THREE.OneFactor,
      blendDst: THREE.OneMinusSrcAlphaFactor,
      side: THREE.DoubleSide,
    });
    material.userData.instancedFx = true;

    const geo = new THREE.InstancedBufferGeometry();
    geo.index = spec.geometry.index;
    for (const [key, attr] of Object.entries(spec.geometry.attributes)) {
      geo.setAttribute(key, attr);
    }
    const dataBuf = new THREE.InstancedInterleavedBuffer(new Float32Array(spec.count * FX_STRIDE), FX_STRIDE, 1);
    dataBuf.setUsage(THREE.DynamicDrawUsage);
    geo.setAttribute("aFxTeam", new THREE.InterleavedBufferAttribute(dataBuf, 3, 0));
    geo.setAttribute("aFxAccent", new THREE.InterleavedBufferAttribute(dataBuf, 3, 3));
    geo.setAttribute("aFxParam", new THREE.InterleavedBufferAttribute(dataBuf, 4, 6));
    geo.setAttribute("aFxExtra", new THREE.InterleavedBufferAttribute(dataBuf, 4, 10));

    const mesh = new THREE.InstancedMesh(geo, material, spec.count);
    mesh.count = 0;
    mesh.visible = false;
    mesh.frustumCulled = false;
    mesh.matrixAutoUpdate = false;
    mesh.updateMatrix();
    mesh.renderOrder = spec.renderOrder;
    mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    scene.add(mesh);

    return {
      slots: Array.from({ length: spec.count }, makeSlot),
      groundFade: spec.groundFade === true,
      activeCount: 0,
      mesh,
      geo,
      material,
      dataBuf,
      activeIdx: new Int32Array(spec.count),
      activeDist: new Float32Array(spec.count),
    };
  }

  /** Whether a pool of this name was built (a kit's pools exist only in matches its figure plays in). */
  has(pool: string): pool is P {
    return Object.hasOwn(this.pools, pool);
  }

  /** The shared instanced material of a pool, for shader warm-up. */
  material(pool: P): THREE.ShaderMaterial {
    return this.pools[pool].material;
  }

  emit(poolName: P, now: number, life: number, x: number, y: number, z: number, teamHex: number, accentHex: number, cfg: FxMeshConfig): void {
    const pool = this.pools[poolName];
    const m = allocFrom(pool, cfg.tag ?? 0);
    if (!m.active) {
      m.active = true;
      pool.activeCount++;
    }
    m.born = now;
    m.life = Math.max(0.04, life);
    m.x = x; m.y = y; m.z = z;
    m.vx = cfg.vx ?? 0; m.vy = cfg.vy ?? 0; m.vz = cfg.vz ?? 0;
    m.sx0 = cfg.sx0 ?? 1; m.sy0 = cfg.sy0 ?? m.sx0; m.sz0 = cfg.sz0 ?? m.sx0;
    m.sx1 = cfg.sx1 ?? m.sx0; m.sy1 = cfg.sy1 ?? m.sy0; m.sz1 = cfg.sz1 ?? m.sz0;
    m.rx = cfg.rx ?? 0; m.ry = cfg.ry ?? 0; m.rz = cfg.rz ?? 0;
    m.vrx = cfg.vrx ?? 0; m.vry = cfg.vry ?? 0; m.vrz = cfg.vrz ?? 0;
    m.p1 = cfg.p1 ?? 0; m.p2 = cfg.p2 ?? 1.8; m.p3 = cfg.p3 ?? 0;
    m.ex0 = cfg.ex0 ?? 0; m.ex1 = cfg.ex1 ?? 0; m.ex2 = cfg.ex2 ?? 0; m.ex3 = cfg.ex3 ?? 0;
    m.easePower = cfg.easePower ?? 2.2;
    m.tag = cfg.tag ?? 0;
    m.anchorUnit = cfg.anchorUnit ?? -1;
    m.anchorKey = cfg.anchorKey ?? "";
    m.ax = cfg.anchorX ?? 0; m.ay = cfg.anchorY ?? 0; m.az = cfg.anchorZ ?? 0;
    m.aims = cfg.aimX !== undefined && cfg.aimY !== undefined && cfg.aimZ !== undefined;
    m.aimX = cfg.aimX ?? 0; m.aimY = cfg.aimY ?? 0; m.aimZ = cfg.aimZ ?? 0;
    m.billboard = cfg.billboard === true;

    this.cTeam.setHex(teamHex);
    this.cAccent.setHex(accentHex);
    m.teamR = this.cTeam.r; m.teamG = this.cTeam.g; m.teamB = this.cTeam.b;
    m.accR = this.cAccent.r; m.accG = this.cAccent.g; m.accB = this.cAccent.b;
  }

  /** Animates every live instance to `now` and returns how many are live. `budget` (0..1) dims a crowded fight. */
  step(now: number, budget: number, camera: THREE.Camera, cull = false): number {
    const tWrap = now % 600;
    const camX = camera.position.x;
    const camY = camera.position.y;
    const camZ = camera.position.z;
    const intensityScale = 0.72 + 0.28 * budget;
    if (cull) {
      this.proj.multiplyMatrices(camera.projectionMatrix, camera.matrixWorldInverse);
      this.frustum.setFromProjectionMatrix(this.proj);
    }
    let totalLive = 0;

    for (const pool of this.all) {
      if (pool.activeCount === 0) {
        if (pool.mesh.visible) {
          pool.mesh.count = 0;
          pool.mesh.visible = false;
        }
        continue;
      }
      const slots = pool.slots;
      const activeIdx = pool.activeIdx;
      const activeDist = pool.activeDist;
      let count = 0;
      for (let i = 0; i < slots.length; i++) {
        const m = slots[i];
        if (!m.active) continue;
        const rawAge = (now - m.born) / m.life;
        if (rawAge >= 1 || now - m.born < -CLOCK_SLACK) {
          m.active = false;
          pool.activeCount--;
          continue;
        }
        totalLive++;
        const t = Math.max(0, rawAge);
        const e = 1 - Math.pow(1 - t, m.easePower);
        const elapsed = Math.max(0, now - m.born);
        let bx = m.x + m.vx * elapsed;
        let by = m.y + m.vy * elapsed;
        let bz = m.z + m.vz * elapsed;
        if (m.anchorUnit >= 0) {
          if (this.anchor?.(m.anchorUnit, m.anchorKey, this.tmp)) {
            m.ax = this.tmp.x; m.ay = this.tmp.y; m.az = this.tmp.z;
          }
          bx += m.ax; by += m.ay; bz += m.az;
        }
        const sx = m.sx0 + (m.sx1 - m.sx0) * e;
        const sy = m.sy0 + (m.sy1 - m.sy0) * e;
        const sz = m.sz0 + (m.sz1 - m.sz0) * e;
        if (cull) {
          if (m.aims) {
            const halfLen = Math.hypot(m.aimX - bx, m.aimY - by, m.aimZ - bz) * 0.5;
            this.cullSphere.center.set((bx + m.aimX) * 0.5, (by + m.aimY) * 0.5, (bz + m.aimZ) * 0.5);
            this.cullSphere.radius = halfLen + Math.max(Math.abs(sx), Math.abs(sy)) * 2 + 4;
          } else {
            this.cullSphere.center.set(bx, by, bz);
            this.cullSphere.radius = Math.max(Math.abs(sx), Math.abs(sy), Math.abs(sz)) * 2.5 + 4;
          }
          if (!this.frustum.intersectsSphere(this.cullSphere)) continue;
        }
        m.curX = bx; m.curY = by; m.curZ = bz;
        m.curSx = sx; m.curSy = sy; m.curSz = sz;
        m.curT = t;
        m.curElapsed = elapsed;
        const dx = bx - camX;
        const dy = by - camY;
        const dz = bz - camZ;
        activeIdx[count] = i;
        activeDist[count] = dx * dx + dy * dy + dz * dz;
        count++;
      }
      if (count === 0) {
        pool.mesh.count = 0;
        pool.mesh.visible = false;
        continue;
      }
      if (count > 1) sortActiveBackToFront(activeIdx, activeDist, count);

      const dataArr = pool.dataBuf.array as Float32Array;
      const pose = this.pose;
      for (let out = 0; out < count; out++) {
        const m = slots[activeIdx[out]];
        pose.position.set(m.curX, m.curY, m.curZ);
        let sz = m.curSz;
        if (m.aims) {
          const dx = m.aimX - m.curX;
          const dy = m.aimY - m.curY;
          const dz = m.aimZ - m.curZ;
          const flat = Math.hypot(dx, dz);
          pose.rotation.set(-Math.atan2(dy, flat), Math.atan2(dx, dz), m.rz + m.vrz * m.curElapsed);
          sz *= Math.hypot(flat, dy);
        } else if (m.billboard) {
          pose.quaternion.copy(camera.quaternion);
          pose.rotateZ(m.rz + m.vrz * m.curElapsed);
        } else {
          pose.rotation.set(m.rx + m.vrx * m.curElapsed, m.ry + m.vry * m.curElapsed, m.rz + m.vrz * m.curElapsed);
        }
        pose.scale.set(m.curSx, m.curSy, sz);
        pose.updateMatrix();
        pool.mesh.setMatrixAt(out, pose.matrix);

        const o = out * FX_STRIDE;
        dataArr[o] = m.teamR; dataArr[o + 1] = m.teamG; dataArr[o + 2] = m.teamB;
        dataArr[o + 3] = m.accR; dataArr[o + 4] = m.accG; dataArr[o + 5] = m.accB;
        // A ground decal holds and then fades over its tail, so what lingers on the road goes out cleanly.
        const w = pool.groundFade ? Math.min(1, (1 - m.curT) * 2.4) * budget : m.p3;
        dataArr[o + 6] = m.curT; dataArr[o + 7] = m.p1; dataArr[o + 8] = m.p2 * intensityScale; dataArr[o + 9] = w;
        dataArr[o + 10] = m.ex0; dataArr[o + 11] = m.ex1; dataArr[o + 12] = m.ex2; dataArr[o + 13] = m.ex3;
      }

      pool.material.uniforms.uTime.value = tWrap;
      pool.mesh.count = count;
      pool.mesh.visible = true;
      pool.mesh.instanceMatrix.clearUpdateRanges();
      pool.mesh.instanceMatrix.addUpdateRange(0, count * 16);
      pool.mesh.instanceMatrix.needsUpdate = true;
      pool.dataBuf.clearUpdateRanges();
      pool.dataBuf.addUpdateRange(0, count * FX_STRIDE);
      pool.dataBuf.needsUpdate = true;
    }
    return totalLive;
  }

  dispose(): void {
    for (const pool of this.all) {
      pool.mesh.removeFromParent();
      pool.mesh.dispose();
      pool.geo.dispose();
      pool.material.dispose();
    }
    for (const g of this.geometries) g.dispose();
  }
}
