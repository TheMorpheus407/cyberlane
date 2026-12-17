// Neutral objectives (M5): camp buffs as granted Programs, pickups, theft and the holder's death, the Relay and
// the Wrecker. The information tests at the end compare two worlds that differ only in what one team cannot see.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BLOCKS, buildTeamView, createDrone, dropPickup, getEntity, grantBuff, hashWorld, normaliseBuild, wreckerLane } from "../src/index.ts";
import type { Entity } from "../src/index.ts";
import type { Scene } from "./helpers.ts";
import { aliasFor, hit, loadMap, operative, orderAttack, place, privateEvents, run, runUntilApplied, scene, send, structure, view } from "./helpers.ts";
import { active, cast, equip, programState, HIT_50 } from "./programs.ts";

const A = 0;
const A2 = 1;
const B = 4;
const B2 = 5;
/** The Relay and the Wrecker on District, and open ground on the top lane. */
const RELAY = { x: 120, y: 47 };
const PIT = { x: 120, y: 103 };

/** District with eight seats. `fast` puts both objectives in play from the first second. */
function district(fast = true, balance: Record<string, unknown> = {}): Scene {
  const objectives = fast ? { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 1 } } : {};
  return scene({ map: loadMap("district"), teamSize: 4, balance: { objectives, ...balance } });
}

function give(s: Scene, seat: number, name: string, seconds = 120): void {
  grantBuff({ ctx: s.ctx, world: s.world }, s.world.players[seat], name, s.world.tick + seconds * 30);
  run(s, 2);
}

function pickups(s: Scene): Entity[] {
  return s.world.entities.filter((e) => e.kind === "pickup" && !e.removed);
}

function sensors(s: Scene, team: number): Entity[] {
  return s.world.entities.filter((e) => e.kind === "sensor" && !e.removed && e.team === team);
}

function relayMast(s: Scene): Entity {
  return getEntity(s.world, s.world.relay.entityId) as Entity;
}

function wrecker(s: Scene): Entity {
  return getEntity(s.world, s.world.wrecker.entityId) as Entity;
}

function statusKinds(s: Scene, e: Entity): string[] {
  return s.world.statuses.filter((x) => x.targetId === e.id).map((x) => x.kind).sort();
}

function sameTeamView(x: Scene, y: Scene, team: 0 | 1, message: string): void {
  assert.equal(JSON.stringify(buildTeamView(x.ctx, x.world, team)), JSON.stringify(buildTeamView(y.ctx, y.world, team)), message);
}

// ---- buffs ------------------------------------------------------------------------------------------------------

test("buffs: clearing a buff camp drops its pickup at the post; whoever touches it holds the buff for its full length", () => {
  const s = district();
  run(s, 30 * 30 + 1);
  const a = operative(s, A);
  const index = s.ctx.map.camps.findIndex((c) => c.buff === "BITE" && c.side === "A");
  const def = s.ctx.map.camps[index];
  place(s, a, def.x + 3, def.y);
  for (const id of s.world.camps[index].members) hit(s, getEntity(s.world, id) as Entity, 9999, a);
  run(s, 1);
  const [p] = pickups(s);
  assert.ok(p, "a pickup lies there");
  assert.deepEqual([p.subtype, p.x, p.y, p.buffUntil, p.originTeam], ["BITE", def.x, def.y, 0, 0]);
  assert.equal(p.expireTick - s.world.tick, 30 * 30 - 1, "it lies for 30 seconds");
  const seen = view(s, A).entities.find((e) => e.kind === "pickup");
  assert.deepEqual(seen?.buffs, [{ name: "BITE", ticksLeft: 120 * 30 }]);
  assert.equal(seen?.inert, false);
  place(s, a, def.x + 0.5, def.y);
  run(s, 1);
  assert.equal(pickups(s).length, 0);
  const held = s.world.players[A].buffs;
  assert.deepEqual(held.map((b) => [b.name, b.until - s.world.tick]), [["BITE", 120 * 30 - 1]]);
  assert.equal(s.world.players[A].granted.length, 1, "the buff is one granted Program");
  assert.equal(s.world.players[A].programs.length, 0, "and no part of the build");
  assert.equal(s.world.players[A].price, 0, "nor of its price");
  assert.deepEqual(view(s, A).self.buffs.map((b) => b.name), ["BITE"]);
  // The camp returns after its own respawn time (buff camps: 150 s), measured from the kill of its last member.
  assert.equal(s.world.camps[index].respawnTick - s.world.tick, 150 * 30 - 2);
});

test("buffs: a pickup that nobody collects disappears", () => {
  const s = district();
  dropPickup(s.ctx, s.world, "BITE", 120, 25, 0, -1);
  run(s, 30 * 30 - 1);
  assert.equal(pickups(s).length, 1);
  run(s, 2);
  assert.equal(pickups(s).length, 0);
});

test("BITE: basic attacks slow and burn what they hit, through the status mechanics of Programs", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 118, 24);
  place(s, b, 122, 24);
  give(s, A, "BITE");
  const speed = b.speed;
  orderAttack(s, A, b);
  run(s, 20);
  assert.deepEqual(statusKinds(s, b), ["dot", "slow"]);
  assert.ok(Math.abs(b.speed - speed * 0.8) < 1e-9, "slowed by a fifth");
  const effects = view(s, B).self.effects.map((e) => [e.kind, e.hostile]);
  assert.deepEqual(effects.sort(), [["dot", true], ["slow", true]], "the victim sees both on itself");
  let burn = 0;
  for (let i = 0; i < 60; i++) {
    run(s, 1);
    for (const e of s.world.events) if (e.type === "damage" && e.tick === s.world.tick - 1 && e.instance.programId === "bite") burn += e.amount;
  }
  // 6 + 0.1 x 50 Weapon Power = 11 Tech damage a second against 20 Firewall, in pulses of half a second.
  assert.ok(Math.abs(burn - 2 * 11 * (100 / 120)) < 1e-6, `the burn's damage carries the buff's Program id (${burn})`);
  // It ends on its tick: no new slow afterwards.
  s.world.players[A].buffs[0].until = s.world.tick + 1;
  run(s, 3);
  assert.equal(s.world.players[A].buffs.length, 0);
  assert.equal(s.world.players[A].granted.length, 0);
  run(s, 6 * 30);
  assert.deepEqual(statusKinds(s, b), [], "the last burn has run out and nothing renews it");
});

test("OVERCLOCK: Bandwidth and Energy regenerate at twice the rate and recharge sources fill 30 % faster", () => {
  const s = district();
  const a = operative(s, A);
  const slow = active("slow", [{ block: "del.self", effects: [{ block: "def.heal", amount: 1 }] }], { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 100 }] } });
  equip(s, A, [slow], {}, false);
  place(s, a, 120, 25);
  const measure = (): [number, number, number] => {
    a.bw = 0;
    a.en = 0;
    const ps = programState(s, A, "slow");
    ps.charges = 0;
    ps.fill = 0;
    run(s, 60);
    return [a.bw, a.en, ps.fill];
  };
  const plain = measure();
  give(s, A, "OVERCLOCK");
  assert.deepEqual([a.resBoost, a.rechargeBoost], [1, 0.3]);
  const boosted = measure();
  assert.ok(Math.abs(boosted[0] - 2 * plain[0]) < 1e-6, `Bandwidth ${plain[0]} -> ${boosted[0]}`);
  assert.ok(Math.abs(boosted[1] - 2 * plain[1]) < 1e-6, `Energy ${plain[1]} -> ${boosted[1]}`);
  assert.ok(Math.abs(boosted[2] - 1.3 * plain[2]) < 1e-6, `fill ${plain[2]} -> ${boosted[2]}`);
  const shown = view(s, A).self.effects.filter((e) => e.kind === "buff").map((e) => [e.name, e.value, e.ticksLeft]);
  assert.deepEqual(shown, [["resourceRegen", 1, null], ["recharge", 0.3, null]]);
  assert.equal(s.world.players[A].price, view(s, A).self.buildPrice, "the build's price is unchanged by the buff");
});

test("ESCORT: two Sensors circle the holder, see into cover and reveal hidden traps", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  // Team B's Operative hides in the cover patch in the middle of the trench; A looks at it from the alley.
  place(s, a, 110, 75);
  place(s, b, 120, 75);
  assert.notEqual(b.coverId, -1, "it stands in cover");
  assert.equal((b.seenBy & 1) !== 0, false, "cover hides it from outside");
  give(s, A, "ESCORT");
  const mine = sensors(s, 0);
  assert.equal(mine.length, 2);
  assert.ok(mine.every((e) => e.vision === 12 && e.detects && e.hp === 150));
  for (let i = 0; i < 6 * 30; i += 15) {
    run(s, 15);
    assert.equal((b.seenBy & 1) !== 0, true, `seen in cover at tick ${s.world.tick}`);
    for (const e of mine) {
      const d = Math.sqrt((e.x - a.x) * (e.x - a.x) + (e.y - a.y) * (e.y - a.y));
      assert.ok(d <= 4 + 1e-6, "a Sensor stays within its circle");
    }
  }
  const shown = view(s, A).entities.filter((e) => e.kind === "sensor");
  assert.equal(shown.length, 2);
  assert.ok(shown.every((e) => e.vision === 12 && e.detects && e.sourceId === view(s, A).self.id));
  // The other team sees the Sensors as units of team A, without their vision numbers.
  place(s, b, 114, 75);
  const theirs = view(s, B).entities.filter((e) => e.kind === "sensor");
  assert.ok(theirs.length > 0 && theirs.every((e) => e.team === "A" && e.vision === 0 && !e.detects));
});

test("ESCORT: a hidden trap is seen from the Sensors' whole radius", () => {
  const withBuff = district();
  const without = district();
  const trap = active("mine", [{ block: "wld.trap", range: 12, radius: 1, revealRange: 3, onTrigger: [HIT_50] }]);
  for (const s of [withBuff, without]) {
    equip(s, B, [trap]);
    place(s, operative(s, A), 112, 24);
    place(s, operative(s, B), 126, 24);
  }
  give(withBuff, A, "ESCORT");
  run(without, 2);
  for (const s of [withBuff, without]) {
    assert.equal(cast(s, B, "mine", { x: 120, y: 24 }).reason, null);
    run(s, 3);
  }
  assert.equal(view(without, A).zones.length, 0, "8 m away the trap is hidden");
  assert.deepEqual(view(withBuff, A).zones.map((z) => z.kind), ["trap"], "the Sensors show it");
});

test("ESCORT: an enemy Operative can shoot a Sensor down; it is not replaced, and nothing else attacks it", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 116, 24);
  place(s, b, 122, 24);
  give(s, A, "ESCORT");
  const drone = createDrone(s.ctx, s.world, 1, 0, "ranged", 121, 26);
  run(s, 30);
  assert.notEqual(drone.targetId, 0, "the Drone found a target");
  assert.ok(sensors(s, 0).every((e) => e.id !== drone.targetId), "and it is not a Sensor");
  const target = sensors(s, 0)[0];
  orderAttack(s, B, target);
  run(s, 5 * 30);
  assert.equal(sensors(s, 0).length, 1, "one Sensor is gone");
  assert.equal(s.world.players[A].buffs.length, 1, "the buff itself stays");
  run(s, 20 * 30);
  assert.equal(sensors(s, 0).length, 1, "and no new Sensor comes");
  // Own Sensors are no targets, and an attack-move does not pick an enemy's.
  send(s, A, { type: "attack", target: aliasFor(s, A, sensors(s, 0)[0]) });
  runUntilApplied(s);
  assert.equal(privateEvents(s, A, "rejected")[0].reason, "friendly");
});

test("buffs: several different buffs can be held; the same one again only moves its end", () => {
  const s = district();
  give(s, A, "BITE", 100);
  give(s, A, "OVERCLOCK", 60);
  give(s, A, "BITE", 40);
  const p = s.world.players[A];
  assert.deepEqual(p.buffs.map((b) => b.name), ["BITE", "OVERCLOCK"]);
  assert.equal(p.granted.length, 2, "BITE is granted once");
  const until = p.buffs[0].until;
  give(s, A, "BITE", 200);
  assert.ok(p.buffs[0].until > until, "the later end counts");
  assert.equal(p.granted.length, 2);
});

test("buffs: when the holder dies its buffs fall as pickups with the time they had left; the killer's team can steal them", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 118, 24);
  place(s, b, 124, 24);
  give(s, A, "BITE", 100);
  give(s, A, "ESCORT", 80);
  const ends = s.world.players[A].buffs.map((x) => x.until);
  assert.equal(sensors(s, 0).length, 2);
  hit(s, a, 99999, b);
  run(s, 1);
  assert.equal(a.alive, false);
  assert.equal(s.world.players[A].buffs.length, 0);
  assert.equal(s.world.players[A].granted.length, 0);
  assert.equal(sensors(s, 0).length, 0, "the Sensors go with their holder");
  const dropped = pickups(s);
  assert.deepEqual(dropped.map((p) => [p.subtype, p.buffUntil, p.originTeam]), [["BITE", ends[0], 0], ["ESCORT", ends[1], 0]]);
  assert.ok(dropped.every((p) => Math.abs(p.x - 118) < 1 && p.y === 24), "where it died");
  assert.deepEqual(view(s, B).entities.filter((e) => e.kind === "pickup").map((e) => e.buffs[0].ticksLeft), ends.map((t) => t - s.world.tick));
  // The killer steps on one of them (the two lie 0.9 m apart): the buff is its own now, until the same tick.
  place(s, b, dropped[0].x - 0.7, dropped[0].y);
  run(s, 1);
  const stolen = s.world.events.find((e) => e.type === "pickup");
  assert.deepEqual(stolen && stolen.type === "pickup" && [stolen.seat, stolen.buff, stolen.originTeam, stolen.fresh], [B, "BITE", 0, false]);
  assert.deepEqual(s.world.players[B].buffs.map((x) => [x.name, x.until]), [["BITE", ends[0]]]);
  // A team mate of the dead holder saves the other one.
  place(s, operative(s, A2), dropped[1].x + 0.7, dropped[1].y);
  run(s, 2);
  assert.deepEqual(s.world.players[A2].buffs.map((x) => [x.name, x.until]), [["ESCORT", ends[1]]]);
  assert.equal(sensors(s, 0).length, 2, "with fresh Sensors");
  // The dead holder comes back without them.
  run(s, 30 * 30);
  assert.equal(a.alive, true);
  assert.equal(s.world.players[A].buffs.length, 0);
});

test("buffs: the clock of a dropped buff keeps running on the ground", () => {
  const s = district();
  const a = operative(s, A);
  place(s, a, 118, 24);
  give(s, A, "BITE", 5);
  hit(s, a, 99999, operative(s, B));
  run(s, 1);
  const [p] = pickups(s);
  assert.equal(p.expireTick, p.buffUntil, "it lies no longer than the buff has left");
  run(s, 5 * 30);
  assert.equal(pickups(s).length, 0);
});

test("buffs: of two Operatives that touch a pickup in the same tick the nearer one gets it, at equal distance by tick parity", () => {
  const nearer = district();
  dropPickup(nearer.ctx, nearer.world, "BITE", 120, 25, 0, -1);
  place(nearer, operative(nearer, A), 120.6, 25);
  place(nearer, operative(nearer, B), 119.7, 25);
  run(nearer, 1);
  assert.equal(nearer.world.players[B].buffs.length, 1, "0.3 m beats 0.6 m, whatever the seat order");
  const winners: number[] = [];
  for (const wait of [0, 1]) {
    const s = district();
    run(s, wait);
    dropPickup(s.ctx, s.world, "BITE", 120, 25, 0, -1);
    place(s, operative(s, A), 120.5, 25);
    place(s, operative(s, B), 119.5, 25);
    run(s, 1);
    winners.push(s.world.players[A].buffs.length === 1 ? A : B);
  }
  assert.deepEqual(winners, [A, B], "even tick: the lower seat, odd tick: the higher seat");
});

test("buffs: st.boost and wld.sensor are priced and purchasable in BLOCKS", () => {
  const s = district();
  assert.ok(BLOCKS["st.boost"] && BLOCKS["wld.sensor"]);
  for (const node of [{ block: "st.boost", stat: "recharge", amount: 1 }, { block: "wld.sensor", vision: 12 }]) {
    const r = normaliseBuild(s.ctx.rules, { augments: {}, programs: [{ id: "x", root: { block: "act.passive", standing: [node] } }] });
    assert.equal("reason" in r, false);
  }
});

// ---- Relay ------------------------------------------------------------------------------------------------------

test("Relay: it cannot be taken before its start time, then by standing at it uncontested for the capture time", () => {
  const s = district(false);
  const a = operative(s, A);
  place(s, a, RELAY.x + 3, RELAY.y);
  run(s, 60 * 30);
  assert.equal(s.world.relay.owner, -1, "nothing before two minutes");
  assert.equal(view(s, A).objectives[0].up, false);
  run(s, 60 * 30);
  assert.equal(s.world.relay.capTicks, 0);
  run(s, 8 * 30 - 1);
  assert.equal(s.world.relay.owner, -1);
  const progress = view(s, A).objectives[0];
  assert.deepEqual([progress.capturingTeam, progress.up, progress.owner], ["A", true, null]);
  assert.ok(progress.captureProgress !== null && progress.captureProgress > 0.99);
  run(s, 1);
  assert.equal(s.world.relay.owner, 0);
  for (const team of [0, 1] as const) {
    const ev = s.world.teamEvents[team].find((e) => e.type === "objective");
    assert.deepEqual(ev, { type: "objective", tick: s.world.tick - 1, objective: "relay", change: "captured", team: "A", lane: null }, "announced to both teams");
  }
  assert.equal(relayMast(s).team, 0);
  const pub = view(s, B).objectives[0];
  assert.deepEqual([pub.owner, pub.lockedUntilTick, pub.visible, pub.captureProgress], ["A", s.world.tick - 1 + s.ctx.rules.relay.lockTicks, false, null]);
});

test("Relay: both teams at it stall the capture, leaving lets it run back, and a lock protects a fresh holder", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  run(s, 31);
  place(s, a, RELAY.x + 3, RELAY.y);
  run(s, 4 * 30);
  assert.equal(s.world.relay.capTicks, 120);
  place(s, b, RELAY.x - 3, RELAY.y);
  run(s, 3 * 30);
  assert.equal(s.world.relay.capTicks, 120, "contested: nothing moves");
  place(s, a, 120, 25);
  place(s, b, 124, 25);
  run(s, 30);
  assert.deepEqual([s.world.relay.capTeam, s.world.relay.capTicks], [0, 90], "nobody there: it runs back");
  // Team B starts its own capture: A's progress is gone at once.
  place(s, b, RELAY.x - 3, RELAY.y);
  run(s, 1);
  assert.deepEqual([s.world.relay.capTeam, s.world.relay.capTicks], [1, 1]);
  run(s, 8 * 30);
  assert.equal(s.world.relay.owner, 1);
  const taken = s.world.tick;
  // Recapture: during the lock team A makes no progress, after it the same capture takes the Relay over.
  place(s, b, 124, 25);
  place(s, a, RELAY.x + 3, RELAY.y);
  run(s, s.ctx.rules.relay.lockTicks - 30);
  assert.deepEqual([s.world.relay.owner, s.world.relay.capTicks], [1, 0], "locked");
  run(s, 30 + 8 * 30);
  assert.equal(s.world.relay.owner, 0, "retaken");
  assert.ok(s.world.tick - taken >= s.ctx.rules.relay.lockTicks + 8 * 30);
  // The holder standing at its own Relay keeps an enemy from taking it.
  run(s, s.ctx.rules.relay.lockTicks + 30);
  place(s, b, RELAY.x - 3, RELAY.y);
  run(s, 20 * 30);
  assert.equal(s.world.relay.owner, 0, "defended by presence");
});

test("Relay: the holder's team earns its income and sees the trench, but not into cover", () => {
  const s = district();
  const a = operative(s, A);
  const b = operative(s, B);
  const b2 = operative(s, B2);
  run(s, 31);
  // Team B stands in the trench far from any unit of team A: one in the open, one in the cover patch.
  place(s, b, 120, 90);
  place(s, b2, 120, 75);
  place(s, a, RELAY.x + 3, RELAY.y);
  assert.equal((b.seenBy & 1) !== 0, false);
  run(s, 8 * 30 + 1);
  assert.equal(s.world.relay.owner, 0);
  assert.equal((b.seenBy & 1) !== 0, true, "the trench is in sight");
  assert.equal((b2.seenBy & 1) !== 0, false, "cover still hides");
  assert.ok(view(s, A).entities.some((e) => e.seat === B));
  // Outside the trench the Relay shows nothing.
  place(s, b, 129, 75);
  run(s, 1);
  assert.equal((b.seenBy & 1) !== 0, false);
  const before = s.world.players.map((p) => p.credits);
  run(s, 60 * 30);
  const gain = s.world.players.map((p, i) => p.credits - before[i]);
  const relay = 60 * s.ctx.rules.relay.incomePerSecond;
  assert.ok(relay > 0);
  assert.deepEqual(gain.slice(0, 4), [180 + relay, 180 + relay, 180 + relay, 180 + relay], "passive 3 a second plus the Relay's income, for every member");
  assert.deepEqual(gain.slice(4), [180, 180, 180, 180]);
  assert.equal(s.world.players[A2].relayCredits, relay);
});

// ---- Wrecker ----------------------------------------------------------------------------------------------------

test("Wrecker: it stands in its pit from its spawn time, fights back, and recovers when it is left alone", () => {
  const s = district(false);
  const w = wrecker(s);
  assert.equal(w.alive, false);
  assert.equal(view(s, A).objectives[1].up, false);
  assert.equal(view(s, A).objectives[1].respawnTick, 300 * 30);
  run(s, 300 * 30 + 1);
  assert.deepEqual([w.alive, w.hp, w.x, w.y, w.inert], [true, 4000, PIT.x, PIT.y, false]);
  assert.ok(s.world.teamEvents[0].some((e) => e.type === "objective" && e.change === "spawned"), "its return is announced");
  const a = operative(s, A);
  place(s, a, PIT.x - 5, PIT.y);
  run(s, 3 * 30);
  assert.equal(a.hp, a.maxHp, "it leaves a bystander alone");
  orderAttack(s, A, w);
  run(s, 4 * 30);
  assert.ok(w.hp < 4000 && a.hp < a.maxHp && w.targetId === a.id);
  send(s, A, { type: "move", x: 120, y: 80 });
  run(s, 12 * 30);
  assert.deepEqual([w.targetId, w.hp], [0, 4000], "beyond its leash it gives up and recovers");
});

test("Wrecker: it turns on the attacker with the most Integrity, so a team shares its fire", () => {
  const s = district();
  run(s, 31);
  const w = wrecker(s);
  const a = operative(s, A);
  const a2 = operative(s, A2);
  place(s, a, PIT.x - 5, PIT.y);
  place(s, a2, PIT.x + 5, PIT.y);
  orderAttack(s, A, w);
  orderAttack(s, A2, w);
  const targets = new Set<number>();
  for (let i = 0; i < 16 * 30; i++) {
    run(s, 1);
    if (w.targetId !== 0) targets.add(w.targetId);
  }
  assert.deepEqual([...targets].sort(), [a.id, a2.id].sort(), "both were its target in turn");
  assert.ok(a.hp < a.maxHp && a2.hp < a2.maxHp);
  assert.ok(Math.abs(a.hp - a2.hp) < 200, "and the damage is spread");
});

test("Wrecker: the team of the killing blow takes it; its mech sets off to the lane the rule names and pushes it", () => {
  const s = district(true, { objectives: { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 1, respawnSeconds: 100 } } });
  run(s, 31);
  const w = wrecker(s);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, PIT.x - 5, PIT.y);
  place(s, b, PIT.x + 5, PIT.y);
  // Team A did the work, team B lands the last hit: a steal.
  hit(s, w, 3900, a);
  const credits = s.world.players.map((p) => p.earned);
  hit(s, w, 500, b);
  run(s, 1);
  const takenAt = s.world.tick - 1;
  assert.equal(w.alive, false);
  assert.deepEqual([s.world.wrecker.takenBy, s.world.wrecker.lane, s.world.wrecker.respawnTick], [1, 1, takenAt + 100 * 30]);
  const paid = s.world.players.map((p, i) => p.earned - credits[i]);
  assert.deepEqual(paid, [0, 0, 0, 0, 50, 50, 50, 50], "every member of the taking team is paid");
  for (const team of [0, 1] as const) {
    const ev = s.world.teamEvents[team].find((e) => e.type === "objective" && e.change === "taken");
    assert.deepEqual(ev, { type: "objective", tick: takenAt, objective: "wrecker", change: "taken", team: "B", lane: "bottom" });
  }
  const pub = view(s, A).objectives[1];
  assert.deepEqual([pub.up, pub.owner, pub.lane, pub.respawnTick], [false, "B", "bottom", takenAt + 100 * 30]);
  run(s, 5 * 30);
  const mech = s.world.entities.find((e) => e.kind === "drone" && e.subtype === "wrecker") as Entity;
  assert.ok(mech, "the mech sets off five seconds later");
  assert.deepEqual([mech.team, mech.lane, mech.hp, mech.prefersStructures, mech.reward], [1, 1, s.ctx.rules.wrecker.mech.maxHp, true, s.ctx.rules.wrecker.mechReward]);
  place(s, a, 120, 60);
  place(s, b, 124, 60);
  const outer = structure(s, "A.bottom.outer");
  run(s, 45 * 30);
  assert.ok(mech.y > 118 && mech.x < 100, `it walked down the trench and along the bottom lane (${mech.x.toFixed(1)}, ${mech.y.toFixed(1)})`);
  assert.ok(outer.hp < outer.maxHp, "and works on team A's outer Node");
  // Killing it pays the last hitter like a Drone.
  const before = s.world.players[A].credits;
  hit(s, mech, 99999, a);
  run(s, 1);
  assert.equal(s.world.players[A].credits - before >= 120, true);
  // The neutral machine is back after its respawn time, whatever became of the mech.
  run(s, takenAt + 100 * 30 + 1 - s.world.tick);
  assert.deepEqual([w.alive, w.hp], [true, 4000]);
});

test("Wrecker: the mech joins the lane on which its team is furthest ahead; level lanes go to the one nearest the pit", () => {
  const s = district();
  assert.equal(wreckerLane(s.ctx, s.world, 0, PIT.x, PIT.y), 1, "level: bottom, next to the pit");
  assert.equal(wreckerLane(s.ctx, s.world, 1, PIT.x, PIT.y), 1);
  structure(s, "B.top.outer").alive = false;
  assert.equal(wreckerLane(s.ctx, s.world, 0, PIT.x, PIT.y), 0, "team A is ahead on top");
  assert.equal(wreckerLane(s.ctx, s.world, 1, PIT.x, PIT.y), 1, "that says nothing about team B");
  structure(s, "B.bottom.outer").alive = false;
  structure(s, "B.bottom.gate").alive = false;
  assert.equal(wreckerLane(s.ctx, s.world, 0, PIT.x, PIT.y), 1);
});

// ---- information ------------------------------------------------------------------------------------------------

test("information: buffs, their holders, pickups and Sensors in the fog change nothing in the other team's view", () => {
  const x = district();
  const y = district();
  for (const s of [x, y]) {
    place(s, operative(s, B), 166, 60);
    place(s, operative(s, B2), 170, 62);
    run(s, 2);
  }
  // Only in x: team B holds two buffs (with Sensors), and a pickup lies at its camp.
  give(x, B, "ESCORT");
  give(x, B2, "BITE");
  dropPickup(x.ctx, x.world, "OVERCLOCK", 148.5, 61, 0, 1);
  run(y, 4);
  for (let w = 0; w < 30; w++) {
    if (w === 5) for (const s of [x, y]) send(s, B, { type: "move", x: 156, y: 44 });
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, `window ${w}`);
  }
  assert.notEqual(JSON.stringify(buildTeamView(x.ctx, x.world, 1)), JSON.stringify(buildTeamView(y.ctx, y.world, 1)), "team B does see its own buffs");
  // The death of the holder out of sight: the drop is not announced either (the kill feed is, in both worlds).
  for (const s of [x, y]) hit(s, operative(s, B2), 99999, operative(s, A));
  run(x, 1);
  run(y, 1);
  assert.equal(pickups(x).length, 2);
  for (let w = 0; w < 5; w++) {
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, `after the death, window ${w}`);
  }
});

test("information: a capture of the Relay in progress is known only at the Relay; the change of holder is public", () => {
  const x = district();
  const y = district();
  for (const s of [x, y]) run(s, 31);
  // In x team B stands at the Relay; in y the same Operative stands just outside the capture radius. Team A is
  // at home and sees neither.
  place(x, operative(x, B), RELAY.x + 3, RELAY.y);
  place(y, operative(y, B), RELAY.x + 8, RELAY.y);
  for (let t = 0; t < 8 * 30 - 1; t++) {
    run(x, 1);
    run(y, 1);
    if (t % 3 === 0) sameTeamView(x, y, 0, `tick ${t}`);
  }
  assert.ok(x.world.relay.capTicks > 200 && y.world.relay.capTicks === 0);
  assert.equal(view(x, B).objectives[0].capturingTeam, "B", "the capturing team sees its own progress");
  run(x, 1);
  run(y, 1);
  const a = buildTeamView(x.ctx, x.world, 0);
  assert.equal(a.objectives[0].owner, "B");
  assert.ok(a.events.some((e) => e.type === "objective" && e.change === "captured"), "the capture itself reaches team A");
  // Team A now tries to retake it out of team B's units' sight: the holder still learns of it, through the mast.
  run(x, x.ctx.rules.relay.lockTicks + 30);
  place(x, operative(x, B), 200, 75);
  place(x, operative(x, A), RELAY.x - 3, RELAY.y);
  run(x, 30);
  const holder = view(x, B).objectives[0];
  assert.deepEqual([holder.visible, holder.capturingTeam], [true, "A"]);
  assert.ok(view(x, B).entities.some((e) => e.seat === A), "and sees who it is: the Relay shows the trench");
});

test("information: a fight with the Wrecker out of sight leaves the other team's view untouched; its take is public", () => {
  const x = district();
  const y = district();
  for (const s of [x, y]) {
    run(s, 31);
    place(s, operative(s, B), PIT.x + 5, PIT.y);
  }
  orderAttack(x, B, wrecker(x));
  run(y, x.world.tick - y.world.tick);
  for (let w = 0; w < 40; w++) {
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, `window ${w}`);
  }
  assert.ok(wrecker(x).hp < wrecker(y).hp, "in x the Wrecker is being fought");
  const pit = view(x, A).objectives[1];
  assert.deepEqual([pit.visible, pit.up, pit.owner], [false, true, null]);
  assert.equal(view(x, A).entities.some((e) => e.subtype === "wrecker"), false);
  hit(x, wrecker(x), 99999, operative(x, B));
  run(x, 1);
  assert.ok(buildTeamView(x.ctx, x.world, 0).events.some((e) => e.type === "objective" && e.change === "taken" && e.team === "B" && e.lane === "bottom"));
});

test("determinism: a match with every objective in play gives the same hashes twice", () => {
  const play = (): string[] => {
    const s = district();
    run(s, 31);
    const hashes: string[] = [];
    give(s, A, "ESCORT");
    give(s, B, "BITE");
    place(s, operative(s, A), RELAY.x + 3, RELAY.y);
    place(s, operative(s, B), PIT.x + 5, PIT.y);
    place(s, operative(s, B2), PIT.x - 5, PIT.y);
    orderAttack(s, B, wrecker(s));
    orderAttack(s, B2, wrecker(s));
    for (let w = 0; w < 200; w++) {
      if (w === 90) send(s, A, { type: "move", x: PIT.x, y: PIT.y - 4 });
      if (w === 150) hit(s, wrecker(s), 99999, operative(s, A));
      run(s, 3);
      hashes.push(hashWorld(s.world));
    }
    assert.equal(s.world.relay.owner, 0);
    assert.equal(s.world.wrecker.takenBy, 0);
    return hashes;
  };
  assert.deepEqual(play(), play());
});

test("objectives: a map without them, and objectives switched off in the data, play as before", () => {
  const tiny = scene();
  assert.deepEqual([tiny.world.relay.entityId, tiny.world.wrecker.entityId], [0, 0]);
  assert.deepEqual(view(tiny, 0).objectives, []);
  run(tiny, 60);
  const off = scene({ map: loadMap("district"), teamSize: 4, balance: { objectives: { relay: { implemented: false }, wrecker: { implemented: false } } } });
  const w = wrecker(off);
  assert.ok(w.inert && w.alive && relayMast(off).inert);
  place(off, operative(off, A), RELAY.x + 3, RELAY.y);
  run(off, 400 * 30);
  assert.equal(off.world.relay.owner, -1);
  assert.equal(w.inert, true);
  assert.deepEqual(view(off, A).objectives.map((o) => o.up), [false, false]);
});
