import { test } from "node:test";
import assert from "node:assert/strict";
import { residentialLots } from "../src/game/world/buildings/residences.ts";
import type { BuildingPlace } from "../src/game/world/buildings/layout.ts";
import { envelopes } from "../src/game/world/buildings/dimensions.ts";
import { lowerCityPlaces } from "../src/game/world/buildings/lowerCity.ts";

test("neighbouring residential lots keep their footprints and carry individually generated rooflines",()=>{
  const row:BuildingPlace[]=[2,7,12,17,22,27,62].map(x=>({
    x,y:60,width:5,depth:4.5,height:5.6,yaw:.4,bottom:.89,kind:"tenement",
  }));
  const lots=row.map(plot=>({...plot}));
  residentialLots(row,envelopes);
  for (const [i, house] of row.entries()) {
    const limit=lots[i];
    assert.deepEqual([house.x,house.y,house.yaw,house.bottom],[limit.x,limit.y,limit.yaw,limit.bottom]);
    assert.ok(house.width<=limit.width+1e-8 && house.depth<=limit.depth+1e-8 && house.height<=limit.height+1e-8);
    const [w,d,h]=envelopes[house.kind];
    assert.ok(Math.abs(house.width/w-house.depth/d)<1e-8 && Math.abs(house.width/w-house.height/h)<1e-8);
  }
  assert.equal(new Set(row.slice(0,6).map(p=>p.kind)).size,6);
  assert.equal(row[6].kind,"tenement");
});

test("both levels of the exterior galleries share a screen-width clearance between identical fronts", () => {
  for (const map of [{width:240,height:150},{width:240,height:82}]) {
    const places=lowerCityPlaces(map);
    for (const [i,a] of places.entries()) for (const b of places.slice(0,i)) {
      if (a.kind===b.kind) assert.ok(((a.x-b.x)/46)**2+((a.y-b.y)/33)**2 >= 1,a.kind);
    }
  }
});

test("looking over the quay cannot expose a second copy of a neighbouring upper-street shop", () => {
  const map = {width:240,height:150};
  const gallery = lowerCityPlaces(map)[2];
  const upper = {...gallery, y:3, bottom:0.79};
  const opposite = lowerCityPlaces(map, [upper]).filter(p => p.kind === upper.kind);
  assert.ok(opposite.length > 0);
  assert.ok(opposite.every(p => ((p.x-upper.x)/46)**2 + ((p.y-upper.y)/33)**2 >= 1));
});
