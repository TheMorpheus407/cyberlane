import assert from "node:assert/strict";
import test from "node:test";
import { buildingFiles } from "../src/game/world/buildings/lodFiles.ts";
import type { BuildingPlace } from "../src/game/world/buildings/layout.ts";
import { plantedFurniture } from "../src/game/world/buildings/plantedFurniture.ts";

test("neighbouring troughs have three native forms within the reserved plots",() => {
  const places: BuildingPlace[] = [2,5,8,11,14,17].map(x => ({
    kind:"planter",x,y:3,bottom:.32,yaw:.2,width:2.1,depth:.95,height:1.23,
  }));
  const geometry = places.map(({kind: _kind,...rest})=>rest);
  plantedFurniture(places);
  assert.deepEqual(places.map(({kind: _kind,...rest})=>rest),geometry);
  assert.equal(new Set(places.slice(0,3).map(p=>p.kind)).size,3);
  for (let i=1;i<places.length;i++) assert.notEqual(places[i-1].kind,places[i].kind);
});

for (const kind of ["planter","planter-hazel","planter-rain"]) {
  test(kind+" streams its own nursery model at each quality",() => {
    for (const quality of ["low","medium","high"] as const) {
      const files=buildingFiles(kind,quality);
      assert.ok(files);
      assert.equal(files.family,"furniture");
      assert.equal(files.variants.at(-1),`${kind}-${quality==="high" ? "ultra" : quality}.glb`);
    }
  });
}
