// The ground audit (src/game/world/groundAudit) of every placed object of District and Backstreet against the drawn
// ground, the walkable area and its neighbours, from the installed models. Nothing may float, hang over an open drop,
// sink or stand in the walkable area beyond the open findings listed here, and no lamp, street piece, bench, planter,
// van, booth or sign may stand in a kerb's or rail's part above the deck, a house, a front, the kit or another piece
// (clash), nor two lamp posts of any rule closer than their spacing (crowded); the measured findings (loose parts in a
// model, size beside a figure, a back turned to the street, two pieces in one place) may only get fewer.
// Table of every finding: node packages/client/scripts/groundAudit/report.ts [district|backstreet]
import assert from "node:assert/strict";
import { test } from "node:test";
import { auditMap, findingCounts } from "../scripts/groundAudit/audit.ts";
import { modelShape } from "../src/game/world/groundAudit/shape.ts";

/** Open findings per "piece rule". */
const OPEN: Record<"district" | "backstreet", Record<string, number>> = {
  district: {},
  backstreet: {
    "sign_opaline floats": 1,
  },
};
/** Pieces whose ground footprints run more than 0.3 m into each other. */
const OVERLAPS = { district: 25, backstreet: 19 };

for (const id of ["district", "backstreet"] as const) {
  test(`${id}: every placed object stands on what is drawn under it`, () => {
    let overlaps = 0;
    for (const [key, count] of Object.entries(findingCounts(auditMap(id)))) {
      if (key.endsWith(" overlap")) overlaps += count;
      else assert.ok(count <= (OPEN[id][key] ?? 0), `${id} ${key}: ${count}, open list ${OPEN[id][key] ?? 0}`);
    }
    assert.ok(overlaps <= OVERLAPS[id], `${id}: ${overlaps} pieces run into a neighbour, at most ${OVERLAPS[id]}`);
  });
}

test("a lantern head above its foot with nothing between is a loose part; every leg is a foot", () => {
  // Two legs (0.1 m cubes 1 m apart) and a head 0.5 m above the floor that touches neither.
  const cube = (x: number, y: number, z: number, s: number): number[] =>
    [0, 1].flatMap(a => [0, 1].flatMap(b => [0, 1].flatMap(c => [x + a * s, y + b * s, z + c * s])));
  const positions = new Float32Array([...cube(0, 0, 0, 0.1), ...cube(1, 0, 0, 0.1), ...cube(0.4, 0.6, 0, 0.3)]);
  const faces = [0, 1, 2, 1, 3, 2, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 3, 6, 3, 7, 6];
  const triangles = new Uint32Array([0, 8, 16].flatMap(o => faces.map(f => f + o)));
  const shape = modelShape(positions, triangles);
  assert.equal(shape.loose.length, 1);
  assert.deepEqual(shape.loose[0].min.map(v => Number(v.toFixed(2))), [0.4, 0.6, 0]);
  const feetX = new Set(shape.feet.map(i => Math.round(positions[i * 3])));
  assert.deepEqual([...feetX].sort(), [0, 1]);
});
