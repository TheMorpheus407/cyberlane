import { SummonSkins } from "./summonSkins.ts";
import { streamTexture } from "../streamTexture.ts";
import * as THREE from "three";
import type { EntityView, ZoneView } from "@cyberlane/protocol";
import { loadGlb } from "../../glb.ts";
import { fieldCoat } from "./coat.ts";
import { terrainKind, terrainScale, type FieldObject, type Summon } from "./objects.ts";

const url = new URL("../../../../../../art/world/gen/programs/field-kit.glb", import.meta.url).href;
interface Batch { mesh: THREE.InstancedMesh; active: number }

export class FieldKit {
  private readonly skins = new SummonSkins();
  private readonly sheets = new Map<string, THREE.Texture>();
  private readonly geometry = new Map<string, THREE.BufferGeometry>();
  private readonly coats = new Map<string, THREE.ShaderMaterial>();
  private readonly batches = new Map<string, Batch>();
  private readonly clock = { value: 0 };
  private readonly pose = new THREE.Object3D();
  private readonly scene: THREE.Scene;
  private pending = false;
  private retryAt = 0;
  private disposed = false;

  constructor(scene: THREE.Scene) { this.scene = scene; }

  private source(kind: FieldObject): THREE.BufferGeometry | undefined {
    const ready = this.geometry.get(kind);
    if (!ready && !this.pending && !this.disposed && performance.now() >= this.retryAt) {
      this.pending = true;
      void loadGlb(url, "field-kit").then(asset => {
        asset.scene.traverse(object => {
          if (!(object instanceof THREE.Mesh)) return;
          if (this.disposed) object.geometry.dispose();
          else this.geometry.set(object.name, object.geometry);
          for (const material of Array.isArray(object.material) ? object.material : [object.material]) material.dispose();
        });
      }).catch(() => { this.retryAt = performance.now() + 5000; }).finally(() => { this.pending = false; });
    }
    return ready;
  }

  private material(kind: FieldObject, team: EntityView["team"], skin?: THREE.Texture): THREE.ShaderMaterial {
    const key = kind + team + (skin ? "-paint" : "");
    let coat = this.coats.get(key);
    if (!coat) {
      let sheet = skin;
      if (!sheet) {
        const group = kind === "smoke" || kind === "brush" ? kind : "armour";
        sheet = this.sheets.get(group);
        if (!sheet) {
          const atlas = kind === "smoke" ? new URL("../../../../../../art/world/gen/programs/smoke.webp", import.meta.url)
            : kind === "brush" ? new URL("../../../../../../art/world/gen/plates/sedge.webp", import.meta.url)
            : new URL("../../../../../../art/world/gen/programs/armour.webp", import.meta.url);
          sheet = streamTexture(atlas.href, group === "armour" ? "#a5aba9" : "rgba(0,0,0,0)");
          if (group === "armour") sheet.wrapS = sheet.wrapT = THREE.RepeatWrapping;
          this.sheets.set(group,sheet);
        }
      }
      coat = fieldCoat(kind, team, this.clock, sheet, !!skin);
      this.coats.set(key, coat);
    }
    return coat;
  }

  dress(mesh: THREE.Object3D, kind: Summon, team: EntityView["team"]): void {
    const skin = this.skins.get(kind);
    const geometry = skin?.geometry ?? this.source(kind);
    if (mesh instanceof THREE.Mesh && geometry && mesh.geometry !== geometry) {
      mesh.geometry = geometry;
      mesh.material = this.material(kind, team, skin?.texture);
    }
  }

  begin(seconds: number): void {
    this.clock.value = seconds;
    for (const batch of this.batches.values()) batch.active = 0;
  }

  draw(zone: ZoneView, x: number, y: number): boolean {
    const kind = terrainKind(zone.kind);
    if (!kind) return false;
    const geometry = this.source(kind);
    if (!geometry) return false;
    const key = kind + zone.team;
    let batch = this.batches.get(key);
    if (!batch || batch.active === batch.mesh.instanceMatrix.count) {
      const mesh = new THREE.InstancedMesh(geometry, this.material(kind, zone.team), batch ? batch.active * 2 : 16);
      mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
      // The server already filters this set by vision. Its bounding sphere changes on every placement and removal.
      mesh.frustumCulled = false;
      if (batch) {
        mesh.instanceMatrix.array.set(batch.mesh.instanceMatrix.array);
        this.scene.remove(batch.mesh);
        batch.mesh.dispose();
      }
      batch = { mesh, active: batch?.active ?? 0 };
      this.scene.add(mesh);
      this.batches.set(key, batch);
    }
    this.pose.position.set(x, 0.018, y);
    this.pose.scale.set(...terrainScale(kind, zone.radius));
    this.pose.rotation.y = kind === "pickup" ? this.clock.value * 0.8 : 0;
    this.pose.updateMatrix();
    batch.mesh.setMatrixAt(batch.active++, this.pose.matrix);
    return true;
  }

  end(): void {
    for (const { mesh, active } of this.batches.values()) {
      mesh.count = active;
      mesh.visible = active > 0;
      if (active) mesh.instanceMatrix.needsUpdate = true;
    }
  }

  dispose(): void {
    this.disposed = true;
    this.skins.dispose();
    for (const t of this.sheets.values()) t.dispose();
    for (const { mesh } of this.batches.values()) { this.scene.remove(mesh); mesh.dispose(); }
    for (const g of this.geometry.values()) g.dispose();
    for (const m of this.coats.values()) m.dispose();
  }
}
