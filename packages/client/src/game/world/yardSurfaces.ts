import * as THREE from "three";
import type { MapData } from "@cyberlane/protocol";
import { loadGlb } from "../glb.ts";
import { BuildingMesh } from "./buildings/mesh.ts";
import { streamTexture } from "./streamTexture.ts";
import { objectiveMounts, yardSurfacePlan } from "./yardSurfacePlan.ts";

export function yardSurfaces(map: MapData,low: boolean) {
  const plan=yardSurfacePlan(map);
  if (!plan) return null;
  const regions=plan.regions.map(c => new THREE.Vector4(c.x,c.z,c.radius,c.stock));
  const index=new THREE.DataTexture(plan.lookup,map.width,map.height,THREE.RedFormat);
  index.minFilter=index.magFilter=THREE.NearestFilter;
  index.needsUpdate=true;
  const url=low ? new URL("../../../../../art/world/gen/yards/works-low.webp",import.meta.url)
    : new URL("../../../../../art/world/gen/yards/works.webp",import.meta.url);
  const atlas=streamTexture(url.href,"#313a44");
  atlas.flipY=false;
  atlas.anisotropy=low ? 1 : 4;
  const group=new THREE.Group();
  group.matrixAutoUpdate = false;
  group.matrixWorldAutoUpdate = false;
  const hardware: BuildingMesh[]=[];
  let disposed=false;
  for (const site of objectiveMounts(map)) {
    const stem=site.kind+(low ? "-low" : "-high");
    const url = new URL(`../../../../../art/world/gen/planting/${stem}.glb`,import.meta.url);
    void loadGlb(url.href,stem).then(asset => {
      const mount=new BuildingMesh(asset,1);
      if (disposed) {mount.dispose();return;}
      mount.draw([site]);
      mount.enableFrustumCull(6);
      hardware.push(mount);
      group.add(mount.group);
    }).catch(() => { /* The painted service surface remains visible during network failures. */ });
  }
  return { group,atlas,index,regions, dispose(){
    disposed=true;
    for (const mount of hardware) mount.dispose();
    atlas.dispose();index.dispose();
  } };
}

export type YardSurfaces=NonNullable<ReturnType<typeof yardSurfaces>>;

export const YARD_STOCK = `
  #ifdef SERVICE_COURTS
    uniform sampler2D yardIndex;
    uniform sampler2D yardAtlas;
    uniform vec4 serviceCourts[SERVICE_COURTS];
    vec3 yardCoat(vec3 stock,vec2 xz){
      int i=int(texture2D(yardIndex,xz/mapSize).r*255.+.5)-1;
      if(i<0) return stock;
      vec4 court=serviceCourts[i];
      vec2 p=(xz-court.xy)/court.z;
      float edge=1.-smoothstep(.74,1.,length(p));
      vec2 cell=vec2(mod(court.w,4.),floor(court.w/4.));
      vec2 uv=(cell+.5+.48*clamp(p,-1.,1.))/vec2(4.,2.);
      return mix(stock,texture2D(yardAtlas,uv).rgb,edge*.93);
    }
  #endif
`;
