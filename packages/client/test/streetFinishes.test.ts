import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import { printFrame } from "../src/game/world/printFrame.ts";
import { exchangeGuides } from "../src/game/world/exchangeGuides.ts";
import { streetPlan } from "../src/game/world/streetPlan.ts";
import { receiverGeometry } from "../src/game/world/plates/geometry.ts";
import { baseDropFloor, OVERLOOK_UNDERCUT, overlookNorth, southOverlook } from "../src/game/world/overlook.ts";
import { platesFor } from "../src/game/world/plates/layout.ts";
import { generatedStreetKit } from "../src/game/world/kitDelivery.ts";
import { MODEL_TIERS } from "../src/game/world/modelTier.ts";
import { footprint, place, type KitDims } from "../src/game/world/placements.ts";
import { wallSill } from "../src/game/world/edgeStock.ts";

interface EdgeGlb {
  nodes: {matrix?: number[]; translation?: number[]; rotation?: number[]; scale?: number[]}[];
  meshes: {primitives: {attributes: {POSITION: number}}[]}[];
  accessors: {bufferView: number; componentType: number; count: number; byteOffset?: number}[];
  bufferViews: {byteOffset?: number; byteStride?: number}[];
}

test("the low toe of each casting stays inside its full surveyed footprint", () => {
  const kit: Record<string,KitDims> = JSON.parse(readFileSync(new URL("../../../art/world/world_table.json",import.meta.url),"utf8"));
  for (const part of ["wall_2m","wall_4m","frontage_rail_4m","service_fence_2m"]) {
    for (const yaw of [0,.37,2.15]) {
      const wall=place(part,"wall",4,5,yaw,{sx:1.15,solid:true});
      const sill=wallSill(wall,kit[part],kit.curb_2m);
      assert.ok(sill.elev+kit.curb_2m.bbox_max[1]*sill.sy<.04);
      for (const [x,y] of footprint(sill,kit.curb_2m)) {
        const u=(x-wall.x)*Math.cos(yaw)-(y-wall.y)*Math.sin(yaw);
        const v=(x-wall.x)*Math.sin(yaw)+(y-wall.y)*Math.cos(yaw);
        assert.ok(u>=kit[part].bbox_min[0]*wall.sx-1e-6 && u<=kit[part].bbox_max[0]*wall.sx+1e-6);
        assert.ok(v>=kit[part].bbox_min[2]-1e-6 && v<=kit[part].bbox_max[2]+1e-6);
      }
    }
  }
});

test("the exchange's eight inset lamps follow the scaled perimeter at both bases", () => {
  for (const sx of [.85, 1.2]) {
    const mark = { part: "shop_mark", x: 19, y: 44, sx };
    const lamps = exchangeGuides([mark, { ...mark, part: "floor_base" }]);
    assert.equal(new Set(lamps.map(p => [p.x,p.y].join(","))).size,8);
    for (const p of lamps) {
      const u = (p.x-mark.x)/sx, v = (p.y-mark.y)/sx;
      const distanceToLip = p.yaw ? Math.abs(Math.abs(u)-2.8) : Math.min(Math.abs(v+2.1),Math.abs(v-2.95));
      assert.ok(distanceToLip<.05);
    }
  }
});

test("every vertex of the cast street edges stays inside its surveyed kit envelope", () => {
  const kit: Record<string,KitDims> = JSON.parse(readFileSync(new URL("../../../art/world/world_table.json",import.meta.url),"utf8"));
  for (const part of ["wall_2m","wall_4m","wall_corner_in","wall_corner_out","wall_end","curb_2m","trench_edge_2m",
    "frontage_rail_4m","service_fence_2m"]) for (const tier of MODEL_TIERS) {
    assert.ok(generatedStreetKit.has(part));
    const entry = kit[part];
    const file = readFileSync(new URL(`../../../art/world/gen/streetkit/${part}-${tier}.glb`,import.meta.url));
    const jsonEnd = 20+file.readUInt32LE(12);
    const gltf: EdgeGlb = JSON.parse(file.toString("utf8",20,jsonEnd));
    for (const node of gltf.nodes) {
      assert.ok(!node.matrix && !node.translation && !node.rotation && !node.scale,"the loader needs frozen transforms");
    }
    const bounds = [[Infinity,Infinity,Infinity],[-Infinity,-Infinity,-Infinity]];
    for (const mesh of gltf.meshes) for (const primitive of mesh.primitives) {
      const accessor = gltf.accessors[primitive.attributes.POSITION];
      const view = gltf.bufferViews[accessor.bufferView];
      assert.equal(accessor.componentType,5126);
      for (let i=0; i<accessor.count; i++) for (let axis=0; axis<3; axis++) {
        const start=jsonEnd+8+(view.byteOffset??0)+(accessor.byteOffset??0)+i*(view.byteStride??12);
        const v=file.readFloatLE(start+axis*4);
        bounds[0][axis]=Math.min(v,bounds[0][axis]);
        bounds[1][axis]=Math.max(v,bounds[1][axis]);
      }
    }
    for (let axis=0; axis<3; axis++) {
      assert.ok(Math.abs(bounds[0][axis]-entry.bbox_min[axis])<.0001,part+" min");
      assert.ok(Math.abs(bounds[1][axis]-entry.bbox_max[axis])<.0001,part+" max");
    }
  }
});

for (const id of ["district", "backstreet"]) {
  const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));
  test(id + " confines architectural paintings to the lower city outside the playable deck", () => {
    const overlook = southOverlook(map);
    for (const tile of platesFor(map)) {
      const geometry = receiverGeometry(map, tile);
      const xyz = geometry.getAttribute("position"), frame = geometry.getAttribute("faceFrame");
      for (let i = 0; i < xyz.count; i++) {
        if (frame.getW(i) !== 0) continue;
        assert.ok(xyz.getY(i) < 0);
        assert.equal(frame.getZ(i), 1);
        // Inside the map the lower city shows only through the opening south of the bottom lane (overlook.ts).
        const opening = overlook !== null && xyz.getX(i) >= overlook.west && xyz.getX(i) <= overlook.east
          && xyz.getZ(i) >= overlookNorth(overlook, overlook.west) - OVERLOOK_UNDERCUT - 1e-3;
        // ... and through the two openings beside each base, over the lower street under them.
        const drop = map.bases.map(b => baseDropFloor(map, b)).some(f => xyz.getX(i) >= f.west - 1e-3 && xyz.getX(i) <= f.east + 1e-3
          && xyz.getZ(i) >= f.north - 1e-3 && xyz.getZ(i) <= f.south + 1e-3);
        assert.ok(opening || drop || xyz.getX(i) <= 0 || xyz.getZ(i) <= 0 || xyz.getX(i) >= map.width || xyz.getZ(i) >= map.height);
      }
      geometry.dispose();
    }
  });
  test(`${id} street lettering preserves its printed centre and has a positive, right-reading frame`, () => {
    const plan = streetPlan(map, []);
    for (const run of [...plan.lanes, ...plan.services]) for (const reflection of [1, -1]) {
      const a = Math.cos(run.angle), b = Math.sin(run.angle);
      const original = { a, b, c: -b * reflection, d: a * reflection, e: run.x, f: run.y };
      const c = printFrame(original, 3, -0.4);
      assert.ok(c.a * c.d - c.b * c.c > 0);
      assert.ok(c.a >= 0.49 && c.d >= 0.49);
      assert.ok(Math.abs(c.e + c.a * 3 - c.c * 0.4 - (original.e + a * 3 - original.c * 0.4)) < 1e-9);
      assert.ok(Math.abs(c.f + c.b * 3 - c.d * 0.4 - (original.f + b * 3 - original.d * 0.4)) < 1e-9);
    }
  });
}

test("the Node shops and both exchange arcades keep their full footprint on the closed bank", async () => {
  const { planWorld, sampleField } = await import("../src/game/worldPlan.ts");
  const { exchangeArcades } = await import("../src/game/world/plates/arcade.ts");
  const { nodeShops } = await import("../src/game/world/plates/nodeShops.ts");
  const { bayPoint } = await import("../src/game/world/shopPlan.ts");
  const kit = JSON.parse(readFileSync(new URL("../../../art/world/world_table.json", import.meta.url), "utf8"));
  delete kit._doc;
  for (const id of ["district", "backstreet"]) {
    const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));
    const plan = planWorld(map, { kit });
    for (const part of ["wall_2m","wall_4m","frontage_rail_4m","service_fence_2m"]) {
      assert.ok(plan.placements.some(p => p.layer==="wall" && p.part===part),id+" needs "+part);
    }
    const banks = exchangeArcades(map, plan);
    for (const base of map.bases) assert.ok(banks.some(b => Math.hypot(b.x - base.x, b.y - base.y) < base.r + 5));
    const shops = nodeShops(map, plan);
    assert.ok(shops.length > 0);
    for (const bay of [...banks, ...shops]) {
      for (const u of [-0.5, -0.25, 0, 0.25, 0.5]) for (const v of [-0.5, 0, 0.5]) {
        const [x, z] = bayPoint(bay, u * bay.width, v * bay.depth);
        assert.ok(sampleField(plan.walk, x, z) > 0, `${id} ${bay.kind} at ${x}, ${z}`);
      }
    }
  }
});
