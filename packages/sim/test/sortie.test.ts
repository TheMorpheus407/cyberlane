// The sortie (balance round 3, what a player feels): an Operative that leaves its base walks faster for a few
// seconds, until it takes damage. It shortens the way back after a respawn, a purchase and an Uplink.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hashWorld } from "../src/index.ts";
import { hit, operative, place, run, scene, send } from "./helpers.ts";

const SORTIE = { base: { sortie: { haste: 1, seconds: 8 } } };

function walkOut(options: Parameters<typeof scene>[0], ticks: number): { x: number; s: ReturnType<typeof scene> } {
  const s = scene(options);
  const a = operative(s, 0);
  place(s, a, 12, 20);
  send(s, 0, { type: "move", x: 66, y: 20 });
  run(s, ticks);
  return { x: a.x, s };
}

test("sortie: leaving the base at twice the speed for eight seconds, then at the normal speed", () => {
  const plain = walkOut({}, 240);
  const fast = walkOut({ sortie: true, balance: SORTIE }, 240);
  // The base disc ends at x 18. Without the rule: 5 m/s for 8 s. With it: 10 m/s until 8 s after the edge.
  assert.ok(plain.x > 50 && plain.x < 53, `without the sortie: ${plain.x.toFixed(1)}`);
  assert.ok(Math.abs(operative(plain.s, 0).speed * 30 - 5) < 1e-9);
  const a = operative(fast.s, 0);
  assert.equal(a.x, 66, "with it the Operative has arrived");
  const mid = walkOut({ sortie: true, balance: SORTIE }, 90);
  assert.ok(mid.x > 40 && mid.x < 43, `after three seconds at 10 m/s: ${mid.x.toFixed(1)}`);
  assert.ok(Math.abs(operative(mid.s, 0).speed * 30 - 10) < 1e-9);
  const late = walkOut({ sortie: true, balance: { base: { sortie: { haste: 1, seconds: 2 } } } }, 150);
  assert.ok(Math.abs(operative(late.s, 0).speed * 30 - 5) < 1e-9, "the clock ran out");
  assert.ok(late.x > 48 && late.x < 52, `two seconds fast after the edge, the rest at 5 m/s: ${late.x.toFixed(1)}`);
});

test("sortie: damage ends it, the base arms it again, and a world without the rule is the world from before", () => {
  const s = scene({ sortie: true, balance: SORTIE });
  const a = operative(s, 0);
  const b = operative(s, 2);
  place(s, a, 12, 20);
  place(s, b, 60, 30);
  send(s, 0, { type: "move", x: 40, y: 20 });
  run(s, 45);
  assert.ok(Math.abs(a.speed * 30 - 10) < 1e-9);
  hit(s, a, 10, b);
  run(s, 2);
  assert.ok(Math.abs(a.speed * 30 - 5) < 1e-9, "a hit ends the sortie");
  send(s, 0, { type: "move", x: 12, y: 20 });
  run(s, 200);
  assert.ok(Math.abs(a.speed * 30 - 10) < 1e-9, "back in the base it is armed again");
  // Off (no entry, or zero seconds) is the same world tick for tick.
  const off = walkOut({ balance: { base: { sortie: { haste: 1, seconds: 0 } } } }, 120);
  const none = walkOut({}, 120);
  assert.equal(hashWorld(off.s.world), hashWorld(none.s.world));
});
