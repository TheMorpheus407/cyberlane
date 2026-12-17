import * as THREE from "three";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import type { EntityView, ZoneView } from "@cyberlane/protocol";
import { TEAM_COLOR } from "../colors.ts";
import { fieldOpening, openingParts } from "../fieldOpening.ts";
import { loadGlb } from "../glb.ts";
import { fieldMaterial } from "./material.ts";
import { fieldInk } from "./ink.ts";
import { fieldTerrain, terrainRadius, type FieldActor, type FieldKind } from "./objects.ts";
import { fieldCoat } from "../world/programs/coat.ts";
import { FieldKit as LegacyFieldKit } from "../world/programs/fieldKit.ts";
import { streamTexture } from "../world/streamTexture.ts";

interface Part { geometry: THREE.BufferGeometry; base: THREE.Texture; led: THREE.Texture; name: string }
interface RiggedAsset {
  scene: THREE.Group;
  animations: THREE.AnimationClip[];
  base: THREE.Texture;
  led: THREE.Texture;
}
interface RigRuntime {
  mixer: THREE.AnimationMixer;
  actions: Record<string, THREE.AnimationAction>;
  current: string;
  lastAttackAt: number;
  attackUntil: number;
}
interface Batch { mesh: THREE.InstancedMesh; count: number }
type Team = EntityView["team"];

export interface ActorPoseOpts {
  speed?: number;
  dt?: number;
  now?: number;
  hasTarget?: boolean;
}

function easeOutCubic(t: number): number {
  const u = Math.max(0, Math.min(1, t));
  return 1 - (1 - u) ** 3;
}

function easeOutBack(t: number): number {
  const u = Math.max(0, Math.min(1, t));
  const c1 = 1.35;
  const c3 = c1 + 1;
  return 1 + c3 * (u - 1) ** 3 + c1 * (u - 1) ** 2;
}

function wrapAngle(a: number): number {
  let d = a;
  while (d > Math.PI) d -= 2 * Math.PI;
  while (d < -Math.PI) d += 2 * Math.PI;
  return d;
}

export class FieldKit {
  private readonly assets = new Map<FieldKind, Part[]>();
  private readonly rigged = new Map<FieldKind, RiggedAsset>();
  private readonly requested = new Set<FieldKind>();
  private readonly retryAt = new Map<FieldKind, number>();
  private readonly ink = fieldInk();
  private readonly zoneBorn = new Map<number, number>();
  private readonly materials = new Map<string, THREE.ShaderMaterial>();
  private readonly batches = new Map<string, Batch>();
  readonly clock = { value: 0 };
  private readonly pose = new THREE.Object3D();
  private smoke: { geometry: THREE.BufferGeometry; map: THREE.Texture; material: THREE.Material } | null = null;
  private disposed = false;
  private readonly scene: THREE.Scene;
  private readonly legacy: LegacyFieldKit;

  constructor(scene: THREE.Scene) {
    this.scene = scene;
    this.legacy = new LegacyFieldKit(scene);
  }

  private request(kind: FieldKind): void {
    if (this.disposed || this.requested.has(kind) || performance.now() < (this.retryAt.get(kind) ?? 0)) return;
    this.requested.add(kind);
    const url = new URL(`../../../../../art/models/field/programs/${kind}.glb`, import.meta.url);
    void loadGlb(url.href, kind).then(asset => {
      let skinned: THREE.SkinnedMesh | null = null;
      asset.scene.traverse(obj => {
        if ((obj as THREE.SkinnedMesh).isSkinnedMesh && !skinned) skinned = obj as THREE.SkinnedMesh;
      });
      if (skinned && asset.animations.length > 0) {
        const sm = skinned as THREE.SkinnedMesh;
        const std = sm.material as THREE.MeshStandardMaterial;
        const base = std?.map ?? null;
        const led = std?.emissiveMap ?? null;
        if (this.disposed || !base || !led) {
          base?.dispose(); led?.dispose();
          return;
        }
        led.colorSpace = THREE.NoColorSpace;
        this.rigged.set(kind, { scene: asset.scene, animations: asset.animations, base, led });
        return;
      }
      const parts: Part[] = [];
      asset.scene.traverse(mesh => {
        if (!(mesh instanceof THREE.Mesh) || !(mesh.material instanceof THREE.MeshStandardMaterial)) return;
        const { map: base, emissiveMap: led } = mesh.material;
        mesh.material.dispose();
        if (this.disposed || !base || !led) {
          mesh.geometry.dispose(); base?.dispose(); led?.dispose();
        } else {
          // glTF tags emissive textures as sRGB; this texture stores numeric mask channels.
          led.colorSpace = THREE.NoColorSpace;
          parts.push({ geometry: mesh.geometry, base, led, name: mesh.name });
        }
      });
      if (parts.length) this.assets.set(kind, parts);
    }).catch(() => {
      this.requested.delete(kind);
      this.retryAt.set(kind, performance.now() + 5000);
    });
  }

  private coat(base: THREE.Texture, led: THREE.Texture, kind: FieldKind, team: Team): THREE.ShaderMaterial {
    const key = base.uuid + kind + team;
    let mat = this.materials.get(key);
    if (!mat) {
      mat = fieldMaterial(kind, team, base, led, this.clock);
      this.materials.set(key, mat);
    }
    return mat;
  }

  actor(kind: FieldActor, team: Team): THREE.Group {
    const group = new THREE.Group();
    const holder = new THREE.Group();
    holder.name = "field_holder";
    holder.add(fieldOpening(kind, TEAM_COLOR[team]));
    group.add(holder);
    group.userData.bornAt = this.clock.value;
    group.userData.phase = Math.random() * Math.PI * 2;
    group.userData.turretYaw = 0;
    group.userData.attackAt = -10;
    this.request(kind);
    return group;
  }

  /** Marks an attack on a FieldKit-driven actor (triggers turret barrel recoil or rigged attack clip). */
  triggerAttack(group: THREE.Object3D, now: number, targetId: number | null = null): void {
    group.userData.attackAt = now;
    group.userData.shotCount = ((group.userData.shotCount as number | undefined) ?? 0) + 1;
    if (targetId !== null) {
      group.userData.targetId = targetId;
      group.userData.targetUntil = now + 2.0;
    }
  }

  /** Computes the world-space barrel muzzle position for a turret actor, alternating twin barrels if present. */
  turretMuzzle(group: THREE.Object3D, out: THREE.Vector3): boolean {
    const barrel = group.getObjectByName("turret_barrel_pivot") ?? group.getObjectByName("turret_barrel") ?? group.getObjectByName("turret_head_pivot") ?? group.getObjectByName("turret_head");
    if (!barrel) return false;
    group.updateMatrixWorld(true);
    const side = (((group.userData.shotCount as number | undefined) ?? 0) % 2 === 0 ? 1 : -1) * 0.28;
    out.set(side, 1.16, 0.82).applyMatrix4(barrel.matrixWorld);
    return true;
  }

  dress(group: THREE.Object3D, kind: FieldActor, team: Team, yaw: number, near: boolean, opts: ActorPoseOpts = {}): boolean {
    const now = opts.now ?? this.clock.value;
    if (opts.now !== undefined) this.clock.value = opts.now;
    const dt = Math.max(0, Math.min(0.1, opts.dt ?? 1 / 60));
    const speed = opts.speed ?? 0;
    const holder = (group.getObjectByName("field_holder") as THREE.Group | undefined) ?? group;
    if (group.userData.bornAt === undefined) group.userData.bornAt = now;
    if (group.userData.phase === undefined) group.userData.phase = 0;
    const age = Math.max(0, now - (group.userData.bornAt as number));
    const phase = group.userData.phase as number;

    this.request(kind);
    const rig = this.rigged.get(kind);
    const parts = this.assets.get(kind);
    let changed = false;

    if (rig && !group.userData.dressed) {
      holder.clear();
      const cloned = cloneSkinned(rig.scene) as THREE.Group;
      const mat = this.coat(rig.base, rig.led, kind, team);
      const skinnedList: THREE.SkinnedMesh[] = [];
      cloned.traverse(obj => {
        const sm = obj as THREE.SkinnedMesh;
        if (sm.isSkinnedMesh) {
          sm.material = mat;
          sm.frustumCulled = false;
          skinnedList.push(sm);
        }
      });
      for (const sm of skinnedList) {
        const outline = new THREE.SkinnedMesh(sm.geometry, this.ink);
        outline.bind(sm.skeleton, sm.bindMatrix);
        outline.frustumCulled = false;
        sm.parent?.add(outline);
      }
      const mixer = new THREE.AnimationMixer(cloned);
      const actions: Record<string, THREE.AnimationAction> = {};
      for (const clip of rig.animations) {
        const action = mixer.clipAction(clip);
        if (clip.name === "attack" || clip.name === "death") {
          action.setLoop(THREE.LoopOnce, 1);
          action.clampWhenFinished = clip.name === "death";
        }
        actions[clip.name] = action;
      }
      const start = actions.idle ?? Object.values(actions)[0];
      start?.play();
      holder.add(cloned);
      group.userData.rig = {
        mixer,
        actions,
        current: start ? start.getClip().name : "idle",
        lastAttackAt: -10,
        attackUntil: -10,
      } satisfies RigRuntime;
      group.userData.dressed = true;
      changed = true;
    } else if (parts && !group.userData.dressed) {
      holder.clear();
      if (kind === "turret") {
        // Organize turret_base static, turret_head rotating, and turret_barrel parented to head for recoil.
        const headPivot = new THREE.Group();
        headPivot.name = "turret_head_pivot";
        const barrelPivot = new THREE.Group();
        barrelPivot.name = "turret_barrel_pivot";
        let hasHead = false;
        let hasBarrel = false;
        for (const part of parts) {
          const mesh = new THREE.Mesh(part.geometry, this.coat(part.base, part.led, kind, team));
          mesh.name = part.name;
          mesh.add(new THREE.Mesh(part.geometry, this.ink));
          const lname = part.name.toLowerCase();
          if (lname.includes("barrel") || lname.includes("emitter")) {
            barrelPivot.add(mesh);
            hasBarrel = true;
          } else if (lname.includes("head") || lname.includes("mantlet")) {
            headPivot.add(mesh);
            hasHead = true;
          } else {
            holder.add(mesh);
          }
        }
        if (hasBarrel) headPivot.add(barrelPivot);
        if (hasHead || hasBarrel) holder.add(headPivot);
      } else {
        for (const part of parts) {
          const mesh = new THREE.Mesh(part.geometry, this.coat(part.base, part.led, kind, team));
          mesh.name = part.name;
          mesh.add(new THREE.Mesh(part.geometry, this.ink));
          holder.add(mesh);
        }
      }
      group.userData.dressed = true;
      changed = true;
    }

    // Keep loaded Program actor GLB geometry crisp at both 19 m and 33 m (opening.json is only the initial placeholder).
    if (parts && !rig && kind !== "turret" && group.userData.near !== near) {
      parts.forEach((part, i) => {
        const mesh = holder.children[i] as THREE.Mesh | undefined;
        if (!mesh) return;
        if (mesh.geometry !== part.geometry) {
          mesh.geometry = part.geometry;
          const ink = mesh.children[0] as THREE.Mesh | undefined;
          if (ink) ink.geometry = part.geometry;
        }
      });
      group.userData.near = near;
    }

    // Deploy rise/unfold/materialize transition over 0.24s (never pops at full scale in 1 frame).
    const deploy = easeOutBack(age / 0.24);
    const rise = easeOutCubic(age / 0.22);
    if (kind === "ward") {
      const s = 0.25 + 0.75 * deploy;
      holder.scale.set(s, s, s);
      holder.position.y = rise * 0.86 + Math.sin(now * 2.6 + phase) * 0.08 * rise;
      // Aim the tilted surveillance eye directly toward the 56° match camera while gently scanning side-to-side.
      holder.rotation.y = -group.rotation.y + Math.sin(now * 1.15 + phase) * 0.28;
    } else if (kind === "turret") {
      holder.scale.set(0.55 + 0.45 * deploy, Math.max(0.08, rise), 0.55 + 0.45 * deploy);
      const head = holder.getObjectByName("turret_head_pivot") ?? holder.getObjectByName("turret_head");
      const targetYaw = opts.hasTarget ? yaw : Math.sin(now * 1.05 + phase) * 0.45;
      const curYaw = (group.userData.turretYaw as number | undefined) ?? 0;
      const nextYaw = curYaw + wrapAngle(targetYaw - curYaw) * Math.min(1, dt * (opts.hasTarget ? 11 : 4));
      group.userData.turretYaw = nextYaw;
      if (head) head.rotation.y = nextYaw;
      const barrel = holder.getObjectByName("turret_barrel_pivot") ?? holder.getObjectByName("turret_barrel");
      if (barrel) {
        const recoilAge = now - ((group.userData.attackAt as number | undefined) ?? -10);
        const kick = recoilAge >= 0 && recoilAge < 0.26 ? Math.sin(Math.min(1, recoilAge / 0.045) * Math.PI * 0.5) * Math.max(0, 1 - recoilAge / 0.26) : 0;
        barrel.position.z = -0.28 * kick;
        barrel.rotation.x = -0.09 * kick;
      }
    } else {
      // Rigged or fallback summon (`pet`, `clone`, `decoy`).
      holder.scale.set(0.75 + 0.25 * deploy, Math.max(0.12, rise), 0.75 + 0.25 * deploy);
      const rt = group.userData.rig as RigRuntime | undefined;
      if (rt) {
        const atkAt = (group.userData.attackAt as number | undefined) ?? -10;
        if (atkAt > rt.lastAttackAt && rt.actions.attack) {
          rt.lastAttackAt = atkAt;
          rt.attackUntil = now + Math.max(0.35, rt.actions.attack.getClip().duration * 0.92);
          rt.actions.attack.reset().setEffectiveWeight(1).play();
          if (rt.current !== "attack" && rt.actions[rt.current]) {
            rt.actions[rt.current].crossFadeTo(rt.actions.attack, 0.08, false);
          }
          rt.current = "attack";
        }
        const want = now < rt.attackUntil && rt.actions.attack
          ? "attack"
          : speed > 0.25 && rt.actions.move
            ? "move"
            : "idle";
        if (want !== rt.current && rt.actions[want]) {
          const prev = rt.actions[rt.current];
          const next = rt.actions[want];
          next.reset().setEffectiveWeight(1).play();
          if (prev) prev.crossFadeTo(next, 0.12, false);
          rt.current = want;
        }
        if (rt.current === "move" && rt.actions.move) {
          rt.actions.move.setEffectiveTimeScale(Math.max(0.65, Math.min(2.2, speed / 3.4)));
        }
        rt.mixer.update(dt);
      } else if (kind === "pet") {
        // Opening-frame placeholder subtle stride before full rigged GLB arrives.
        holder.position.y = Math.min(speed * 0.016, 0.07) * Math.abs(Math.sin(now * 12));
      }
    }

    return changed;
  }

  begin(seconds: number, _near: boolean, zones: readonly ZoneView[]): void {
    this.clock.value = seconds;
    this.legacy.begin(seconds);
    const liveIds = new Set(zones.map(z => z.id));
    for (const z of zones) {
      if (!this.zoneBorn.has(z.id)) this.zoneBorn.set(z.id, seconds);
    }
    for (const id of this.zoneBorn.keys()) if (!liveIds.has(id)) this.zoneBorn.delete(id);
    for (const batch of this.batches.values()) batch.count = 0;
  }

  private instance(key: string, geometry: THREE.BufferGeometry, material: THREE.Material): void {
    let batch = this.batches.get(key);
    if (!batch || batch.count === batch.mesh.instanceMatrix.count || batch.mesh.geometry !== geometry) {
      const same = batch?.mesh.geometry === geometry;
      const count = same && batch ? batch.count : 0;
      const mesh = new THREE.InstancedMesh(geometry, material, Math.max(16, count * 2));
      mesh.frustumCulled = false;
      mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
      if (batch) {
        if (same) mesh.instanceMatrix.array.set(batch.mesh.instanceMatrix.array);
        this.scene.remove(batch.mesh);
        batch.mesh.dispose();
      }
      batch = { mesh, count };
      this.scene.add(mesh);
      this.batches.set(key, batch);
    }
    this.pose.updateMatrix();
    batch.mesh.setMatrixAt(batch.count++, this.pose.matrix);
  }

  draw(zone: ZoneView, x: number, z: number): boolean {
    if (zone.kind === "wall" || zone.kind === "portal") {
      return this.legacy.draw(zone, x, z);
    }
    if (zone.kind === "smoke") {
      if (!this.smoke) {
        const map = streamTexture(new URL("../../../../../art/world/gen/programs/smoke.webp", import.meta.url).href,
          "rgba(0,0,0,0)");
        const geometry = new THREE.PlaneGeometry(1.55, 1.3).translate(0, 0.65, 0).rotateX(-0.48);
        const material = fieldCoat("smoke", "N", this.clock, map);
        material.side = THREE.DoubleSide;
        this.smoke = { map, geometry, material };
      }
      for (let i = 0; i < 3; i++) {
        this.pose.position.set(x, 0.02, z);
        this.pose.rotation.set(0, 2.1 * i, 0);
        this.pose.scale.set(zone.radius, Math.min(1.75, zone.radius * 0.7), zone.radius);
        this.instance("smoke", this.smoke.geometry, this.smoke.material);
      }
      return true;
    }
    const kind = fieldTerrain(zone.kind);
    if (!kind) return false;
    this.request(kind);
    const coarse = openingParts(kind);
    const parts = this.assets.get(kind) ?? coarse;
    const radius = terrainRadius(kind, zone.radius);
    const born = this.zoneBorn.get(zone.id) ?? this.clock.value;
    const age = Math.max(0, this.clock.value - born);
    const t = this.clock.value;

    let posY = 0.018;
    let rotY = 0;
    let sx = radius;
    let sy = 1;
    let sz = radius;

    if (kind === "trap") {
      // Larger readable trap pad with quick snap-open deploy.
      const k = Math.max(0.15, easeOutBack(age / 0.18));
      sx = radius * 1.35 * k;
      sy = 1.2 * k;
      sz = radius * 1.35 * k;
    } else if (kind === "brush") {
      const k = Math.max(0.12, easeOutBack(age / 0.28));
      sx = radius * (0.7 + 0.3 * k);
      sy = k;
      sz = radius * (0.7 + 0.3 * k);
    } else if (kind === "pickup") {
      const k = Math.max(0.12, easeOutBack(age / 0.24));
      posY = 0.14 + Math.sin(t * 2.8 + zone.id * 0.7) * 0.08;
      rotY = t * 1.35 + zone.id * 0.9;
      sx = radius * 1.15 * k;
      sy = 1.15 * k;
      sz = radius * 1.15 * k;
    }

    this.pose.position.set(x, posY, z);
    this.pose.rotation.set(0, rotY, 0);
    this.pose.scale.set(sx, sy, sz);
    parts.forEach((part, i) => {
      // Keep streamed Program terrain GLB crisp across 19 m and 33 m; `coarse` already serves as placeholder before load.
      const geometry = part.geometry;
      const key = kind + zone.team + i;
      this.instance(key, geometry, this.coat(part.base, part.led, kind, zone.team));
      this.instance(key + "-ink", geometry, this.ink);
    });

    return true;
  }

  end(): void {
    this.legacy.end();
    for (const { mesh, count } of this.batches.values()) {
      mesh.count = count;
      mesh.visible = count > 0;
      if (count) mesh.instanceMatrix.needsUpdate = true;
    }
  }

  dispose(): void {
    this.disposed = true;
    this.legacy.dispose();
    this.ink.dispose();
    for (const { mesh } of this.batches.values()) { this.scene.remove(mesh); mesh.dispose(); }
    for (const mat of this.materials.values()) mat.dispose();
    for (const parts of this.assets.values()) for (const p of parts) {
      p.geometry.dispose(); p.base.dispose(); p.led.dispose();
    }
    for (const r of this.rigged.values()) {
      r.base.dispose(); r.led.dispose();
    }
    this.smoke?.map.dispose();
    this.smoke?.material.dispose();
    this.smoke?.geometry.dispose();
  }
}
