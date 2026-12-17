import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import { CameraRig } from "../../src/game/camera.ts";
import { fieldBytes, planWorld, type KitDims } from "../../src/game/worldPlan.ts";
import { receiverGeometry } from "../../src/game/world/plates/geometry.ts";
import { paintedMaterial } from "../../src/game/world/plates/material.ts";
import { platesFor } from "../../src/game/world/plates/layout.ts";
import { worldUniforms } from "../../src/game/world/shaderCommon.ts";

// Compare the chosen UV footprint in physical source metres with the same screen pixel on its 3D triangle.
// The smallest generalized singular value detects rank loss even on faces nearly tangent to the match camera.
const footprint = `
  vec3 a = dFdx(world), b = dFdy(world);
  vec2 u = dFdx(metres), v = dFdy(metres);
  // An alpha cut can change coordinate systems inside the 2x2 derivative quad.
  // At that seam, take this face's one-sided derivative in the sampling basis.
  if (length(dFdx(axisT))+length(dFdy(axisT))>0.001) {
    u = vec2(dot(axisS,a),dot(axisT,a));
    v = vec2(dot(axisS,b),dot(axisT,b));
  }
  float area2 = max(dot(cross(a,b),cross(a,b)),1e-20);
  float trace = (dot(u,u)*dot(b,b)+dot(v,v)*dot(a,a)-2.0*dot(u,v)*dot(a,b))/area2;
  float areaUV = u.x*v.y-u.y*v.x;
  float det = areaUV*areaUV/area2;
  float small = (2.0*det)/max(trace+sqrt(max(0.0,trace*trace-4.0*det)),1e-12);
  gl_FragColor = vec4(min(10000.0,inversesqrt(max(small,1e-8))),world.x,world.z,1.0);
`;

export async function measure(map: MapData, kit: Record<string, KitDims>, root: string) {
  const plan = planWorld(map, { kit });
  const field = plan.walk;
  const mask = new THREE.DataTexture(fieldBytes(field), field.cols, field.rows, THREE.RedFormat);
  mask.minFilter = mask.magFilter = THREE.LinearFilter;
  mask.needsUpdate = true;
  worldUniforms.walkMap.value = mask;
  worldUniforms.walkRange.value = field.range;
  worldUniforms.mapSize.value.set(map.width, map.height);
  const renderer = new THREE.WebGLRenderer({ antialias: false });
  const width = 1600, height = 900;
  renderer.setSize(width, height, false);
  renderer.setClearColor(0, 0);
  const target = new THREE.WebGLRenderTarget(width, height, { type: THREE.FloatType });
  renderer.setRenderTarget(target);
  const loader = new THREE.TextureLoader(), scene = new THREE.Scene();
  const entries = platesFor(map).map(tile => {
    const material = paintedMaterial(tile, false);
    if (!material.fragmentShader.includes("#include <colorspace_fragment>")) throw new Error("Missing receiver output");
    material.fragmentShader = material.fragmentShader.replace("#include <colorspace_fragment>", footprint);
    const mesh = new THREE.Mesh(receiverGeometry(map, tile), material);
    scene.add(mesh);
    return { tile, material, mesh };
  });
  const rig = new CameraRig(width / height, map.width, map.height);
  const lane = map.lanes[0].waypoints;
  const nodes = map.structures.filter(s => s.kind === "outer");
  const sites = [...map.bases.map(b => ({ name: "base-" + b.team, x: b.x, y: b.y })),
  ...map.camps.map((c, i) => ({ name: "yard-" + i, x: c.x, y: c.y })),
  ...lane.filter((_, i) => i % 2 === 0).map((p, i) => ({ name: "lane-" + i, ...p })),
  { name: "junction", x: map.width / 2, y: map.height / 2 }];
  sites.push(...nodes.map(n => ({ name: n.id, x: n.x + (n.team === "A" ? 4 : -4), y: n.y + 1.5 })));
  if (map.id === "backstreet") {
    for (const path of map.walkable) if (path.shape === "capsule" && path.tag === "alley") {
      sites.push({ name: "service-" + sites.length, x: (path.ax + path.bx) / 2, y: (path.ay + path.by) / 2 });
    }
  }
  const pixels = new Float32Array(width * height * 4);
  const results = [];
  for (const site of sites) for (const distance of [19, 24, 33]) {
    rig.jumpTo(site.x, site.y); rig.debugDistance(distance);
    const frustum = new THREE.Frustum().setFromProjectionMatrix(new THREE.Matrix4().multiplyMatrices(rig.camera.projectionMatrix, rig.camera.matrixWorldInverse));
    await Promise.all(entries.map(async ({ mesh, material, tile }) => {
      mesh.visible = frustum.intersectsObject(mesh);
      if (mesh.visible && !material.uniforms.paintMap.value) {
        material.uniforms.paintMap.value = await loader.loadAsync(root + "/" + map.id + "/" + tile.col + "_" + tile.row + ".webp");
        material.uniforms.ready.value = 1;
      }
    }));
    renderer.render(scene, rig.camera);
    renderer.readRenderTargetPixels(target, 0, 0, width, height, pixels);
    let max = 0, invalid = 0, count = 0, x = 0, z = 0;
    for (let i = 0; i < pixels.length; i += 4) {
      if (pixels[i + 3] === 0) continue;
      count++;
      if (pixels[i] > 2.05) invalid++;
      if (pixels[i] > max) { max = pixels[i]; x = pixels[i + 1]; z = pixels[i + 2]; }
    }
    if (!count && site.name.startsWith("base")) throw new Error("No visible receiver at " + site.name);
    results.push({ site: site.name, distance, count, invalid, max, x, z });
  }
  for (const e of entries) { e.material.uniforms.paintMap.value?.dispose(); e.material.dispose(); e.mesh.geometry.dispose(); }
  mask.dispose(); target.dispose(); renderer.dispose(); renderer.forceContextLoss();
  return results;
}
