import { horizonTile } from "./layout.ts";
import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import type { WorldQuality } from "../../render/quality.ts";
import type { PaintedTile } from "./library.ts";
import type { BuildingPlace } from "../buildings/layout.ts";
import { receiverGeometry } from "./geometry.ts";
import { southOverlook } from "../overlook.ts";
import { ventSteam } from "./steam.ts";
import { paintedMaterial } from "./material.ts";
import { surfaceFinish } from "./surfaceFinish.ts";
import { OPTICS_LAYER } from "../../render/streetOptics.ts";

export function paintedScenery(map: MapData, tiles: PaintedTile[], volumes: BuildingPlace[], quality: WorldQuality,
  groundLight: THREE.Texture, spill: THREE.Texture, loaded: ReadonlySet<string>) {
  const group = new THREE.Group();
  const seconds = { value: 0 };
  const finishes = tiles.length ? surfaceFinish(quality === "low") : null;
  const bases = map.bases.map(b => new THREE.Vector3(b.x, b.y, b.r));
  const entries = tiles.map(tile => {
    const material = paintedMaterial(tile, quality === "high", bases, southOverlook(map));
    Object.assign(material.uniforms, finishes?.uniforms);
    material.uniforms.seconds = seconds;
    material.uniforms.shopSpill = { value: spill };
    material.uniforms.groundLight = { value: groundLight };
    const geometry = receiverGeometry(map, tile);
    const mesh = new THREE.Mesh(geometry, material);
    // Raised deck slabs write depth in the planar mirror pass so reflections never leak underneath sidewalks or pit rims.
    mesh.layers.enable(OPTICS_LAYER);
    mesh.renderOrder = 3;
    group.add(mesh);
    const horizon = horizonTile(map,tile);
    return { tile, material, geometry, mesh, horizon, image: null as THREE.Texture | null, loading: false, retryAt: 0 };
  });
  const steam = quality === "high" && volumes.length ? ventSteam(volumes, loaded) : null;
  if (steam) group.add(steam.mesh);
  let disposed = false, pending = 0, next = 0;
  const loader = new THREE.TextureLoader();
  const frustum = new THREE.Frustum(), projection = new THREE.Matrix4();
  let lastX = Infinity, lastZ = Infinity, lastHeight = Infinity, lastAspect = Infinity, settledUntil = 0;
  function update(x: number, z: number, milliseconds: number, eye?: THREE.Camera): void {
    seconds.value = milliseconds / 1000;
    steam?.update(seconds.value);
    if (!entries.length || milliseconds < next) return;
    next = milliseconds + 100;
    const height = eye?.position.y ?? 0;
    const aspect = eye?.projectionMatrix.elements[0] ?? 0;
    if (aspect === lastAspect && Math.abs(x - lastX) + Math.abs(z - lastZ) + Math.abs(height - lastHeight) < 0.4 && milliseconds < settledUntil) return;
    lastX = x;
    lastZ = z;
    lastHeight = height;
    lastAspect = aspect;
    if (eye) frustum.setFromProjectionMatrix(projection.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse));
    const distance = (tile: PaintedTile): number => Math.hypot(tile.x - x, tile.z - z);
    const nearby = entries.filter(e => {
      const metres = distance(e.tile);
      // The inner ring leads ordinary panning. The outer ring covers a zoomed-out or ultrawide corner.
      return e.horizon && (metres < 42 || (metres < 75 && (!eye || frustum.intersectsObject(e.mesh))));
    }).sort((a, b) => distance(a.tile) - distance(b.tile));
    settledUntil = nearby.reduce((deadline, e) => e.image ? deadline : Math.min(deadline, e.retryAt), Infinity);
    for (const e of entries) {
      const metres = distance(e.tile);
      e.mesh.visible = metres < 92;
      if (e.image && metres > 100) {
        e.material.uniforms.ready.value = 0;
        e.material.uniforms.paintMap.value = null;
        e.image.dispose();
        e.image = null;
      }
    }
    for (const e of nearby) {
      if (e.loading || e.image || e.retryAt > milliseconds || pending >= 3) continue;
      pending++;
      e.loading = true;
      loader.load(e.tile.url, texture => {
        pending--;
        e.loading = false;
        if (disposed) { texture.dispose(); return; }
        texture.colorSpace = THREE.SRGBColorSpace;
        texture.anisotropy = quality === "low" ? 1 : 4;
        e.image = texture;
        e.material.uniforms.paintMap.value = texture;
        e.material.uniforms.ready.value = 1;
      }, undefined, () => {
        pending--;
        e.loading = false;
        e.retryAt = performance.now() + 5000;
      });
    }
  }
  return {
    group, update, dispose() {
      disposed = true;
      finishes?.dispose();
      steam?.dispose();
      for (const e of entries) { e.image?.dispose(); e.geometry.dispose(); e.material.dispose(); }
    }
  };
}
