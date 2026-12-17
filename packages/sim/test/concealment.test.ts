// Concealment: a player who walks into the brush is shown that the own figure became invisible, and an
// attack out of the brush makes the attacker visible for some seconds. The core tells a team which of its own
// Operatives are hidden from the enemy right now (`hidden`), and an Operative that attacks or casts is not hidden
// by cover for `revealAfterActTicks` from the release, also when it stays in the cover.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "../src/index.ts";
import { exposedByAct } from "../src/index.ts";
import type { Scene } from "./helpers.ts";
import { aliasFor, loadMap, operative, orderAttack, place, run, runUntilApplied, scene, send, view } from "./helpers.ts";
import { A, B, active, cast, equip } from "./programs.ts";

/** True if the other team sees `e` right now. */
function seenByEnemy(e: Entity): boolean {
  return (e.seenBy & (e.team === 0 ? 2 : 1)) !== 0;
}

/** Runs one tick and reports whether `e` released a basic attack in it (a release starts its attack timer anew). */
function stepReleased(s: Scene, e: Entity): boolean {
  const ready = e.atkReadyTick;
  run(s, 1);
  return e.atkReadyTick > ready;
}

/** The test map's cover patch is centred at (40, 24), 6 m by 3 m. */
function coverDuel(): { s: Scene; hider: Entity; foe: Entity } {
  const s = scene();
  const hider = operative(s, A);
  const foe = operative(s, B);
  place(s, hider, 40, 24);
  place(s, foe, 36, 20.5);
  assert.equal(hider.coverId, 0, "the hider stands in the patch");
  return { s, hider, foe };
}

test("concealment: in cover with the enemy outside the patch, the own view says hidden and the enemy sees nothing", () => {
  const { s, hider, foe } = coverDuel();
  assert.equal(seenByEnemy(hider), false);
  assert.equal(view(s, A).self.hidden, true);
  assert.equal(view(s, A).self.inCover, true);
  const own = view(s, A).entities.find((e) => e.id === view(s, A).self.id);
  assert.equal(own?.hidden, true, "the own entity carries the flag as well");
  assert.equal(view(s, B).entities.some((e) => e.kind === "operative" && e.team === "A"), false, "the enemy sees nothing");
  // Out of the patch: not concealed, whether seen or not.
  place(s, hider, 40, 20);
  assert.equal(view(s, A).self.hidden, false);
  // The enemy steps into the same patch: it sees the hider, and the flag says so.
  place(s, hider, 40, 24);
  place(s, foe, 42, 24.5);
  assert.equal(seenByEnemy(hider), true);
  assert.equal(view(s, A).self.hidden, false, "an enemy inside the same patch reveals it");
});

test("concealment: an attack from cover shows the attacker for the reveal time, then cover hides it again", () => {
  const { s, hider, foe } = coverDuel();
  const reveal = s.ctx.rules.revealAfterActTicks;
  assert.equal(reveal, 60, "two seconds (content/balance.json, operative.revealAfterActSeconds)");
  foe.maxHp = foe.hp = 100000;
  orderAttack(s, A, foe);
  let release = -1;
  for (let i = 0; i < 60 && release < 0; i++) if (stepReleased(s, hider)) release = s.world.tick - 1;
  assert.ok(release >= 0, "the attack left");
  // One shot only: the hider stops and stays in the patch.
  send(s, A, { type: "stop" });
  const seen: boolean[] = [];
  const hidden: boolean[] = [];
  while (s.world.tick <= release + reveal + 10) {
    seen.push(seenByEnemy(hider));
    hidden.push(view(s, A).self.hidden);
    if (stepReleased(s, hider)) assert.fail(`a second shot left at tick ${s.world.tick - 1}`);
  }
  assert.equal(hider.coverId, 0, "it stayed in the patch");
  const first = s.world.tick - seen.length;
  for (let i = 0; i < seen.length; i++) {
    const tick = first + i;
    const exposed = tick <= release + reveal;
    assert.equal(seen[i], exposed, `tick ${tick}: seen by the enemy ${exposed ? "during" : "after"} the reveal`);
    assert.equal(hidden[i], !exposed, `tick ${tick}: the own display flips for exactly the reveal time`);
  }
  assert.ok(view(s, B).entities.some((e) => e.kind === "operative" && e.team === "A") === false, "hidden again afterwards");
});

test("concealment: a cast from cover shows the caster through its wind-up and the reveal time; the Uplink does not", () => {
  const s = scene({ uplink: true });
  const hider = operative(s, A);
  place(s, hider, 40, 24);
  place(s, operative(s, B), 36, 20.5);
  equip(s, A, [active("rush", [{ block: "mob.haste", pct: 0.2, seconds: 3 }], { castTime: 0.5 })]);
  place(s, hider, 40, 24);
  assert.equal(view(s, A).self.hidden, true);
  const start = s.world.tick;
  assert.equal(cast(s, A, "rush").reason, null);
  assert.equal(seenByEnemy(hider), true, "seen from the cast on");
  assert.ok(hider.exposedUntil >= start + 15 + s.ctx.rules.revealAfterActTicks - 4, `exposed through the wind-up and after (${hider.exposedUntil - start})`);
  run(s, hider.exposedUntil - s.world.tick + 1);
  assert.equal(exposedByAct(s.world, hider), false);
  assert.equal(view(s, A).self.hidden, true, "hidden again in the patch");
  // Recalling from cover gives nothing away.
  const before = hider.exposedUntil;
  assert.equal(cast(s, A, "uplink").reason, null);
  assert.equal(hider.exposedUntil, before);
  run(s, 3);
  assert.equal(view(s, A).self.hidden, true, "the Uplink's channel keeps the figure hidden");
});

test("concealment: allies see the flag on a hidden ally, the enemy's views never carry it", () => {
  const s = scene();
  const hider = operative(s, 0);
  place(s, hider, 40, 24);
  place(s, operative(s, 1), 34, 20);
  place(s, operative(s, 2), 70, 20);
  place(s, operative(s, 3), 72, 22);
  const ally = view(s, 1).entities.find((e) => e.kind === "operative" && e.seat === 0);
  assert.equal(ally?.hidden, true, "the ally sees the hidden ally as hidden");
  assert.equal(view(s, 1).self.hidden, false, "the ally on the open lane is not");
  for (const seat of [2, 3]) {
    for (const e of view(s, seat).entities) if (e.team === "A") assert.equal(e.hidden, false);
  }
});

test("concealment: stealth hides away from any cover, and the stealth cast itself does not count as exposed", () => {
  const s = scene();
  const hider = operative(s, A);
  place(s, hider, 30, 20);
  place(s, operative(s, B), 60, 20);
  equip(s, A, [active("cloak", [{ block: "vis.stealth", seconds: 6 }])]);
  place(s, hider, 30, 20);
  assert.equal(view(s, A).self.hidden, false, "on the open lane");
  assert.equal(cast(s, A, "cloak").reason, null);
  run(s, 1);
  assert.ok(hider.stealth > 0);
  assert.equal(view(s, A).self.hidden, true, "stealthed, and no enemy sees it");
});

test("concealment, scripted on Backstreet: walking in and out of brush with an enemy near and far, then an attack from it", () => {
  const s = scene({ map: loadMap("backstreet"), teamSize: 1 });
  const me = operative(s, 0);
  const foe = operative(s, 1);
  const patch = s.ctx.map.cover[0];
  // The patch's upper half is wall on this map: the open half is the brush one walks into.
  const inBrush = { x: patch.x, y: patch.y + 1.2 };
  const outside = { x: patch.x + 2, y: patch.y + patch.h / 2 + 2.5 };
  const stopped = (e: Entity): boolean => e.pathIdx >= e.path.length;
  place(s, me, patch.x, 42);
  place(s, foe, patch.x + 40, 42);
  const walk = (seat: number, x: number, y: number, until: () => boolean): void => {
    assert.ok(send(s, seat, { type: "move", x, y }));
    runUntilApplied(s);
    for (let i = 0; i < 30 * 8 && !until(); i++) run(s, 1);
    assert.ok(until(), `seat ${seat} reached (${x}, ${y})`);
  };
  const enemySeesMe = (): boolean => view(s, 1).entities.some((e) => e.kind === "operative" && e.team === "A");
  const iAmHidden = (): boolean => view(s, 0).self.hidden;

  assert.equal(iAmHidden(), false, "on the lane");
  walk(0, inBrush.x, inBrush.y, () => me.coverId === patch.id && stopped(me));
  assert.deepEqual([iAmHidden(), enemySeesMe()], [true, false], "in the brush, the enemy far away");
  // The enemy comes near, on the lane beside the brush.
  walk(1, outside.x, outside.y, () => foe.coverId === -1 && stopped(foe));
  assert.ok(Math.hypot(foe.x - me.x, foe.y - me.y) < foe.vision, "the enemy is within its vision range");
  assert.deepEqual([iAmHidden(), enemySeesMe()], [true, false], "in the brush, the enemy near outside");
  // The enemy steps into the brush.
  walk(1, patch.x + 2.5, inBrush.y, () => foe.coverId === patch.id);
  run(s, 1);
  assert.deepEqual([iAmHidden(), enemySeesMe()], [false, true], "an enemy inside the brush sees me, and I am told");
  // It steps out again.
  walk(1, outside.x, outside.y, () => foe.coverId === -1 && stopped(foe));
  run(s, 1);
  assert.deepEqual([iAmHidden(), enemySeesMe()], [true, false], "hidden again");
  // I attack it from the brush: visible for the reveal time, the display with it; then hidden again.
  foe.maxHp = foe.hp = 100000;
  assert.ok(send(s, 0, { type: "attack", target: aliasFor(s, 0, foe) }));
  runUntilApplied(s);
  let release = -1;
  for (let i = 0; i < 60 && release < 0; i++) if (stepReleased(s, me)) release = s.world.tick - 1;
  assert.ok(release >= 0, "the attack left");
  assert.ok(send(s, 0, { type: "stop" }));
  runUntilApplied(s);
  assert.equal(me.coverId, patch.id, "still in the brush");
  assert.deepEqual([iAmHidden(), enemySeesMe()], [false, true], "seen after the attack");
  run(s, release + s.ctx.rules.revealAfterActTicks - s.world.tick);
  assert.deepEqual([iAmHidden(), enemySeesMe()], [false, true], "still seen on the last tick of the reveal");
  run(s, 1);
  assert.deepEqual([iAmHidden(), enemySeesMe()], [true, false], "hidden again when the reveal is over");
  // Out of the brush: seen, and not hidden.
  walk(0, patch.x, 42, () => me.coverId === -1);
  assert.deepEqual([iAmHidden(), enemySeesMe()], [false, true], "on the lane again");
});
