import { test } from "node:test";
import assert from "node:assert/strict";
import { buildingDetail } from "../src/game/world/buildings/detail.ts";
import { surveyRoutes } from "../scripts/worldSurvey/routes.ts";
import { readFileSync } from "node:fs";
import type { MapData } from "@cyberlane/protocol";

test("zoom and quality limit the finest architecture requested for a plot", () => {
  assert.equal(buildingDetail("low",0,15),0);
  assert.equal(buildingDetail("medium",0,15),1);
  assert.equal(buildingDetail("high",2,15),3);
  assert.equal(buildingDetail("high",2,26),3);
  assert.equal(buildingDetail("high",2,31),1);
  assert.equal(buildingDetail("high",25,15),3);
  assert.equal(buildingDetail("high",50,15),1);
  assert.equal(buildingDetail("high",85,15),0);
});

for (const id of ["district","backstreet"]) {
  test(id+" camera survey visits the complete road network, camp yards and forecourts", () => {
    const map: MapData = JSON.parse(readFileSync("content/maps/"+id+".json","utf8"));
    const routes = surveyRoutes(map);
    assert.equal(routes.length, map.bases.length + map.camps.length + map.lanes.length + map.objectives.length +
      map.walkable.filter(s => s.shape === "capsule" && s.tag !== "lane").length);
    assert.equal(new Set(routes.map(r => r.name)).size,routes.length);
    for (const r of routes) {
      assert.ok(r.poses.length > 1);
      r.poses.slice(1).forEach(([x,z],i) => assert.ok(Math.hypot(x-r.poses[i][0],z-r.poses[i][1]) <= 1.052));
    }
  });
}
