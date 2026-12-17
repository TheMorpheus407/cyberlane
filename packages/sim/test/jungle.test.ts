import assert from "node:assert/strict";
import { test } from "node:test";
import { getEntity } from "../src/index.ts";
import type { Entity } from "../src/index.ts";
import { aliasFor, hit, loadMap, operative, orderAttack, place, privateEvents, run, runUntilApplied, scene, send } from "./helpers.ts";

function campMembers(s: ReturnType<typeof scene>, camp = 0): Entity[] {
  return s.world.camps[camp].members.map((id) => getEntity(s.world, id) as Entity);
}

test("jungle: a camp appears at the first spawn time and stands at its post", () => {
  const s = scene();
  const members = campMembers(s);
  assert.equal(members.length, 2, "a strays camp has two members");
  assert.ok(members.every((m) => !m.alive), "not there before the first spawn");
  run(s, 30 * 30 + 1);
  assert.ok(members.every((m) => m.alive && m.hp === 350));
  const before = members.map((m) => [m.x, m.y]);
  run(s, 5 * 30);
  assert.deepEqual(members.map((m) => [m.x, m.y]), before, "neutrals do not wander");
});

test("jungle: neutrals leave a bystander alone and hit back when attacked", () => {
  const s = scene();
  run(s, 30 * 30 + 1);
  const a = operative(s, 0);
  const members = campMembers(s);
  place(s, a, 37, 6);
  run(s, 5 * 30);
  assert.equal(a.hp, 600, "standing next to a camp is safe");
  orderAttack(s, 0, members[0]);
  run(s, 4 * 30);
  assert.ok(members[0].hp < 350, "the camp takes damage");
  assert.ok(a.hp < 600, "and hits back");
  assert.ok(members.every((m) => m.targetId === a.id), "the whole camp turns on the attacker");
});

test("jungle: neutrals give up beyond their leash, walk home and recover", () => {
  const s = scene();
  run(s, 30 * 30 + 1);
  const a = operative(s, 0);
  const members = campMembers(s);
  place(s, a, 37, 6);
  orderAttack(s, 0, members[0]);
  run(s, 3 * 30);
  const hurt = members[0].hp;
  assert.ok(hurt < 350);
  send(s, 0, { type: "move", x: 20, y: 22 });
  run(s, 12 * 30);
  assert.ok(members.every((m) => m.targetId === 0));
  assert.ok(members.every((m) => Math.abs(m.x - m.homeX) < 0.4 && Math.abs(m.y - m.homeY) < 0.4), "back at their posts");
  assert.equal(members[0].hp, 350, "recovered");
});

test("jungle: killing a camp member pays its last hitter; the camp returns after its respawn time", () => {
  const s = scene();
  run(s, 30 * 30 + 1);
  const a = operative(s, 0);
  const members = campMembers(s);
  const before = s.world.players[0].credits;
  hit(s, members[0], 9999, a);
  run(s, 1);
  assert.ok(s.world.players[0].credits - before >= 35 && s.world.players[0].credits - before <= 36);
  assert.equal(s.world.players[0].campKills, 1);
  assert.equal(s.world.camps[0].respawnTick, -1, "one member is still alive");
  hit(s, members[1], 9999, a);
  run(s, 1);
  const cleared = s.world.tick - 1;
  assert.equal(s.world.camps[0].respawnTick, cleared + 90 * 30);
  run(s, 90 * 30 - 5);
  assert.ok(members.every((m) => !m.alive));
  run(s, 10);
  assert.ok(members.every((m) => m.alive && m.hp === m.maxHp && m.x === m.homeX));
});

test("jungle: Drones ignore neutrals", () => {
  const s = scene({ waves: true });
  run(s, 60 * 30);
  assert.ok(campMembers(s).every((m) => m.hp === m.maxHp));
});

// The rules of the buffs, the Relay and the Wrecker are tested in objectives.test.ts (M5).
test("jungle: the Relay is a mast that cannot be attacked or damaged", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  const a = operative(s, 0);
  const relay = s.world.entities.find((e) => e.subtype === "relay") as Entity;
  assert.ok(relay.inert);
  assert.equal(s.ctx.balance.objectives.relay.implemented, true);
  assert.equal(s.ctx.balance.objectives.wrecker.implemented, true);
  place(s, a, relay.x + 3, relay.y);
  send(s, 0, { type: "attack", target: aliasFor(s, 0, relay) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "notTargetable");
  hit(s, relay, 9999, a);
  run(s, 1);
  assert.equal(relay.hp, relay.maxHp);
  assert.equal(relay.alive, true);
});

test("jungle: a buff that is switched off in the data still drops a pickup, which can be collected and does nothing", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4, balance: { buffs: { BITE: { implemented: false } } } });
  run(s, 30 * 30 + 1);
  const a = operative(s, 0);
  const campIndex = s.ctx.map.camps.findIndex((c) => c.buff === "BITE");
  const def = s.ctx.map.camps[campIndex];
  place(s, a, def.x + 3, def.y);
  for (const m of campMembers(s, campIndex)) hit(s, m, 9999, a);
  run(s, 1);
  const pickup = s.world.entities.find((e) => e.kind === "pickup") as Entity;
  assert.ok(pickup, "the pickup lies at the camp");
  assert.equal(pickup.subtype, "BITE");
  assert.equal(s.ctx.balance.buffs.BITE.implemented, false);
  const stats = JSON.stringify([a.atkDamage, a.maxHp, a.speed, a.atkCooldown, a.plating, a.vision]);
  send(s, 0, { type: "move", x: def.x, y: def.y });
  let taken;
  for (let i = 0; i < 90 && !taken; i++) {
    run(s, 1);
    taken = s.world.events.find((e) => e.type === "pickup");
  }
  assert.ok(taken && taken.type === "pickup" && taken.seat === 0 && taken.buff === "BITE");
  assert.ok(!s.world.entities.some((e) => e.kind === "pickup"), "collected");
  assert.equal(JSON.stringify([a.atkDamage, a.maxHp, a.speed, a.atkCooldown, a.plating, a.vision]), stats, "no effect yet");
});

test("jungle: an uncollected pickup expires", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  run(s, 30 * 30 + 1);
  const campIndex = s.ctx.map.camps.findIndex((c) => c.buff === "ESCORT");
  for (const m of campMembers(s, campIndex)) hit(s, m, 9999, operative(s, 0));
  run(s, 1);
  assert.ok(s.world.entities.some((e) => e.kind === "pickup"));
  run(s, 30 * 30 + 1);
  assert.ok(!s.world.entities.some((e) => e.kind === "pickup"));
});
