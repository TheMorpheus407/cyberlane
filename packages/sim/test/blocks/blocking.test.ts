// What a Wall or an Enclosure stops is bought (blocking is an effect one buys): movement and projectiles, each
// for nobody, for everyone, or for the enemy team only. The Portal stops nothing and arms after half a second.
import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, orderAttack, place, run, scene, send, view } from "../helpers.ts";
import { active, cast, equip, errorsOf, recharge, total, A, B } from "../programs.ts";

type Stops = "none" | "all" | "enemy";

function wall(id: string, stopsMove: Stops, stopsShots: Stops, integrity = 0, width = 6): ReturnType<typeof active> {
  return active(id, [{ block: "wld.wall", range: 10, width, seconds: 6, integrity, stopsMove, stopsShots }]);
}

const LINE_SHOT = active("shot", [{ block: "del.line", range: 16, width: 0.6, speed: 20, onHit: [{ block: "dmg.direct", amount: 120, type: "override" }] }]);
const BLAST = active("blast", [{ block: "del.circle", range: 16, radius: 2.5, effects: [{ block: "dmg.direct", amount: 70, type: "override" }] }]);

/** A stands at x 35, B at 47, A's wall across the lane at x 41. Returns both bodies. */
function acrossAWall(stopsMove: Stops, stopsShots: Stops, integrity = 0, width = 6) {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [wall("wall", stopsMove, stopsShots, integrity, width), LINE_SHOT]);
  equip(s, B, [LINE_SHOT, BLAST]);
  place(s, a, 35, 20);
  place(s, b, 47, 20);
  cast(s, A, "wall", { x: 41, y: 20 });
  run(s, 3);
  return { s, a, b };
}

test("blocking: the default Wall is the Wall from before the ruling: it stops everyone's movement and no projectile", () => {
  const before = active("w", [{ block: "wld.wall", range: 10, width: 6, seconds: 6, integrity: 0 }]);
  assert.equal(total([before]), total([wall("w", "all", "none")]), "the defaults are all and none");
  const { s, a, b } = acrossAWall("all", "none");
  send(s, B, { type: "move", x: 36, y: 20 });
  send(s, A, { type: "move", x: 46, y: 20 });
  run(s, 40);
  assert.ok(b.x > 41.2, `the enemy is stopped: b.x=${b.x.toFixed(2)}`);
  assert.ok(a.x < 40.8, `the owner is stopped by their own wall: a.x=${a.x.toFixed(2)}`);
  const hp = a.hp;
  cast(s, B, "shot", { x: 35, y: 20 });
  run(s, 25);
  assert.ok(hp - a.hp > 100, "a line shot flies through a wall that stops no projectile");
});

test("blocking: a Wall that stops only the enemy team's movement lets its own team walk through", () => {
  const { s, a, b } = acrossAWall("enemy", "none");
  send(s, B, { type: "move", x: 36, y: 20 });
  send(s, A, { type: "move", x: 45, y: 20 });
  run(s, 60);
  assert.ok(b.x > 41.2, `the enemy is stopped: b.x=${b.x.toFixed(2)}`);
  assert.ok(a.x > 42, `the owner walked through: a.x=${a.x.toFixed(2)}`);
});

test("blocking: a Wall that stops nobody's movement is walked through by both teams", () => {
  const { s, a, b } = acrossAWall("none", "all");
  send(s, B, { type: "move", x: 38, y: 24 });
  send(s, A, { type: "move", x: 45, y: 16 });
  run(s, 70);
  assert.ok(b.x < 40, `the enemy walked through: b.x=${b.x.toFixed(2)}`);
  assert.ok(a.x > 42, `the owner walked through: a.x=${a.x.toFixed(2)}`);
});

test("blocking: a Wall that stops everyone's projectiles stops the line shots of both teams; areas and basic attacks reach over it", () => {
  const { s, a, b } = acrossAWall("all", "all");
  const hpA = a.hp;
  const hpB = b.hp;
  cast(s, B, "shot", { x: 35, y: 20 });
  cast(s, A, "shot", { x: 47, y: 20 });
  run(s, 25);
  assert.equal(a.hp, hpA, "the enemy's line shot is stopped");
  assert.equal(b.hp, hpB, "the owner's line shot is stopped too");
  cast(s, B, "blast", { x: 35, y: 20 });
  run(s, 3);
  assert.ok(hpA - a.hp > 65, "an instant area reaches over the wall");
  // Basic attacks are targeted, not projectiles: no wall stops them.
  place(s, a, 39.3, 20);
  place(s, b, 43.5, 20);
  const hpB2 = b.hp;
  orderAttack(s, A, b);
  run(s, 60);
  assert.ok(b.hp < hpB2, "a basic attack across the wall lands");
});

test("blocking: a Wall that stops only enemy projectiles lets its own team shoot through", () => {
  const { s, a, b } = acrossAWall("all", "enemy");
  const hpA = a.hp;
  const hpB = b.hp;
  cast(s, B, "shot", { x: 35, y: 20 });
  cast(s, A, "shot", { x: 47, y: 20 });
  run(s, 25);
  assert.equal(a.hp, hpA, "the enemy's line shot is stopped");
  assert.ok(hpB - b.hp > 100, "the owner's line shot passes");
});

test("blocking: stopped projectiles wear a destructible segment, and basic attacks on a segment break it", () => {
  // Two metres wide: three segments a metre apart, the middle one on the line between the two Operatives.
  const { s, a, b: enemy } = acrossAWall("all", "enemy", 100, 2);
  const middle = s.world.entities.filter((e) => e.kind === "zone" && e.subtype === "wall" && e.alive).sort((p, q) => Math.abs(p.y - 20) - Math.abs(q.y - 20))[0];
  const hpA = a.hp;
  cast(s, B, "shot", { x: 35, y: 20 });
  run(s, 25);
  assert.equal(a.hp, hpA, "the first shot is stopped");
  assert.equal(middle.hp, 20, "and takes its 80 from the segment");
  orderAttack(s, B, middle);
  assert.ok(enemy.alive);
  run(s, 90);
  assert.equal(middle.alive, false, "basic attacks on the segment break it");
  const hp2 = a.hp;
  send(s, B, { type: "stop" });
  recharge(s, B);
  cast(s, B, "shot", { x: 35, y: 20 });
  run(s, 25);
  assert.ok(hp2 - a.hp > 100, "the breach lets the next shot through");
});

test("blocking: an Enclosure carries the same two properties", () => {
  const cage = (stopsMove: Stops, stopsShots: Stops) => active("cage", [{ block: "wld.enclosure", range: 10, radius: 3, seconds: 6, integrity: 0, stopsMove, stopsShots }]);
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [cage("enemy", "enemy")]);
  equip(s, B, [LINE_SHOT]);
  place(s, a, 34, 20);
  place(s, b, 42, 20);
  cast(s, A, "cage", { x: 42, y: 20 });
  run(s, 3);
  const hpA = a.hp;
  cast(s, B, "shot", { x: 34, y: 20 });
  send(s, A, { type: "move", x: 42, y: 21 });
  run(s, 8);
  send(s, B, { type: "move", x: 52, y: 20 });
  run(s, 60);
  assert.ok(b.x < 45, `the enemy is held inside: b.x=${b.x.toFixed(2)}`);
  assert.equal(a.hp, hpA, "the enemy's shot does not leave the ring");
  assert.ok(Math.abs(a.x - 42) < 1.5, `the owner walked into the ring: a.x=${a.x.toFixed(2)}`);
  assert.ok(total([cage("enemy", "none")]) > total([cage("all", "none")]), "enemy-only movement costs more than everyone's");
});

test("blocking: prices rise from none over all to enemy for both properties, and an object that stops nothing is refused", () => {
  const p = (m: Stops, sh: Stops) => total([wall("w", m, sh)]);
  assert.ok(p("enemy", "none") > p("all", "none"), "movement: enemy only above everyone");
  assert.ok(p("all", "all") > p("all", "none"), "projectiles: everyone above nobody");
  assert.ok(p("all", "enemy") > p("all", "all"), "projectiles: enemy only above everyone");
  assert.ok(p("none", "all") < p("all", "all"), "movement: nobody below everyone");
  assert.ok(p("enemy", "enemy") > p("enemy", "all") && p("enemy", "enemy") > p("all", "enemy"), "the dearest wall stops only the enemy, twice");
  const errors = errorsOf(wall("w", "none", "none"));
  assert.ok(errors.some((e) => e.includes("stops nothing")), `refused with a reason: ${errors.join("; ")}`);
});

test("blocking: views tell every team what a field object stops", () => {
  const { s } = acrossAWall("enemy", "all");
  for (const seat of [A, B]) {
    const walls = view(s, seat).zones.filter((z) => z.kind === "wall");
    assert.ok(walls.length >= 3, "the segments are in the view");
    assert.ok(walls.every((z) => z.stopsMove === "enemy" && z.stopsShots === "all" && z.team === "A"));
  }
  const s2 = scene();
  const a = operative(s2, A);
  equip(s2, A, [active("ward", [{ block: "def.projectile_block", range: 4, radius: 2, seconds: 4, integrity: 0, follow: false }])]);
  place(s2, a, 38, 20);
  cast(s2, A, "ward", { x: 40, y: 20 });
  run(s2, 2);
  const barrier = view(s2, A).zones.find((z) => z.kind === "barrier");
  assert.ok(barrier && barrier.stopsMove === "none" && barrier.stopsShots === "enemy", "a projectile barrier is the fixed case");
});

test("blocking: a Portal's pads stop nothing and carry nobody before they are armed", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("gate", [{ block: "mob.portal", range: 12, radius: 1.5, seconds: 8, twoWay: true, bothTeams: false }])]);
  equip(s, B, [LINE_SHOT]);
  place(s, a, 35, 20);
  place(s, b, 50, 20);
  cast(s, A, "gate", { x: 41, y: 20 });
  run(s, 10);
  assert.ok(Math.abs(a.x - 35) < 0.1, "0.33 s after the cast the caster still stands on the entry pad");
  const pads = view(s, A).zones.filter((z) => z.kind === "portal");
  assert.ok(pads.length === 2 && pads.every((z) => z.stopsMove === "none" && z.stopsShots === "none"));
  run(s, 8);
  assert.ok(Math.abs(a.x - 41) < 1.5, `after 0.5 s the pad carries the caster: a.x=${a.x.toFixed(2)}`);
  // The enemy walks over the far pad and shoots across it: nothing stops either, and the pad does not carry them.
  const hp = a.hp;
  cast(s, B, "shot", { x: 41, y: 20 });
  send(s, B, { type: "move", x: 38, y: 21.3 });
  run(s, 130);
  assert.ok(hp - a.hp > 100, "a shot crosses a portal pad");
  assert.ok(b.x < 40, `the enemy walked over the pad without being carried: b.x=${b.x.toFixed(2)}`);
});
