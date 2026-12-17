import * as THREE from "three";
import { loadGlb } from "../../glb.ts";
import type { Summon } from "./objects.ts";

interface Skin { geometry: THREE.BufferGeometry; texture: THREE.Texture }
const modelUrls = {
  courser: new URL("../../../../../../art/world/gen/programs/courser.glb", import.meta.url).href,
  double: new URL("../../../../../../art/world/gen/programs/double.glb", import.meta.url).href,
};

export class SummonSkins {
  private readonly models = new Map<string, Skin>();
  private readonly retry = new Map<string, number>();
  private disposed = false;

  get(kind: Summon): Skin | undefined {
    if (kind === "turret") return;
    const name = kind === "pet" ? "courser" : "double";
    const cached = this.models.get(name);
    if (cached) return cached;
    if (this.disposed || performance.now() < (this.retry.get(name) ?? 0)) return;
    this.retry.set(name, Infinity);
    void loadGlb(modelUrls[name],name).then(gltf => {
      gltf.scene.traverse(mesh => {
        if (!(mesh instanceof THREE.Mesh) || !(mesh.material instanceof THREE.MeshStandardMaterial)) return;
        const texture = mesh.material.map;
        mesh.material.dispose();
        if (this.disposed || !texture) {
          mesh.geometry.dispose();
          texture?.dispose();
        } else this.models.set(name,{ geometry: mesh.geometry, texture });
      });
    }).catch(() => { this.retry.set(name,performance.now()+5000); });
    return undefined;
  }

  dispose(): void {
    this.disposed = true;
    for (const skin of this.models.values()) { skin.geometry.dispose(); skin.texture.dispose(); }
  }
}
