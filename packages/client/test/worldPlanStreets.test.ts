import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData } from "@cyberlane/sim";
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import district from "../../../content/maps/district.json" with { type: "json" };
import kitTable from "../../../art/world/world_table.json" with { type: "json" };
import { exactDistance, planWorld, ROOF_Y } from "../src/game/worldPlan.ts";
import type { KitDims } from "../src/game/worldPlan.ts";
import { cityPlan } from "../src/game/world/cityPlan.ts";
import { approachAt, laneEdgeAt, streetPlan } from "../src/game/world/streetPlan.ts";
import { PORT_TEXT } from "../src/game/world/framePort.ts";

const kit = Object.fromEntries(Object.entries(kitTable).filter(([name]) => name !== "_doc")) as unknown as Record<string, KitDims>;

test("Backstreet keeps the Team A re-entry title on its apron clear of the Credence field", () => {
  const map = backstreet as unknown as MapData;
  const streets = streetPlan(map, planWorld(map, { kit }).placements);
  const apron = streets.aprons.find(a => a.team === "A");
  const shop = streets.shops[0];
  assert.ok(apron && shop);
  const titleSize = 0.58;
  const fieldBottom = shop.y + 2.95 * shop.sx;
  const titleTop = apron.framePort.y - titleSize;
  assert.ok(titleTop > fieldBottom);
  assert.ok(titleTop > apron.y && apron.framePort.y < apron.y + apron.depth);
  assert.ok(apron.framePort.x > apron.x && apron.framePort.x < apron.x + apron.width);
});

for (const data of [district, backstreet]) {
  const map = data as unknown as MapData;
  test(map.name + " assigns both approach colours by distance along each lane", () => {
    const plan = planWorld(map, { kit });
    const streets = streetPlan(map, plan.placements);
    assert.equal(streets.sites.length, map.structures.length + map.camps.length + map.objectives.length);
    assert.equal(streets.aprons.length, map.bases.length);
    assert.equal(streets.shops.length, 2);
    for (const apron of streets.aprons) {
      const left = apron.framePort.x, top = apron.framePort.y - 0.47;
      const right = left + PORT_TEXT.width, bottom = top + PORT_TEXT.depth;
      for (const seat of apron.spawns) {
        assert.ok(right < seat.x-1.54 || left > seat.x+1.54 || bottom < seat.y-1.54 || top > seat.y+1.54,
          map.id+" berth touches the "+apron.team+" title");
      }
      for (const shop of streets.shops) {
        assert.ok(right < shop.x-2.8*shop.sx || left > shop.x+2.8*shop.sx ||
          bottom < shop.y-2.1*shop.sx || top > shop.y+2.95*shop.sx,
          map.id+" exchange touches the "+apron.team+" title");
      }
    }
    for (const lane of map.lanes) {
      const runs = streets.lanes.filter(r => r.name === lane.id.toUpperCase());
      assert.equal(runs.length, lane.waypoints.length - 1);
      let distance = 0;
      for (const r of runs) {
        assert.equal(r.station, distance);
        for (const t of [0.23, 0.77]) {
          const along = r.length * t;
          const x = r.x + along * Math.cos(r.angle) - r.radius * Math.sin(r.angle);
          const y = r.y + along * Math.sin(r.angle) + r.radius * Math.cos(r.angle);
          assert.equal(laneEdgeAt(streets.lanes, x, y), approachAt(r, along));
        }
        distance += r.length;
      }
      assert.equal(runs[0].middle, distance / 2);
      assert.equal(approachAt(runs[0], 0), "A");
      assert.equal(approachAt(runs[runs.length - 1], runs[runs.length - 1].length), "B");
    }
    assert.equal(laneEdgeAt(streets.lanes, -20, -20), undefined);
  });

  test(map.name + " keeps every building and its camera-side projection clear of play", () => {
    const plan = planWorld(map, { kit });
    const buildings = cityPlan(map, plan, kit);
    assert.deepEqual(buildings, cityPlan(map, plan, kit));
    assert.ok(buildings.some(b => b.bottom === ROOF_Y));
    assert.ok(buildings.some(b => b.bottom < 0));
    for (const b of buildings) {
      // A one-metre allowance covers the roof housing on the main building.
      const top = Math.max(0, b.bottom + b.height + 1);
      const left = Math.max(0, b.x - b.width / 2 - 0.45 * top);
      const right = Math.min(map.width, b.x + b.width / 2 + 0.45 * top);
      const north = Math.max(0, b.y - b.depth / 2 - top * 1.2);
      const south = Math.min(map.height, b.y + b.depth / 2);
      for (let y = north; y <= south; y += 0.5) {
        for (let x = left; x <= right; x += 0.5) {
          assert.ok(exactDistance(map, x, y) > 0, "building projects onto open ground at " + x + "," + y);
        }
      }
    }
  });
}
