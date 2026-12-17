import type { MapData } from "@cyberlane/protocol";
import {exactDistance} from "../fields.ts";
import {seededRandom} from "../random.ts";
import {envelopes,type BuildingKind} from "./dimensions.ts";
import type {PlaceOnPlot} from "./streetside.ts";

/** Rear streets share a building line. A utility or garden court breaks up each group of houses. */
export function blockCourts(map: MapData,add: PlaceOnPlot): void {
  const random = seededRandom(map.height*713+549);
  const neighbourhoods = [
    ["rail-terrace","tenement","courtyard","stair-hall"],["service-row","holdfast","substation","vehicle"],
    ["wash-terrace","longwave","courtyard","planter"],["market-hall","tenement","longwave","bench"],
  ] as const;
  let row = 0;
  for (let y=4.25;y<map.height-2;y+=8.8+random()*1.9,row++) {
    let section = row%3;
    for (let x=4+random()*3; x<map.width-3; x+=17.8+random()*6.4,section++) {
      if (exactDistance(map,x,y)<7.4) continue;
      const block = neighbourhoods[(section+Math.floor(y/20))%neighbourhoods.length];
      const yaw = (row%3===1 ? Math.PI : 0)+(random()-.5)*.10;
      const s = Math.sin(yaw), c = Math.cos(yaw);
      function put(across: number,depth: number,kind: BuildingKind,scale: number): boolean {
        const site = {x:x+c*across+s*depth,y:y-s*across+c*depth,yaw};
        if (exactDistance(map,site.x,site.y)<4+envelopes[kind][2]*scale*.5) return false;
        return add(site,kind,.7,scale);
      }
      const scale = .83+random()*.20, first = section%4===1 ? block[2] : block[0];
      if (!put(0,0,first,scale)) continue;
      const second = block[1];
      put((envelopes[first][0]*scale+envelopes[second][0])/2+.35,.2,second,.95);
      put(-envelopes[first][0]*scale/2-1.6,.8,block[3],.91);
    }
  }
}
