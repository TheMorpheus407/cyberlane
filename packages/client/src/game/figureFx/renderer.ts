// Pooled three.js renderer for FigureFxPlanner view models:
// 1) One single draw call renders ALL active weapon/tail/limb motion ribbons AND all jumping chain arcs.
// 2) Pre-allocated bolt meshes render split-volley extra bolts with zero per-shot allocations.
import * as THREE from "three";
import { heroKitReplaces } from "../heroFx/registry.ts";
import { sampleChainHop, sampleTrailPath } from "./arcPaths.ts";
import { figureBoltGeometry, figureBoltMaterial } from "./boltShader.ts";
import { MAX_CHAIN_ARCS, MAX_SPLIT_BOLTS, MAX_TRAILS, type FigureFxPlanner } from "./planner.ts";
import { RIBBON_FRAG, RIBBON_VERT } from "./ribbonShader.ts";
import type { WorldPoint3 } from "./types.ts";

const RIBBON_SEGS = 22;
const ARC_SUBS = 6;
const MAX_VERTS = (MAX_TRAILS * RIBBON_SEGS + MAX_CHAIN_ARCS * 4 * ARC_SUBS) * 6;

export interface FigureFxRenderHost {
  /** Resolves the current world position of a figure's bone, writing into `out`. */
  boneWorld(unitId: number, bone: string, out: THREE.Vector3): boolean;
  /** Draws a single-frame glow pulse on a charged muzzle bone (reuses Vfx's instanced draw). */
  drawChargeGlow(x: number, h: number, y: number, color: number, accent: number, scale: number, level: number): void;
}

export class FigureFxRenderer {
  private readonly mesh: THREE.Mesh;
  private readonly posAttr: THREE.BufferAttribute;
  private readonly colAttr: THREE.BufferAttribute;
  private readonly accAttr: THREE.BufferAttribute;
  private readonly infoAttr: THREE.BufferAttribute;
  private readonly posArr: Float32Array;
  private readonly colArr: Float32Array;
  private readonly accArr: Float32Array;
  private readonly infoArr: Float32Array;
  private readonly splitMeshes: THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial>[] = [];
  private readonly cTeam = new THREE.Color();
  private readonly cAccent = new THREE.Color();
  private readonly vBone = new THREE.Vector3();
  private readonly vCam = new THREE.Vector3();
  private readonly vSide = new THREE.Vector3();
  private readonly vTan = new THREE.Vector3();
  private readonly vToCam = new THREE.Vector3();
  // Pre-allocated scratch point & per-vertex ribbon-side buffers (up to 28 points, zero allocation per frame).
  private readonly ptsX = new Float32Array(28);
  private readonly ptsH = new Float32Array(28);
  private readonly ptsY = new Float32Array(28);
  private readonly sideX = new Float32Array(28);
  private readonly sideH = new Float32Array(28);
  private readonly sideY = new Float32Array(28);
  private vertCount = 0;

  constructor(scene: THREE.Scene) {
    this.posArr = new Float32Array(MAX_VERTS * 3);
    this.colArr = new Float32Array(MAX_VERTS * 3);
    this.accArr = new Float32Array(MAX_VERTS * 3);
    this.infoArr = new Float32Array(MAX_VERTS * 4);

    const geo = new THREE.BufferGeometry();
    this.posAttr = new THREE.BufferAttribute(this.posArr, 3);
    this.colAttr = new THREE.BufferAttribute(this.colArr, 3);
    this.accAttr = new THREE.BufferAttribute(this.accArr, 3);
    this.infoAttr = new THREE.BufferAttribute(this.infoArr, 4);
    this.posAttr.setUsage(THREE.DynamicDrawUsage);
    this.colAttr.setUsage(THREE.DynamicDrawUsage);
    this.accAttr.setUsage(THREE.DynamicDrawUsage);
    this.infoAttr.setUsage(THREE.DynamicDrawUsage);
    geo.setAttribute("position", this.posAttr);
    geo.setAttribute("aColor", this.colAttr);
    geo.setAttribute("aAccent", this.accAttr);
    geo.setAttribute("aInfo", this.infoAttr);
    geo.setDrawRange(0, 0);

    const mat = new THREE.ShaderMaterial({
      vertexShader: RIBBON_VERT,
      fragmentShader: RIBBON_FRAG,
      transparent: true,
      depthWrite: false,
      side: THREE.DoubleSide,
    });
    this.mesh = new THREE.Mesh(geo, mat);
    this.mesh.frustumCulled = false;
    this.mesh.visible = false;
    this.mesh.matrixAutoUpdate = false;
    this.mesh.matrixWorldAutoUpdate = false;
    this.mesh.updateMatrix();
    this.mesh.renderOrder = 8;
    scene.add(this.mesh);

    const bGeo = figureBoltGeometry();
    for (let i = 0; i < MAX_SPLIT_BOLTS; i++) {
      const bm = new THREE.Mesh(bGeo, figureBoltMaterial("sudo", 0xff4f9a, true));
      bm.visible = false;
      bm.frustumCulled = false;
      bm.renderOrder = 7;
      scene.add(bm);
      this.splitMeshes.push(bm);
    }
  }

  /** Rebuilds the single pooled ribbon buffer and updates pooled split-volley bolts for this frame. */
  update(now: number, planner: FigureFxPlanner, camera: THREE.Camera, host: FigureFxRenderHost): void {
    this.vertCount = 0;
    this.vCam.copy(camera.position);

    // 1. Sample live bones & emit sweeping motion arcs for every active attack/cast trail.
    for (let i = 0; i < MAX_TRAILS; i++) {
      const tr = planner.trails[i];
      if (!tr.active || heroKitReplaces(tr.figureId, "handTrails")) continue;
      const age = Math.max(0, Math.min(1, (now - tr.born) / Math.max(0.01, tr.life)));
      const sampleLive = tr.figureId === "sudo" ? age <= 0.36 : tr.trackBone ? age <= tr.trackMaxAge : true;
      if (sampleLive && host.boneWorld(tr.unitId, tr.bone, this.vBone)) {
        let sx = this.vBone.x;
        let sh = this.vBone.y;
        let sy = this.vBone.z;
        let accept = true;
        if (tr.figureId === "sudo" && tr.bone === "spring_tail_end") {
          // Keep whip trail cleanly below SUDO's health bar and strictly outside her torso/face silhouette.
          if (sh > 1.46) sh = 1.46;
          const dx = sx - tr.originX;
          const dy = sy - tr.originY;
          const rHoriz = Math.hypot(dx, dy);
          if (rHoriz < 0.46) {
            accept = false;
          }
          // Stop appending if the tail reverses into rebound (prevents sharp fold elbows or recovery rings).
          const n = tr.sampleCount;
          if (accept && n >= 2) {
            const px = tr.samplesX[n - 1] - tr.samplesX[n - 2];
            const ph = tr.samplesH[n - 1] - tr.samplesH[n - 2];
            const py = tr.samplesY[n - 1] - tr.samplesY[n - 2];
            const nx = sx - tr.samplesX[n - 1];
            const nh = sh - tr.samplesH[n - 1];
            const ny = sy - tr.samplesY[n - 1];
            const pl = Math.hypot(px, ph, py);
            const nl = Math.hypot(nx, nh, ny);
            if (pl > 0.04 && nl > 0.04 && (px * nx + ph * nh + py * ny) / (pl * nl) < 0.30) {
              accept = false;
            }
          }
        } else if (tr.trackBone) {
          if (sh > tr.trackMaxHeight) sh = tr.trackMaxHeight;
          // Stop appending once the striking hand reverses direction after follow-through (keeps slash clean).
          const n = tr.sampleCount;
          if (n >= 2) {
            const px = tr.samplesX[n - 1] - tr.samplesX[n - 2];
            const ph = tr.samplesH[n - 1] - tr.samplesH[n - 2];
            const py = tr.samplesY[n - 1] - tr.samplesY[n - 2];
            const nx = sx - tr.samplesX[n - 1];
            const nh = sh - tr.samplesH[n - 1];
            const ny = sy - tr.samplesY[n - 1];
            const pl = Math.hypot(px, ph, py);
            const nl = Math.hypot(nx, nh, ny);
            const minStep = tr.trackReversalMinStep;
            if (pl > minStep && nl > minStep && (px * nx + ph * nh + py * ny) / (pl * nl) < 0.15) {
              accept = false;
            }
          }
        }
        if (accept) planner.pushSample(tr, sx, sh, sy);
      }
      const count = sampleTrailPath(tr, age, RIBBON_SEGS, this.ptsX, this.ptsH, this.ptsY);
      if (count >= 2 && (tr.figureId !== "sudo" || tr.sampleCount >= 3)) {
        this.pushRibbon(count, tr.width, tr.teamColor, tr.accentColor, age, tr.style);
      }
    }

    // 2. Emit jumping chain-arc lightning/energy ribbons for the charged-arc passive.
    for (let i = 0; i < MAX_CHAIN_ARCS; i++) {
      const arc = planner.chainArcs[i];
      if (!arc.active) continue;
      const age = Math.max(0, Math.min(1, (now - arc.born) / Math.max(0.01, arc.life)));
      for (let h = 0; h < arc.hopCount - 1; h++) {
        const count = sampleChainHop(arc, h, age, ARC_SUBS, this.ptsX, this.ptsH, this.ptsY);
        this.pushRibbon(count, arc.width, arc.teamColor, arc.accentColor, age, arc.style);
      }
    }

    this.mesh.geometry.setDrawRange(0, this.vertCount);
    this.mesh.visible = this.vertCount > 0;
    if (this.vertCount > 0) {
      const n3 = this.vertCount * 3;
      const n4 = this.vertCount * 4;
      this.posAttr.clearUpdateRanges();
      this.posAttr.addUpdateRange(0, n3);
      this.posAttr.needsUpdate = true;
      this.colAttr.clearUpdateRanges();
      this.colAttr.addUpdateRange(0, n3);
      this.colAttr.needsUpdate = true;
      this.accAttr.clearUpdateRanges();
      this.accAttr.addUpdateRange(0, n3);
      this.accAttr.needsUpdate = true;
      this.infoAttr.clearUpdateRanges();
      this.infoAttr.addUpdateRange(0, n4);
      this.infoAttr.needsUpdate = true;
    }

    // 3. Update pooled extra split-volley bolts (zero allocations).
    for (let i = 0; i < MAX_SPLIT_BOLTS; i++) {
      const b = planner.splitBolts[i];
      const m = this.splitMeshes[i];
      if (!b.active) {
        m.visible = false;
        continue;
      }
      m.visible = true;
      m.position.set(b.x, b.h, b.y);
      m.rotation.y = Math.atan2(b.dx, b.dy);
      m.scale.z = Math.min(1, (0.14 + b.travel) / Math.max(0.5, b.length));
      const base = figureBoltMaterial(b.figureId, b.teamColor);
      m.material.uniforms.ink.value.copy(base.uniforms.ink.value);
      m.material.uniforms.accent.value.copy(base.uniforms.accent.value);
      m.material.uniforms.uStyle.value = base.uniforms.uStyle.value;
      m.material.uniforms.uLength.value = b.length;
      m.material.uniforms.uWidth.value = b.width;
      m.material.uniforms.opacity.value = 0.94;
    }

    // 4. Draw charged-weapon glow pulses on active muzzle bones via Vfx's instanced draw.
    for (const ch of planner.charges.values()) {
      if (ch.level <= 0.05) continue;
      if (host.boneWorld(ch.unitId, ch.bone, this.vBone)) {
        host.drawChargeGlow(this.vBone.x, this.vBone.y, this.vBone.z, ch.teamColor, ch.accentColor, ch.scale, ch.level);
      }
    }
  }

  private pushRibbon(count: number, halfWidth: number, teamHex: number, accentHex: number, age: number, style: number): void {
    if (count < 2) return;
    this.cTeam.setHex(teamHex);
    this.cAccent.setHex(accentHex);
    const invCount = 1 / (count - 1);

    // Precompute smooth continuous per-vertex side vectors (zero disconnected mitered polygon elbows!).
    for (let i = 0; i < count; i++) {
      const iPrev = Math.max(0, i - 1);
      const iNext = Math.min(count - 1, i + 1);
      this.vTan.set(
        this.ptsX[iNext] - this.ptsX[iPrev],
        this.ptsH[iNext] - this.ptsH[iPrev],
        this.ptsY[iNext] - this.ptsY[iPrev],
      );
      if (this.vTan.lengthSq() < 1e-7) this.vTan.set(1, 0, 0);
      else this.vTan.normalize();
      this.vToCam.set(this.vCam.x - this.ptsX[i], this.vCam.y - this.ptsH[i], this.vCam.z - this.ptsY[i]).normalize();
      this.vSide.crossVectors(this.vTan, this.vToCam);
      if (this.vSide.lengthSq() < 1e-6) this.vSide.set(0, 1, 0);
      else this.vSide.normalize();
      // Keep consistent ribbon orientation along the strip so adjacent vertices never twist-flip.
      if (i > 0) {
        const dot = this.vSide.x * this.sideX[i - 1] + this.vSide.y * this.sideH[i - 1] + this.vSide.z * this.sideY[i - 1];
        if (dot < 0) this.vSide.negate();
      }
      const u = i * invCount;
      // Sleek geometric taper for SUDO whip arcs (style 0) -> needle-thin tips, curved belly.
      const wScale = style === 0
        ? Math.max(0.06, Math.pow(Math.sin(u * Math.PI), 0.72) * (0.42 + 0.58 * u))
        : 1.0;
      const w = halfWidth * wScale;
      this.sideX[i] = this.vSide.x * w;
      this.sideH[i] = this.vSide.y * w;
      this.sideY[i] = this.vSide.z * w;
    }

    for (let i = 0; i < count - 1; i++) {
      if (this.vertCount + 6 > MAX_VERTS) return;
      const u0 = i * invCount;
      const u1 = (i + 1) * invCount;
      const x0 = this.ptsX[i], h0 = this.ptsH[i], y0 = this.ptsY[i];
      const x1 = this.ptsX[i + 1], h1 = this.ptsH[i + 1], y1 = this.ptsY[i + 1];
      const s0x = this.sideX[i], s0h = this.sideH[i], s0y = this.sideY[i];
      const s1x = this.sideX[i + 1], s1h = this.sideH[i + 1], s1y = this.sideY[i + 1];

      this.writeVert(x0 - s0x, h0 - s0h, y0 - s0y, u0, -1, age, style);
      this.writeVert(x0 + s0x, h0 + s0h, y0 + s0y, u0, 1, age, style);
      this.writeVert(x1 + s1x, h1 + s1h, y1 + s1y, u1, 1, age, style);

      this.writeVert(x0 - s0x, h0 - s0h, y0 - s0y, u0, -1, age, style);
      this.writeVert(x1 + s1x, h1 + s1h, y1 + s1y, u1, 1, age, style);
      this.writeVert(x1 - s1x, h1 - s1h, y1 - s1y, u1, -1, age, style);
    }
  }

  private writeVert(x: number, y: number, z: number, u: number, v: number, age: number, style: number): void {
    const i3 = this.vertCount * 3;
    const i4 = this.vertCount * 4;
    this.posArr[i3] = x;
    this.posArr[i3 + 1] = y;
    this.posArr[i3 + 2] = z;
    this.colArr[i3] = this.cTeam.r;
    this.colArr[i3 + 1] = this.cTeam.g;
    this.colArr[i3 + 2] = this.cTeam.b;
    this.accArr[i3] = this.cAccent.r;
    this.accArr[i3 + 1] = this.cAccent.g;
    this.accArr[i3 + 2] = this.cAccent.b;
    this.infoArr[i4] = u;
    this.infoArr[i4 + 1] = v;
    this.infoArr[i4 + 2] = age;
    this.infoArr[i4 + 3] = style;
    this.vertCount++;
  }

  dispose(): void {
    this.mesh.removeFromParent();
    this.mesh.geometry.dispose();
    (this.mesh.material as THREE.Material).dispose();
    for (const m of this.splitMeshes) {
      m.removeFromParent();
      m.material.dispose();
    }
    this.splitMeshes.length = 0;
  }
}

export type { WorldPoint3 };
