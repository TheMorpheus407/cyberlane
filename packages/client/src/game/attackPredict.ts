import * as THREE from "three";
import { AttackFlights, type Flight } from "./vfxAttackFlight.ts";
import { figureBoltGeometry, figureBoltMaterial } from "./figureFx/boltShader.ts";
import { figureFxOf } from "./figureFx/catalog.ts";
import { heroKitReplaces } from "./heroFx/registry.ts";

export type { AttackPrediction, Flight as PredictedShot } from "./vfxAttackFlight.ts";

const POOL_SIZE = 12;

export class AttackPredictor extends AttackFlights {
  private readonly geometry = figureBoltGeometry();
  private readonly pool: THREE.Mesh<THREE.BufferGeometry, THREE.ShaderMaterial>[] = [];
  private boltLength = 1.60;
  /** The figure's kit draws the shot in flight itself; the bolt mesh stays hidden. */
  private readonly kitDrawsShot: boolean;

  constructor(scene: THREE.Scene, speed: number, windowTicks: number, color: number, tickRate = 30, figureId: string | null = null) {
    super(speed, windowTicks, tickRate);
    this.kitDrawsShot = heroKitReplaces(figureId, "shotBolt");
    const profile = figureFxOf(figureId);
    this.boltLength = profile ? profile.shot.length : 1.60;
    for (let i = 0; i < POOL_SIZE; i++) {
      const mesh = new THREE.Mesh(this.geometry, figureBoltMaterial(figureId, color, true));
      mesh.renderOrder = 6;
      mesh.visible = false;
      mesh.frustumCulled = false;
      scene.add(mesh);
      this.pool.push(mesh);
    }
  }

  /** Anchors the specified (or newest) predicted shot to an exact world-space muzzle bone position. */
  muzzlePoint(pos: THREE.Vector3 | null, targetShot?: Flight): Flight {
    const shot = targetShot ?? this.shots[this.shots.length - 1];
    if (pos && shot) {
      shot.x = pos.x;
      shot.y = pos.z;
      shot.h = pos.y;
    }
    return shot;
  }

  muzzle(hand: THREE.Object3D | undefined): Flight {
    const shot = this.shots[this.shots.length - 1];
    if (hand && shot) {
      const tip = hand.getWorldPosition(this.tip);
      shot.x = tip.x;
      shot.y = tip.z;
      shot.h = tip.y;
    }
    return shot;
  }

  /** Hides the ranged bolt mesh on the specified (or newest) predicted shot (e.g. close-range melee strike). */
  hideLastBolt(targetShot?: Flight): void {
    const shot = targetShot ?? this.shots[this.shots.length - 1];
    if (shot) shot.hideBolt = true;
  }

  private readonly tip = new THREE.Vector3();

  draw(): void {
    const count = Math.min(this.shots.length, this.pool.length);
    for (let i = 0; i < this.pool.length; i++) {
      const mesh = this.pool[i];
      if (i >= count) {
        mesh.visible = false;
        continue;
      }
      const s = this.shots[i];
      mesh.visible = !s.awaitingMuzzle && !s.hideBolt && !this.kitDrawsShot;
      // Lead tip slightly forward as bolt closes in so needle tip visually touches target silhouette on impact tick.
      const lead = s.syncedArrival ? Math.min(0.12, s.travel * 0.15) : Math.min(0.24, s.travel * 0.25);
      mesh.position.set(s.x + s.dx * lead, s.h, s.y + s.dy * lead);
      mesh.rotation.y = Math.atan2(s.dx, s.dy);
      mesh.scale.y = s.amplified ? 1.65 : 1;
      mesh.scale.z = (s.amplified ? 1.2 : 1) * Math.min(1, (0.12 + s.travel) / this.boltLength);
      mesh.material.uniforms.opacity.value = s.opacity;
      mesh.material.uniforms.burning.value = Number(s.burning);
    }
  }

  dispose(): void {
    for (const mesh of this.pool) {
      mesh.removeFromParent();
      mesh.material.dispose();
    }
    this.pool.length = 0;
  }
}
