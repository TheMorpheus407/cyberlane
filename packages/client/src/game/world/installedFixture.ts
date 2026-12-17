import * as THREE from "three";
import { loadGlb } from "../glb.ts";
import { BuildingMesh, type BuildingSite } from "./buildings/mesh.ts";

/**
 * Surveyed fixtures keep the same material, occlusion and reflection rules as the buildings, frustum-packed with
 * shadow/mirror margin.
 * `passesUrl`: a reduced file of the same fixture, drawn in its place in the shadow pass and the road's mirror (a
 * fixture at the generator's full mesh shows that mesh in the picture only).
 */
export function installedFixture(sites: BuildingSite[], url: string, name: string, passesUrl?: string) {
  const group = new THREE.Group();
  group.matrixAutoUpdate = false;
  group.matrixWorldAutoUpdate = false;
  const entries = sites.map((site) => ({
    site,
    sphere: new THREE.Sphere(
      new THREE.Vector3(site.x, 0, site.y),
      Math.hypot(site.width, site.depth, site.height) * 0.5 + 8,
    ),
    // Without the margin for shadows and the mirror: what the picture itself can show of the fixture.
    body: new THREE.Sphere(
      new THREE.Vector3(site.x, site.bottom + site.height / 2, site.y),
      Math.hypot(site.width, site.depth, site.height) * 0.5 + 0.5,
    ),
  }));
  const frustum = new THREE.Frustum();
  const proj = new THREE.Matrix4();
  const lastProj = new THREE.Matrix4();
  const visible: BuildingSite[] = [];
  const pictured: BuildingSite[] = [];
  let hasFrustum = false;
  let dirty = true;
  let fixture: BuildingMesh | undefined;
  let passes: BuildingMesh | undefined;
  let disposed = false;
  let ready = false;

  const sync = (): void => {
    if (!fixture) return;
    if (!hasFrustum) {
      fixture.draw(sites);
      passes?.draw(sites);
      return;
    }
    visible.length = 0;
    pictured.length = 0;
    for (let i = 0; i < entries.length; i++) {
      if (frustum.intersectsSphere(entries[i].sphere)) visible.push(entries[i].site);
      if (frustum.intersectsSphere(entries[i].body)) pictured.push(entries[i].site);
    }
    // With a reduced copy for the passes, the full mesh draws only where the picture shows it; the copy keeps the
    // margin, so shadows and reflections of fixtures just outside the picture stay.
    fixture.draw(passes ? pictured : visible);
    passes?.draw(visible);
  };

  if (sites.length) void Promise.all([loadGlb(url, name), passesUrl ? loadGlb(passesUrl, name + " (passes)") : null]).then(([asset, low]) => {
    fixture = new BuildingMesh(asset, sites.length);
    if (low) passes = new BuildingMesh(low, sites.length);
    if (disposed) {
      fixture.dispose();
      passes?.dispose();
      return;
    }
    if (passes) {
      fixture.pictureOnly();
      passes.passesOnly();
      group.add(passes.group);
    }
    group.add(fixture.group);
    ready = true;
    dirty = true;
    sync();
  }).catch(() => { /* The street remains usable if its optional fixture fails to stream. */ });

  return {
    group,
    get ready() { return ready; },
    update(eye?: THREE.Camera) {
      if (!eye || !fixture) return;
      proj.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);
      if (!dirty && hasFrustum && proj.equals(lastProj)) return;
      lastProj.copy(proj);
      frustum.setFromProjectionMatrix(proj);
      hasFrustum = true;
      dirty = false;
      sync();
    },
    dispose() {
      disposed = true;
      fixture?.dispose();
      passes?.dispose();
      group.clear();
    },
  };
}
