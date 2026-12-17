import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import district from "../../../content/maps/district.json" with {type:"json"};
import backstreet from "../../../content/maps/backstreet.json" with {type:"json"};
import { KIT_TABLE } from "../src/game/worldLibrary.ts";
import { planWorld } from "../src/game/worldPlan.ts";
import { shopPlan } from "../src/game/world/shopPlan.ts";
import { buildingPlaces } from "../src/game/world/buildings/layout.ts";
import { frontageSurvey } from "../src/game/world/buildings/frontageSurvey.ts";
import { pocketDimensions,envelopes,type PocketKind } from "../src/game/world/buildings/dimensions.ts";
import catalog from "../src/game/world/buildings/windowCatalog.json" with {type:"json"};
import { buildingLights } from "../src/game/world/buildings/windowSockets.ts";
import {buildingNames} from "../src/game/world/buildings/catalog.ts";
import {buildingFiles} from "../src/game/world/buildings/lodFiles.ts";
import {lowerCityPlaces} from "../src/game/world/buildings/lowerCity.ts";
import { StreetEdge } from "../src/game/world/buildings/edges.ts";

test("fronts along a curved closed bank follow its length through the wrap",() => {
  const edge = new StreetEdge([0,0,8,0,8,4,0,4]);
  assert.equal(edge.length,24);
  assert.deepEqual(edge.at(-2),edge.at(22));
  const face = edge.frame(4,3);
  assert.deepEqual([face.x,face.y,Math.abs(face.nx),face.ny],[4,0,0,1]);
});

test("window and machine light sockets remain on their installed envelope at any heading",() => {
  const yaw = -.72, c = Math.cos(yaw),s = Math.sin(yaw);
  for (const kind of buildingNames) {
    const [w,d,h] = envelopes[kind];
    const site = {x:12,y:25,bottom:.9,width:w*.83,depth:d*.83,height:h*.83,yaw,kind};
    const lights = buildingLights(site);
    assert.ok(lights.length,kind);
    for (const l of lights) {
      const dx = l.x-site.x, dz = l.z-site.y;
      assert.ok(Math.abs(dx*c-dz*s)<=site.width/2+.002 && Math.abs(dx*s+dz*c)<=site.depth/2+.002,kind);
      assert.ok(l.y>=site.bottom-.002 && l.y<=site.bottom+site.height+.002,kind);
      assert.ok(l.power>0 && l.power<=1 && l.rgb.every(v=>Number.isInteger(v) && v>=0 && v<=255),kind);
      assert.ok(Math.abs(Math.hypot(l.nx,l.nz)-1)<.001,kind);
    }
  }
});

test("the high close-up refines the hero block without fetching an unused third shell",() => {
  assert.deepEqual(buildingFiles("bao-corner","high")?.variants,["bao-corner-medium.glb","bao-corner-medium.glb","bao-corner-high.glb"]);
  assert.deepEqual(buildingFiles("bao-corner","medium")?.variants,["bao-corner-low.glb","bao-corner-medium.glb"]);
  assert.deepEqual(buildingFiles("wash-line","low")?.variants,["wash-line-low.glb"]);
  assert.deepEqual([...new Set(buildingFiles("tenement","high")?.variants)],["tenement-medium.glb","tenement-high.glb"]);
  assert.equal(buildingFiles("holdfast","high")?.variants.at(-1),"holdfast-ultra.glb");
  assert.deepEqual(buildingFiles("parts-locker","low")?.variants,["parts-locker-low.glb"]);
});

for (const kind of Object.keys(pocketDimensions) as PocketKind[]) {
  test(kind+" uses its streamed native shell and measured window sockets",() => {
    const [width,depth,height] = pocketDimensions[kind];
    const [x,y,z]=catalog[kind].spans;
    const ratios=[width/x,height/y,depth/z];
    assert.ok(Math.min(...ratios)/Math.max(...ratios)>.98,kind);
    assert.deepEqual([...new Set(buildingFiles(kind,"high")?.variants)].slice(0,2),[kind+"-medium.glb",kind+"-high.glb"]);
    const site = { x:12,y:25,bottom:3.5,width,depth,height,yaw:Math.PI/2,kind };
    const sockets = buildingLights(site);
    assert.equal(sockets.length,catalog[kind].lights.length);
    assert.ok(sockets.length>0);
  });
}

for (const data of [district,backstreet]) test(data.name+" has frontages and small lots around every buildable street",() => {
  const map = data as unknown as MapData;
  const plan = planWorld(map,{kit:KIT_TABLE});
  const buildings = buildingPlaces(map,plan,KIT_TABLE,shopPlan(map,plan,KIT_TABLE));
  assert.equal([...buildings,...lowerCityPlaces(map)].filter(p=>p.kind==="corner-house").length,1,
    "the pale corner apartment has a single address across the deck and its lower city");
  for (const c of map.camps.filter(c=>c.type==="discs")) {
    const food = buildings.filter(p=>["bao-corner","bao","bao-arcade","canteen-window"].includes(p.kind) &&
      Math.hypot(c.x-p.x,c.y-p.y)<12);
    assert.deepEqual(food.map(b=>b.kind),["bao-corner"],c.id);
    const kitchen = food[0];
    assert.ok(kitchen.y < c.y - 4 && Math.abs(kitchen.x - c.x) > 3, c.id+" exposes its upper serving window beside the scoreboard");
  }
  const {summary} = frontageSurvey(map,plan.loops,buildings);
  const minimum: Record<string,number> = {lane:.69,base:.68,alley:.59,pit:.50,trench:.59,pocket:.47,link:.58};
  for (const [tag,v] of Object.entries(summary)) {
    const usable = v.metres-v.offDeck;
    assert.ok(v.architecture>minimum[tag]*usable,`${tag} has ${Math.round(v.architecture)} m of main facade along ${Math.round(usable)} m`);
    assert.ok((v.architecture+v.annex+v.fixture)>.79*usable,tag);
    assert.ok(v.litFront>.52*usable,`${tag} windows face the street`);
    assert.ok(v.longestBlank<6.2,`${tag} has an empty stretch ${v.longestBlank} m long`);
  }
  for (const kind of ["kestrel-garage","bao-corner","wash-terrace","credence-gallery","vehicle"]) {
    assert.ok(buildings.some(b=>b.kind===kind),kind);
  }
});
