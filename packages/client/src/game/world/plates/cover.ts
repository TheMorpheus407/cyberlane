import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import type { WorldQuality } from "../../render/quality.ts";
import { loadGlb } from "../../glb.ts";
import { sceneryGrid } from "../solidFootprints.ts";
import { FOG_GLSL, worldUniforms } from "../shaderCommon.ts";
import { streamTexture } from "../streamTexture.ts";
import { brushBeds, soilEdges, specimen } from "./brushPlan.ts";
import { plantedSpecimen } from "./specimens.ts";
import { canopyLight } from "./canopyLight.ts";

export function coverPlanting(map: MapData, quality: WorldQuality) {
  const grid = sceneryGrid(map);
  const beds = brushBeds(map,grid,quality);
  const mesh = new THREE.Group();
  mesh.matrixAutoUpdate = false;
  mesh.matrixWorldAutoUpdate = false;
  const light = canopyLight(beds,map.width,map.height);
  const mask = new THREE.DataTexture(soilEdges(grid),grid.cols,grid.rows,THREE.RedFormat);
  mask.minFilter = mask.magFilter = THREE.NearestFilter;
  mask.needsUpdate = true;
  const soil = streamTexture(new URL("../../../../../../art/world/gen/planting/soil.webp",import.meta.url).href,"#29261e");
  soil.wrapS = soil.wrapT = THREE.RepeatWrapping;
  const substrate = new THREE.ShaderMaterial({
    transparent:true,depthWrite:false,
    uniforms: { bedMap: {value:mask}, soil: {value:soil}, mapSize: worldUniforms.mapSize, fogMap: light.field,
      cell:{value:grid.cell}, gridSize: {value: new THREE.Vector2(grid.cols*grid.cell,grid.rows*grid.cell)} },
    vertexShader: `varying vec2 xz;
      void main(){ xz=position.xz; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.); }`,
    fragmentShader: `varying vec2 xz; uniform sampler2D bedMap,soil; uniform vec2 gridSize; uniform float cell;
      ${FOG_GLSL}
      void main(){
        int edges=int(texture2D(bedMap,xz/gridSize).r*255.+.5);
        if(edges==0) discard;
        vec2 within=fract(xz/cell);
        float edge=cell;
        if((edges&2)!=0) edge=min(edge,within.x*cell);
        if((edges&4)!=0) edge=min(edge,(1.-within.x)*cell);
        if((edges&8)!=0) edge=min(edge,within.y*cell);
        if((edges&16)!=0) edge=min(edge,(1.-within.y)*cell);
        vec3 earth=texture2D(soil,xz/3.7).rgb*vec3(.68,.70,.72);
        // Ground every stealth brush bed inside a clean recessed architectural slate planter border (flush with pavement
        // so movement is unaffected, while bushes never look unplanted on bare concrete tiles).
        float lip = smoothstep(0.0, 0.045, edge);
        if (lip < 0.02) discard;
        float rimBand = 1.0 - smoothstep(0.14, 0.21, edge);
        float outerBevel = smoothstep(0.02, 0.07, edge) * (1.0 - smoothstep(0.10, 0.15, edge));
        float innerDrop = smoothstep(0.14, 0.20, edge) * (1.0 - smoothstep(0.20, 0.34, edge));
        vec3 curbStone = vec3(0.068, 0.086, 0.118) + vec3(0.036, 0.048, 0.068) * outerBevel;
        vec3 mulch = earth * (1.0 - innerDrop * 0.38);
        vec3 surface = mix(mulch, curbStone, rimBand);
        gl_FragColor=vec4(mix(surface,applyFog(surface,xz),.50),lip * 0.96);
        #include <colorspace_fragment>
      }`,
  });
  const positions = beds.flatMap(b => [
    b.left,.017,b.top, b.left,.017,b.bottom, b.right,.017,b.top,
    b.right,.017,b.top, b.left,.017,b.bottom, b.right,.017,b.bottom,
  ]);
  const receiver = new THREE.BufferGeometry();
  receiver.setAttribute("position",new THREE.Float32BufferAttribute(positions,3));
  const soilBed=new THREE.Mesh(receiver,substrate);
  soilBed.renderOrder=-1;
  soilBed.matrixAutoUpdate = false;
  soilBed.matrixWorldAutoUpdate = false;
  mesh.add(soilBed);
  const clock = {value:0};
  const rendered: ReturnType<typeof plantedSpecimen>[] = [];
  const kinds = [...new Set(beds.flatMap(b => b.crowns.map(specimen)))];
  const tier = quality === "high" ? "high" : "low";
  const frustum = new THREE.Frustum();
  const proj = new THREE.Matrix4();
  const lastProj = new THREE.Matrix4();
  let hasFrustum = false;
  let dirty = true;
  let closed = false;
  async function plant() {
    for (const kind of kinds) {
      if (closed) return;
      const file = `${kind}-${tier}`;
      const url = new URL(`../../../../../../art/world/gen/planting/${file}.glb`,import.meta.url);
      try {
        const asset = await loadGlb(url.href,file);
        const instances = plantedSpecimen(asset,kind,beds,clock,light.field);
        if (closed) { instances.dispose(); return; }
        rendered.push(instances);
        mesh.add(instances.group);
        if (hasFrustum) instances.update(frustum);
        dirty = true;
      } catch {
        // The soil keeps the cover readable when a specimen cannot be streamed.
      }
    }
  }
  void plant();
  return {
    mesh,
    update(ms: number, eye?: THREE.Camera) {
      clock.value = ms / 1000;
      light.update(ms);
      if (eye && rendered.length) {
        proj.multiplyMatrices(eye.projectionMatrix, eye.matrixWorldInverse);
        if (dirty || !hasFrustum || !proj.equals(lastProj)) {
          lastProj.copy(proj);
          frustum.setFromProjectionMatrix(proj);
          hasFrustum = true;
          dirty = false;
          for (const individual of rendered) individual.update(frustum);
        }
      }
    },
    dispose() {
      closed = true;
      for (const individual of rendered) individual.dispose();
      substrate.dispose(); mask.dispose(); receiver.dispose(); soil.dispose(); light.dispose();
    },
  };
}
