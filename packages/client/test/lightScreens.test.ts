import { test } from "node:test";
import assert from "node:assert/strict";
import { lightScreens,type Shadow } from "../src/game/world/lightScreens.ts";
import { place } from "../src/game/world/placements.ts";
import { KIT_TABLE } from "../src/game/worldLibrary.ts";

function dark(shadows:Shadow[], x:number, z:number):boolean {
  return shadows.some(q=>{
    const signs=new Set<number>();
    for (let a=0;a<8;a+=2) {
      const b=(a+2)%8;
      const cross=(q[b]-q[a])*(z-q[a+1])-(q[b+1]-q[a+1])*(x-q[a]);
      if (Math.abs(cross)>1e-6) signs.add(Math.sign(cross));
    }
    return signs.size===1;
  });
}

test("a window pool can straddle an opaque parapet without bleeding through its foot",()=>{
  const cast=lightScreens([place("wall_4m","wall",12,8,0)],KIT_TABLE);
  const low=cast({x:12,y:1,z:7},12,11,3);
  assert.equal(dark(low,12,11),true);
  assert.equal(dark(low,12,7.8),false);
  assert.equal(dark(cast({x:12,y:3,z:7},12,11,3),12,11),false);
  assert.equal(dark(cast({x:16,y:1,z:7},16,11,3),16,11),false);
});
