import * as THREE from "three";
import type { WorldQuality } from "../../render/quality.ts";
import { loadGlb } from "../../glb.ts";
import { buildingDetail } from "./detail.ts";
import { buildingFiles } from "./lodFiles.ts";
import { BuildingMesh, type BuildingSite } from "./mesh.ts";

interface Model {
  kind: string;
  file: string;
  url: string;
  loading: boolean;
  retryAt: number;
  capacity: number;
  mesh?: BuildingMesh;
  /** A street prop at the generator's full mesh: its low file, drawn in its place in the shadow pass and the mirror. */
  passesUrl?: string;
  passes?: BuildingMesh;
}
interface Site {
  footprint: BuildingSite;
  sphere: THREE.Sphere;
  variants: Model[];
}

/**
 * Building files fetched and parsed at once. Two keep frames even while the camera moves; behind the loading screen
 * (game/loading/) there is no frame to keep, and the start view is complete sooner with more.
 */
let streams = 2;
export function setBuildingStreams(n: number): void {
  streams = n;
}

export function buildingStreets(places: readonly BuildingSite[], quality: WorldQuality) {
  const group = new THREE.Group();
  group.matrixAutoUpdate = false;
  group.matrixWorldAutoUpdate = false;
  const models = new Map<string,Model>();
  const loadedKinds = new Set<string>();
  const sites: Site[] = [];
  for (const p of places) {
    const asset = buildingFiles(p.kind,quality);
    if (!asset) continue;
    const variants = asset.variants.map(file => {
      let model = models.get(file);
      if (!model) {
        const stem = file.slice(0,-4);
        const url = asset.family === "furniture" ?
          new URL(`../../../../../../art/world/gen/furniture/${stem}.glb`,import.meta.url).href :
          new URL(`../../../../../../art/world/gen/buildings/${stem}.glb`,import.meta.url).href;
        model = { kind:p.kind,file, url, capacity: 0, loading: false, retryAt: 0 };
        if (asset.family === "furniture" && stem.endsWith("-ultra")) {
          model.passesUrl = new URL(`../../../../../../art/world/gen/furniture/${stem.slice(0,-6)}-low.glb`,import.meta.url).href;
        }
        models.set(file,model);
      }
      return model;
    });
    for (const model of new Set(variants)) model.capacity++;
    const sphere = new THREE.Sphere(new THREE.Vector3(p.x, p.bottom + p.height / 2, p.y), 1.2 + Math.hypot(p.width,p.depth,p.height) / 2);
    sites.push({ footprint: p, sphere, variants });
  }
  const frustum = new THREE.Frustum(), projection = new THREE.Matrix4(), last = new THREE.Matrix4();
  let disposed = false, dirty = true, concurrent = 0, next = 0, retryAt = 0;
  function update(x: number, z: number, now: number, eye?: THREE.Camera): void {
    if (!eye || now < next) return;
    next = now + 40;
    projection.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);
    if (!dirty && now < retryAt && projection.equals(last)) return;
    dirty = false;
    last.copy(projection);
    retryAt = Infinity;
    frustum.setFromProjectionMatrix(projection);
    const request = new Map<Model,number>();
    const batches = new Map<Model,BuildingSite[]>();
    for (const site of sites) {
      if (!frustum.intersectsSphere(site.sphere)) continue;
      const { footprint: p, variants } = site;
      const distance = Math.hypot(x - p.x,z - p.y);
      const desired = Math.min(buildingDetail(quality, distance, eye.position.y), variants.length - 1);
      let drawn = false;
      for (let i = desired; i >= 0; i--) {
        const model = variants[i];
        if (model.mesh) {
          const batch = batches.get(model);
          if (batch) batch.push(p); else batches.set(model,[p]);
          drawn = true;
          break;
        }
      }
      // A quick silhouette for the closest unserved facade takes priority over refinement.
      const model = variants[drawn ? desired : 0];
      if (model.mesh || model.loading) continue;
      if (model.retryAt > now) { retryAt = Math.min(retryAt,model.retryAt); continue; }
      const priority = distance + (drawn ? 80 : 0);
      request.set(model,Math.min(request.get(model) ?? Infinity,priority));
    }
    for (const model of models.values()) {
      model.mesh?.draw(batches.get(model) ?? []);
      model.passes?.draw(batches.get(model) ?? []);
    }
    for (const [model] of [...request].sort((a,b) => a[1]-b[1])) {
      if (concurrent >= streams) break;
      model.loading = true;
      concurrent++;
      void Promise.all([loadGlb(model.url,model.file), model.passesUrl ? loadGlb(model.passesUrl,model.file+" (passes)") : null]).then(([gltf,low]) => {
        const mesh = new BuildingMesh(gltf,model.capacity);
        const passes = low ? new BuildingMesh(low,model.capacity) : undefined;
        if (disposed) { mesh.dispose(); passes?.dispose(); return; }
        if (passes) {
          mesh.pictureOnly();
          passes.passesOnly();
          model.passes = passes;
          group.add(passes.group);
        }
        model.mesh = mesh;
        group.add(mesh.group);
        loadedKinds.add(model.kind);
      }).catch(() => { model.retryAt = performance.now() + 10000; })
        .finally(() => { model.loading = false; concurrent--; dirty = true; });
    }
  }
  return { group, update, loadedKinds, dispose() {
    disposed = true;
    for (const model of models.values()) { model.mesh?.dispose(); model.passes?.dispose(); }
  } };
}
