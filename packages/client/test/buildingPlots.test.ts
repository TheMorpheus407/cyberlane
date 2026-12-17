import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import type { MapData } from "@cyberlane/sim";
import data from "../../../content/maps/district.json" with { type: "json" };
import table from "../../../art/world/world_table.json" with { type: "json" };
import { buildingNames } from "../src/game/world/buildings/catalog.ts";
import { buildingPlaces } from "../src/game/world/buildings/layout.ts";
import { Plots } from "../src/game/world/buildings/plots.ts";
import { bayBounds, shopPlan } from "../src/game/world/shopPlan.ts";
import { planWorld, type KitDims } from "../src/game/worldPlan.ts";

interface BuildingFile {
  nodes: { matrix?: number[]; scale?: number[]; rotation?: number[] }[];
  meshes: { primitives: { attributes: { POSITION: number } }[] }[];
  accessors: { min: number[]; max: number[] }[];
}

test("parallel diagonal fronts may share a bounding box while keeping their actual clearance", () => {
  const plots = new Plots();
  const wall = { x: 0,y: 0,yaw: Math.PI/4,width: 5,depth: .5,height: 1 };
  plots.add(wall);
  const nearby = { ...wall, x: .45,y: .45 };
  assert.ok(plots.available(nearby,bayBounds(nearby)));
  const inside = { ...wall, x: .25,y: .25 };
  assert.equal(plots.available(inside,bayBounds(inside)),false);
});

test("delivered buildings fill at least 90% of each plot dimension with uniform scaling", () => {
  const map = data as unknown as MapData;
  const kit = Object.fromEntries(Object.entries(table).filter(([k]) => k !== "_doc")) as unknown as Record<string,KitDims>;
  const plan = planWorld(map,{ kit });
  const places = buildingPlaces(map,plan,kit,shopPlan(map,plan,kit));
  for (const name of buildingNames) {
    const site = places.find(p => p.kind === name);
    assert.ok(site,name);
    for (const lod of ["low","medium","high"]) {
      const path = new URL(`../../../art/world/gen/buildings/${name}-${lod}.glb`,import.meta.url);
      const file = readFileSync(path);
      const glb: BuildingFile = JSON.parse(file.toString("utf8",20,20+file.readUint32LE(12)));
      assert.ok(glb.nodes.every(n => !n.matrix && !n.scale && !n.rotation), "native blocks have baked transforms");
      const bounds = glb.meshes.flatMap(m => m.primitives.map(p => glb.accessors[p.attributes.POSITION]));
      const spans = [0,1,2].map(k => Math.max(...bounds.map(b => b.max[k]))-Math.min(...bounds.map(b => b.min[k])));
      const limits: number[] = [site.width,site.height,site.depth].map((limit,k) => limit/spans[k]);
      const occupancy: number = Math.min(...limits)/Math.max(...limits);
      assert.ok(occupancy >= .90,`${name} ${lod} fills ${(100*occupancy).toFixed(1)}% of its limiting dimension`);
    }
  }
});
