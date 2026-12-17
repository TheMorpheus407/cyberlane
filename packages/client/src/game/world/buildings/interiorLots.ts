import type {MapData} from "@cyberlane/protocol";
import {exactDistance} from "../fields.ts";
import {seededRandom} from "../random.ts";
import {envelopes,type BuildingKind} from "./dimensions.ts";
import type {BuildingPlace} from "./layout.ts";
import type {PlaceOnPlot} from "./streetside.ts";

const trades = [
  ["courtyard","wash-terrace","kestrel","rail-terrace","substation","tenement"],
  ["service-row","holdfast","courtyard","charge","market-hall","overvolt"],
  ["market-hall","longwave","rail-terrace","tenement","spotless","substation"],
  ["wash-terrace","bao-arcade","courtyard","substation","tenement","longwave"],
] as const;

/** One surviving corner apartment marks the home-side service district. Other blocks have their own roofline. */
export function heritageCorner(map: MapData,add: PlaceOnPlot): void {
  const point = {x:map.width*.13,y:map.height*.17};
  for (let radius=0;radius<26;radius+=2) for (let j=0;j<12;j++) {
    const x = point.x+radius*Math.cos(j*Math.PI/6),y = point.y+radius*Math.sin(j*Math.PI/6);
    if (exactDistance(map,x,y)<6.5) continue;
    if (add({x,y,yaw:.08},"corner-house",.5,1)) return;
  }
}

export function interiorLots(map: MapData,places: readonly BuildingPlace[],add: PlaceOnPlot): void {
  const random = seededRandom(map.width*47+map.height*113);
  let row=0;
  for (let y=3.6;y<map.height-2;y+=5.8+random()*2.2,row++) {
    for (let x=3.4+random()*2;x<map.width-3;x+=6.9+random()*3.8) {
      const z = y+(random()-.5)*1.8;
      const clearance = exactDistance(map,x,z);
      if (clearance<4.6) continue;
      const index = (Math.floor(x/28) + Math.floor(z/19))%trades.length;
      const kinds = trades[index],turn = Math.floor(random()*kinds.length);
      const rotation = row%3 === 1 ? Math.PI/2 : row%3===2 ? Math.PI : 0;
      const yaw = rotation+(random()-.5)*.13, scale=.80+random()*.27;
      let built = false;
      for (let k=0;k<kinds.length;k++) {
        const kind: BuildingKind = kinds[(k+turn)%kinds.length];
        if (clearance<4+envelopes[kind][2]*scale*.62) continue;
        const reach = Math.max(12,envelopes[kind][0]*1.7);
        if (places.some(p=>p.kind===kind && (p.x-x)**2+(p.y-z)**2<reach*reach)) continue;
        if (add({x,y:z,yaw},kind,.45,scale)) {built=true;break;}
      }
      // A failed infill plot becomes a small yard beside the building that constrained it.
      if (!built && random()<.43) add({x,y:z,yaw},row%3===0 ? "planter" : "vehicle",.35,.9);
    }
  }
}
