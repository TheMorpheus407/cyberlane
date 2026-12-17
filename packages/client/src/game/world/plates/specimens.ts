import * as THREE from "three";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { specimen, type Bed } from "./brushPlan.ts";
import { OPTICS_LAYER } from "../../render/streetOptics.ts";
import { FOG_GLSL, worldUniforms } from "../shaderCommon.ts";
import { PackedCellBatch, type InstanceCell } from "../packedInstances.ts";

/** Packs frustum-visible cover beds per species into one InstancedMesh instead of one mesh per bed. */
export function plantedSpecimen(asset: GLTF, key: string, beds: readonly Bed[], time: THREE.IUniform<number>,
  fogMap: THREE.IUniform<THREE.Texture>) {
  const group = new THREE.Group();
  group.matrixAutoUpdate = false;
  group.matrixWorldAutoUpdate = false;
  const pivot = new THREE.Object3D();
  asset.scene.updateMatrixWorld(true);
  const bounds = new THREE.Box3().setFromObject(asset.scene, true);
  const size = bounds.getSize(new THREE.Vector3());
  const centre = bounds.getCenter(new THREE.Vector3());
  const geometries = new Set<THREE.BufferGeometry>();
  const materials = new Set<THREE.Material>();
  const textures = new Set<THREE.Texture>();
  const batches: PackedCellBatch[] = [];
  asset.scene.traverse(node => {
    if (!(node instanceof THREE.Mesh) || !(node.material instanceof THREE.MeshStandardMaterial)) return;
    const material = node.material;
    materials.add(material);
    for (const value of Object.values(material)) if (value instanceof THREE.Texture) textures.add(value);
    material.onBeforeCompile = shader => {
      Object.assign(shader.uniforms, worldUniforms, { windSeconds: time, fogMap });
      shader.vertexShader = shader.vertexShader.replace("#include <common>", `#include <common>
        uniform float windSeconds;
        varying vec2 plantingXZ;`).replace("#include <begin_vertex>", `#include <begin_vertex>
        vec2 origin = instanceMatrix[3].xz;
        float flex = transformed.y * transformed.y * .035;
        transformed.x += flex * sin(windSeconds * .78 + dot(origin,vec2(.51,.34)));
        plantingXZ = (instanceMatrix * vec4(transformed,1.)).xz;`);
      shader.fragmentShader = shader.fragmentShader.replace("#include <common>",
        `#include <common>\nvarying vec2 plantingXZ;\n${FOG_GLSL}`).replace("#include <opaque_fragment>", `
        // Wet streets are keyed for metal. Diffuse skylight through the canopy lifts leaf colour at night.
        outgoingLight += diffuseColor.rgb * vec3(.38,.43,.34);
        outgoingLight = mix(outgoingLight, applyFog(outgoingLight,plantingXZ),.40);
        #include <opaque_fragment>
        if (cameraPosition.y < 0.0) gl_FragColor.a = 0.25;`);
    };
    const geometry: THREE.BufferGeometry = node.geometry;
    geometry.applyMatrix4(node.matrixWorld).translate(-centre.x, -bounds.min.y, -centre.z);
    geometries.add(geometry);
    const vertices = geometry.getAttribute("position");
    let radius = .001;
    for (let i = 0; i < vertices.count; i++) radius = Math.max(radius, Math.hypot(vertices.getX(i), vertices.getZ(i)));

    const cells: InstanceCell[] = [];
    for (const bed of beds) {
      const crowns = bed.crowns.filter(c => specimen(c) === key);
      if (!crowns.length) continue;
      const matrices = new Float32Array(crowns.length * 16);
      crowns.forEach((c, i) => {
        // A circle enclosing the rotated native mesh keeps foliage inside the cover-cell boundary at every yaw.
        const spread = c.radius / radius;
        pivot.scale.set(spread, c.height / size.y, spread);
        pivot.position.set(c.x, .02, c.z);
        pivot.rotation.y = c.heading;
        pivot.updateMatrix();
        matrices.set(pivot.matrix.elements, i * 16);
      });
      const cx = (bed.left + bed.right) * 0.5;
      const cz = (bed.top + bed.bottom) * 0.5;
      const r = Math.hypot(bed.right - bed.left, bed.bottom - bed.top) * 0.5 + 5;
      cells.push({ sphere: new THREE.Sphere(new THREE.Vector3(cx, 0, cz), r), matrices, count: crowns.length });
    }
    if (!cells.length) return;
    const batch = new PackedCellBatch(geometry, material, cells);
    // Hedge canopies write opaque occluder depth in the planar mirror pass so offscreen storefronts never bleed through hedges.
    batch.mesh.layers.enable(OPTICS_LAYER);
    batch.packAll();
    group.add(batch.mesh);
    batches.push(batch);
  });
  return {
    group,
    update(frustum: THREE.Frustum) {
      for (const batch of batches) batch.update(frustum);
    },
    dispose() {
      for (const batch of batches) batch.dispose();
      for (const geometry of geometries) geometry.dispose();
      for (const material of materials) material.dispose();
      for (const texture of textures) texture.dispose();
    },
  };
}
