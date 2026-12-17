// Pooled WebGL renderer for Uplink channel rings, rising progress columns, interrupt fractures,
// pull-up departure beams with lingering after-images, and base re-entry arrival settles.
// Draws all active Uplink channels and bursts across the entire match in 2 instanced draw calls
// with zero per-frame allocations and partial-range buffer uploads.
import { heroFxKitOf } from "../heroFx/registry.ts";
import * as THREE from "three";
import { MAX_UPLINK_BURSTS, MAX_UPLINK_CHANNELS, type UplinkTracker } from "../uplinkState.ts";
import { UPLINK_BEAM_FRAG, UPLINK_GROUND_FRAG, UPLINK_VERT } from "./uplinkShader.ts";

const CAPACITY = MAX_UPLINK_CHANNELS + MAX_UPLINK_BURSTS;

interface InstancedLayer {
  mesh: THREE.InstancedMesh;
  aPos: THREE.InstancedBufferAttribute;
  aAxisX: THREE.InstancedBufferAttribute;
  aAxisY: THREE.InstancedBufferAttribute;
  aColor: THREE.InstancedBufferAttribute;
  aParams: THREE.InstancedBufferAttribute;
  uTime: { value: number };
  count: number;
}

function makeLayer(fragmentShader: string, renderOrder: number): InstancedLayer {
  const geo = new THREE.PlaneGeometry(1, 1);
  const mk = (n: number): THREE.InstancedBufferAttribute => {
    const a = new THREE.InstancedBufferAttribute(new Float32Array(CAPACITY * n), n);
    a.setUsage(THREE.DynamicDrawUsage);
    return a;
  };
  const aPos = mk(3);
  const aAxisX = mk(3);
  const aAxisY = mk(3);
  const aColor = mk(4);
  const aParams = mk(4);
  geo.setAttribute("aPos", aPos);
  geo.setAttribute("aAxisX", aAxisX);
  geo.setAttribute("aAxisY", aAxisY);
  geo.setAttribute("aColor", aColor);
  geo.setAttribute("aParams", aParams);
  const uTime = { value: 0 };
  const mat = new THREE.ShaderMaterial({
    uniforms: { uTime },
    vertexShader: UPLINK_VERT,
    fragmentShader,
    transparent: true,
    depthWrite: false,
    side: THREE.DoubleSide,
  });
  const mesh = new THREE.InstancedMesh(geo, mat, CAPACITY);
  mesh.frustumCulled = false;
  mesh.count = 0;
  mesh.visible = false;
  mesh.renderOrder = renderOrder;
  return { mesh, aPos, aAxisX, aAxisY, aColor, aParams, uTime, count: 0 };
}

function uploadLayer(layer: InstancedLayer, time: number): void {
  layer.uTime.value = time % 600;
  layer.mesh.count = layer.count;
  layer.mesh.visible = layer.count > 0;
  if (layer.count === 0) return;
  const n3 = layer.count * 3;
  const n4 = layer.count * 4;
  for (const attr of [layer.aPos, layer.aAxisX, layer.aAxisY]) {
    attr.clearUpdateRanges();
    attr.addUpdateRange(0, n3);
    attr.needsUpdate = true;
  }
  for (const attr of [layer.aColor, layer.aParams]) {
    attr.clearUpdateRanges();
    attr.addUpdateRange(0, n4);
    attr.needsUpdate = true;
  }
}

export class UplinkFxRenderer {
  private readonly ground: InstancedLayer;
  private readonly beam: InstancedLayer;
  private readonly col = new THREE.Color();
  private readonly camRight = new THREE.Vector3();

  constructor(scene: THREE.Scene) {
    this.ground = makeLayer(UPLINK_GROUND_FRAG, 6.2);
    this.beam = makeLayer(UPLINK_BEAM_FRAG, 7.2);
    scene.add(this.ground.mesh, this.beam.mesh);
  }

  private pushGround(
    x: number,
    y: number,
    radius: number,
    colorHex: number,
    alpha: number,
    mode: number,
    val: number,
    extra: number,
    enemyFlag: number,
  ): void {
    const l = this.ground;
    if (l.count >= CAPACITY) return;
    const i = l.count++;
    l.aPos.setXYZ(i, x, 0.085, y);
    l.aAxisX.setXYZ(i, radius, 0, 0);
    l.aAxisY.setXYZ(i, 0, 0, radius);
    this.col.setHex(colorHex);
    l.aColor.setXYZW(i, this.col.r, this.col.g, this.col.b, alpha);
    l.aParams.setXYZW(i, mode, val, extra, enemyFlag);
  }

  private pushBeam(
    x: number,
    y: number,
    halfW: number,
    height: number,
    colorHex: number,
    alpha: number,
    mode: number,
    val: number,
    extra: number,
    enemyFlag: number,
  ): void {
    const l = this.beam;
    if (l.count >= CAPACITY) return;
    const i = l.count++;
    const halfH = height * 0.5;
    l.aPos.setXYZ(i, x, halfH + 0.04, y);
    // Upright cylindrical billboard: faces camera horizontally while standing strictly vertical along world +Y.
    l.aAxisX.setXYZ(i, this.camRight.x * halfW, 0, this.camRight.z * halfW);
    l.aAxisY.setXYZ(i, 0, halfH, 0);
    this.col.setHex(colorHex);
    l.aColor.setXYZW(i, this.col.r, this.col.g, this.col.b, alpha);
    l.aParams.setXYZW(i, mode, val, extra, enemyFlag);
  }

  /** Rebuilds the instanced Uplink rings and beams for the current frame from `UplinkTracker`. */
  update(now: number, tracker: UplinkTracker, camera: THREE.Camera): void {
    this.ground.count = 0;
    this.beam.count = 0;
    this.camRight.set(1, 0, 0).applyQuaternion(camera.quaternion);
    this.camRight.y = 0;
    if (this.camRight.lengthSq() < 1e-6) this.camRight.set(1, 0, 0);
    else this.camRight.normalize();

    for (let i = 0; i < MAX_UPLINK_CHANNELS; i++) {
      const ch = tracker.channels[i];
      if (!ch.active || heroFxKitOf(ch.figureId)) continue;
      const ef = ch.enemy ? 1 : 0;
      const radius = ch.enemy ? 1.48 : 1.40;
      this.pushGround(ch.x, ch.y, radius, ch.teamColor, 0.96, 0, ch.progress, ch.anticipation, ef);
      this.pushBeam(ch.x, ch.y, 0.88, 5.2, ch.teamColor, 0.92, 0, ch.progress, ch.anticipation, ef);
    }

    for (let i = 0; i < MAX_UPLINK_BURSTS; i++) {
      const b = tracker.bursts[i];
      if (!b.active || heroFxKitOf(b.figureId)) continue;
      const t = Math.max(0, Math.min(1, (now - b.born) / Math.max(1e-4, b.life)));
      const ef = b.enemy ? 1 : 0;
      if (b.kind === "break") {
        this.pushGround(b.x, b.y, 1.50, b.teamColor, 0.98, 1, t, b.progressAtEnd, ef);
        this.pushBeam(b.x, b.y, 0.92, 3.8, b.teamColor, 0.92, 1, t, b.progressAtEnd, ef);
      } else if (b.kind === "depart") {
        this.pushGround(b.x, b.y, 1.48, b.teamColor, 1.0, 2, t, 0, ef);
        this.pushBeam(b.x, b.y, 0.82, 7.6, b.teamColor, 1.0, 2, t, 0, ef);
      } else {
        this.pushGround(b.x, b.y, 1.65, b.teamColor, 0.98, 3, t, 0, ef);
        this.pushBeam(b.x, b.y, 0.96, 6.2, b.teamColor, 0.95, 3, t, 0, ef);
      }
    }

    uploadLayer(this.ground, now);
    uploadLayer(this.beam, now);
  }

  dispose(): void {
    for (const l of [this.ground, this.beam]) {
      l.mesh.removeFromParent();
      l.mesh.geometry.dispose();
      (l.mesh.material as THREE.Material).dispose();
    }
  }
}
