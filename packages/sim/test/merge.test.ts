// What the M2/M3 merge added to the rules core for the browser client: attack-move as a command with the target
// choice in the core, private last-hit and deny feedback, the own route in the own view, the team's vision radii
// in the view (so that a client draws exactly the fog the core computes), and stack names that follow the
// visibility of their owner.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { coverAt, createDrone, hashWorld, sourceSees, visionCover } from "../src/index.ts";
import { aliasFor, loadMap, operative, place, privateEvents, run, runUntilApplied, scene, send, view } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, active, cast, duel, equip } from "./programs.ts";

function alias(s: Scene, seat: number, e: Entity): number {
  return aliasFor(s, seat, e);
}

test("attackMove: walks to the point, takes the enemy that comes into range, walks on after it died, stands at the point in attack mode", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 26, 20);
  place(s, operative(s, B), 74, 22);
  const drone = createDrone(s.ctx, s.world, 1, 0, "melee", 36, 20);
  drone.speed = 0;
  run(s, 1);
  // The point lies just outside the reach of team B's outer Node at (50, 20), which would otherwise be taken next.
  assert.ok(send(s, A, { type: "attackMove", x: 42, y: 20 }));
  runUntilApplied(s);
  assert.equal(me.amActive, true);
  assert.equal(view(s, A).self.attackMove?.x, 42);
  assert.ok(view(s, A).self.route.length >= 2, "the own route is in the own view");
  let attacked = false;
  for (let i = 0; i < 30 * 8 && drone.alive; i++) {
    run(s, 1);
    if (me.targetId === drone.id) attacked = true;
  }
  assert.ok(attacked, "the Drone was taken when it came into range");
  assert.ok(!drone.alive, "and killed");
  run(s, 30 * 3);
  assert.equal(me.amActive, true, "at its point it stays in attack mode");
  assert.ok(Math.hypot(me.x - 42, me.y - 20) < 1, `the Operative walked on to the point (${me.x.toFixed(2)}, ${me.y.toFixed(2)})`);
  assert.ok(Math.hypot((view(s, A).self.attackMove?.x ?? 0) - me.x, (view(s, A).self.attackMove?.y ?? 0) - me.y) < 0.01, "where it stands");
  assert.deepEqual(view(s, A).self.route, []);
});

test("attackMove: at the click, the enemy in range nearest to the point; units before structures; never own Drones", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 44, 20);
  place(s, operative(s, B), 74, 22);
  const own = createDrone(s.ctx, s.world, 0, 0, "melee", 45, 20);
  const near = createDrone(s.ctx, s.world, 1, 0, "melee", 48, 21);
  const far = createDrone(s.ctx, s.world, 1, 0, "ranged", 47, 18);
  for (const d of [own, near, far]) d.speed = 0;
  run(s, 1);
  assert.ok(send(s, A, { type: "attackMove", x: 49, y: 22 }));
  runUntilApplied(s);
  assert.equal(me.targetId, near.id, "nearest to the clicked point");
  assert.ok(send(s, A, { type: "attackMove", x: 46, y: 17 }));
  runUntilApplied(s);
  assert.equal(me.targetId, far.id);
  // With only a structure in range, the structure is taken.
  const t = scene();
  const o = operative(t, A);
  place(t, o, 44, 20);
  place(t, operative(t, B), 74, 22);
  run(t, 1);
  assert.ok(send(t, A, { type: "attackMove", x: 51, y: 20 }));
  runUntilApplied(t);
  const outer = t.world.structures.find((x) => x.subtype === "outer" && x.team === 1) as Entity;
  assert.equal(o.targetId, outer.id, "the outer Node, as nothing else is in range");
  assert.equal(o.amActive, true);
});

test("attackMove: a named target first; a refused target is reported and the attack-move goes on; move and stop end it", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 40, 20);
  place(s, operative(s, B), 74, 22);
  const a = createDrone(s.ctx, s.world, 1, 0, "melee", 44, 20);
  const b = createDrone(s.ctx, s.world, 1, 0, "melee", 42, 21);
  for (const d of [a, b]) d.speed = 0;
  run(s, 1);
  assert.ok(send(s, A, { type: "attackMove", x: 50, y: 20, target: alias(s, A, a) }));
  runUntilApplied(s);
  assert.equal(me.targetId, a.id, "the named Drone, though another is nearer");
  // An own Drone named as the target is refused (deny stays an explicit attack); the attack-move goes on.
  const own = createDrone(s.ctx, s.world, 0, 0, "melee", 41, 19);
  own.speed = 0;
  run(s, 1);
  assert.ok(send(s, A, { type: "attackMove", x: 50, y: 20, target: alias(s, A, own) }));
  runUntilApplied(s);
  const refused = privateEvents(s, A, "rejected");
  assert.equal(refused.length, 1);
  assert.equal(refused[0].command, "attackMove");
  assert.equal(me.amActive, true);
  assert.ok(me.targetId === a.id || me.targetId === b.id, "an enemy in range was taken instead");
  assert.ok(send(s, A, { type: "move", x: 30, y: 20 }));
  runUntilApplied(s);
  assert.equal(me.amActive, false, "a move ends the attack-move");
  assert.ok(send(s, A, { type: "attackMove", x: 50, y: 20 }));
  runUntilApplied(s);
  assert.ok(send(s, A, { type: "stop" }));
  runUntilApplied(s);
  assert.equal(me.amActive, false, "so does stop");
});

test("attackMove: the same commands give the same state hashes", () => {
  const play = (): string[] => {
    const s = scene({ waves: true });
    const hashes: string[] = [];
    for (let w = 0; w < 400; w++) {
      if (w === 5) send(s, A, { type: "attackMove", x: 60, y: 20 });
      if (w === 7) send(s, B, { type: "attackMove", x: 20, y: 20 });
      run(s, s.ctx.windowTicks);
      hashes.push(hashWorld(s.world));
    }
    return hashes;
  };
  const x = play();
  assert.deepEqual(play(), x);
});

test("lastHit: the killing blow on an enemy Drone tells its player which unit and how many Credits; a deny tells the denier", () => {
  const s = scene();
  const me = operative(s, A);
  place(s, me, 40, 20);
  place(s, operative(s, B), 74, 22);
  const enemy = createDrone(s.ctx, s.world, 1, 0, "melee", 44, 20);
  enemy.speed = 0;
  enemy.hp = 1;
  run(s, 1);
  assert.ok(send(s, A, { type: "attack", target: alias(s, A, enemy) }));
  let ev: Record<string, unknown> | undefined;
  for (let i = 0; i < 60 && !ev; i++) {
    run(s, 1);
    ev = privateEvents(s, A, "lastHit")[0];
  }
  assert.ok(ev, "a private lastHit event");
  assert.equal(ev.target, enemy.alias[0]);
  assert.equal(ev.denied, false);
  assert.equal(ev.credits, enemy.reward);
  assert.equal(ev.kind, "drone");
  assert.equal(privateEvents(s, B, "lastHit").length, 0, "nobody else is told");
  assert.ok(!s.world.teamEvents[1].some((e) => e.type === "lastHit"));

  const own = createDrone(s.ctx, s.world, 0, 0, "melee", 42, 21);
  own.speed = 0;
  own.hp = 1;
  run(s, 1);
  assert.ok(send(s, A, { type: "attack", target: alias(s, A, own), allowOwn: true }));
  let deny: Record<string, unknown> | undefined;
  for (let i = 0; i < 60 && !deny; i++) {
    run(s, 1);
    deny = privateEvents(s, A, "lastHit")[0];
  }
  assert.ok(deny, "the denier gets feedback");
  assert.equal(deny.denied, true);
  assert.equal(deny.credits, 0, "a deny pays the denier nothing");
  assert.equal(deny.target, own.alias[0]);
});

test("vision in the view: the fog computed from the view by the core's rule matches what the core sees, unit by unit", () => {
  // District at a moment with Drones on the lanes and Operatives spread out, cover included.
  const s = scene({ map: loadMap("district"), teamSize: 4, waves: true });
  run(s, 30 * 40);
  const spots: [number, number][] = [
    [60, 40],
    [100, 30],
    [118, 75],
    [140, 110],
  ];
  for (let seat = 0; seat < 4; seat++) place(s, operative(s, seat), spots[seat][0], spots[seat][1]);
  run(s, 3);
  const grid = s.ctx.grid;
  for (const seat of [0, 4]) {
    const v = view(s, seat);
    const sources: { x: number; y: number; r: number; cover: number }[] = [];
    for (const e of v.entities) if (e.vision > 0) sources.push({ x: e.x, y: e.y, r: e.vision, cover: visionCover(grid, e.kind, true, e.x, e.y) });
    for (const st of v.structures) if (st.vision > 0) sources.push({ x: st.x, y: st.y, r: st.vision, cover: -1 });
    assert.ok(sources.length > 10, `seat ${seat}: ${sources.length} vision sources in the view`);
    assert.ok(v.entities.every((e) => e.team === v.team || e.vision === 0), "only own units carry a vision radius");
    const team = s.world.players[seat].team;
    let checked = 0;
    for (const e of s.world.entities) {
      if (!e.alive || e.removed || e.team === team || e.kind === "structure" || e.kind === "zone" || e.revealed !== 0) continue;
      const cover = visionCover(grid, e.kind, e.alive, e.x, e.y);
      const fromView = sources.some((src) => sourceSees(grid, src.x, src.y, src.r, src.cover, e.x, e.y, cover));
      assert.equal(fromView, (e.seenBy & (1 << team)) !== 0, `seat ${seat}: ${e.kind} ${e.id} at (${e.x.toFixed(1)}, ${e.y.toFixed(1)})`);
      checked++;
    }
    assert.ok(checked > 10, `checked ${checked} units`);
  }
  // The cover rule is part of it: a cell in a cover patch is seen only from inside.
  let cx = -1;
  let cy = -1;
  for (let y = 0.25; y < grid.height && cx < 0; y += 0.5) for (let x = 0.25; x < grid.width && cx < 0; x += 0.5) if (coverAt(grid, x, y) >= 0) [cx, cy] = [x, y];
  assert.ok(cx >= 0, "District has cover");
  const patch = coverAt(grid, cx, cy);
  assert.equal(sourceSees(grid, cx, cy, 14, patch, cx, cy, patch), true, "seen from inside the patch");
  assert.equal(sourceSees(grid, cx, cy, 14, -1, cx, cy, patch), false, "not from outside");
});

test("information: a stack's name is shown only with its owner (or to the owner's team)", () => {
  const MARK = active("mark", [
    { block: "del.line", range: 30, width: 1.5, speed: 40, onHit: [{ block: "stk.stack", key: "brand", on: "target", op: "add", add: 1, max: 5, seconds: 20 }] },
  ]);
  const s = duel(10);
  equip(s, B, [MARK]);
  cast(s, B, "mark", { x: 36, y: 17 }, 20);
  const victim = operative(s, A);
  const own = view(s, A).self.effects.find((f) => f.kind === "stack");
  assert.ok(own, "the stack sits on the Operative of seat 0");
  assert.equal(own.name, "brand", "while its owner is seen");
  assert.equal(view(s, B).entities.find((e) => e.id === alias(s, B, victim))?.effects.find((f) => f.kind === "stack")?.name, "brand", "the owner's team knows it");
  // The owner walks into the fog; the stack stays and its name goes.
  place(s, operative(s, B), 74, 22);
  run(s, 1);
  assert.equal(operative(s, B).seenBy & 1, 0, "team A no longer sees the owner");
  const hidden = view(s, A).self.effects.find((f) => f.kind === "stack");
  assert.ok(hidden, "the stack is still shown");
  assert.equal(hidden.name, "", "without the name that would identify the unseen owner");
});
