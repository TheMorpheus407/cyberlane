import catalog from "./windowCatalog.json" with { type:"json" };
import { envelopes } from "./dimensions.ts";
import {objectiveLampSockets} from "./objectiveLandmarks.ts";
import type { BuildingPlace } from "./layout.ts";
import { bayPoint } from "../shopPlan.ts";

export interface WindowSocket {
  x: number; y: number; z: number; width: number; height: number;
  rgb: readonly [number,number,number]; power: number; nx: number; nz: number;
}
const models: Record<string,{spans:number[];lights:number[][]}> = catalog;
const cache = new Map<string,{width:number;depth:number;height:number;lights:WindowSocket[]}>();

function localSockets(kind: BuildingPlace["kind"]) {
  let source = cache.get(kind);
  if (source) return source;
  const equipment = objectiveLampSockets(kind);
  if (equipment.length) {
    const [width,depth,height] = envelopes[kind];
    const srgb = (v: number) => Math.round(255*v**(1/2.2));
    const lights = equipment.map((l): WindowSocket => ({...l,nx:0,nz:1,rgb:[srgb(l.rgb[0]),srgb(l.rgb[1]),srgb(l.rgb[2])]}));
    source = {width,depth,height,lights};
  } else {
    const model = models[kind];
    if (!model) return undefined;
    const [width,height,depth] = model.spans;
    const lights = model.lights.map(([x,y,z,w,h,r,g,b,power,nx,nz]): WindowSocket =>
      ({x,y,z,width:w,height:h,rgb:[r,g,b],power,nx,nz}));
    source = {width,depth,height,lights};
  }
  cache.set(kind,source);
  return source;
}

/** Matches the uniform fit used by BuildingMesh, including the lower city's deck elevation. */
export function buildingLights(site: BuildingPlace): WindowSocket[] {
  const local = localSockets(site.kind);
  if (!local) return [];
  const scale = Math.min(site.width/local.width,site.height/local.height,site.depth/local.depth);
  const c = Math.cos(site.yaw), s = Math.sin(site.yaw);
  return local.lights.map(l => {
    const [x,z] = bayPoint(site,l.x*scale,l.z*scale);
    return {...l,x,y:site.bottom+l.y*scale,z,width:l.width*scale,height:l.height*scale,
      nx:c*l.nx+s*l.nz,nz:-s*l.nx+c*l.nz};
  });
}
