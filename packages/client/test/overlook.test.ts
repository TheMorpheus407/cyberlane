import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import { sampleField, walkField } from "../src/game/world/fields.ts";
import { boxInOverlook, inOverlook, overlookNorth, southOverlook } from "../src/game/world/overlook.ts";

const load = (id: string): MapData => JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`, import.meta.url), "utf8"));

test("District opens over the lower promenade behind the bottom lane's south balustrade, Backstreet nowhere", () => {
  assert.equal(southOverlook(load("backstreet")), null);
  const map = load("district");
  const o = southOverlook(map);
  assert.ok(o);
  const walk = walkField(map);
  for (let x = o.west + 0.5; x < o.east; x += 0.5) {
    const north = overlookNorth(o, x);
    // The opening begins behind the curb's wall, never on ground a unit can stand on, and not far behind it.
    assert.ok(sampleField(walk, x, north) > 0.4, `walkable ground in the opening at x ${x}`);
    assert.ok(sampleField(walk, x, north) < 1.0, `the opening starts far behind the curb at x ${x}`);
    assert.ok(inOverlook(o, x, north + 0.01) && !inOverlook(o, x, north - 0.01));
  }
  assert.ok(!inOverlook(o, o.west - 0.1, map.height - 1) && !inOverlook(o, o.east + 0.1, map.height - 1));
});

test("a box reaches into the opening if any part of it does", () => {
  const o = southOverlook(load("district"));
  assert.ok(o);
  const north = overlookNorth(o, o.apexX);
  assert.ok(boxInOverlook(o, { left: o.apexX - 2, right: o.apexX + 2, top: north - 4, bottom: north + 0.1 }));
  assert.ok(!boxInOverlook(o, { left: o.apexX - 2, right: o.apexX + 2, top: north - 4, bottom: north - 1.5 }));
  // West of the apex the edge lies further north: the box's west end is the one that reaches in.
  assert.ok(boxInOverlook(o, { left: o.west + 1, right: o.west + 9, top: 120, bottom: overlookNorth(o, o.west + 1) + 0.1 }));
  assert.ok(!boxInOverlook(o, { left: o.west - 9, right: o.west - 0.1, top: 120, bottom: 149 }));
});
