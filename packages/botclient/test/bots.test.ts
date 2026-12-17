import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, Entity } from "@cyberlane/sim";
import { buildPlayerView, createDrone, getEntity, isWellFormed, step, submitCommand, teamName } from "@cyberlane/sim";
import type { Bot } from "../src/index.ts";
import { BOT_TYPES, createBot, laneLine, pointAt, progressOf } from "../src/index.ts";
import type { Scene } from "../../sim/test/helpers.ts";
import { loadMap, operative, place, scene, tinyMap } from "../../sim/test/helpers.ts";

function bot(s: Scene, type: string, seat: number, lane = "mid", seed = 7): Bot {
  const p = s.world.players[seat];
  return createBot(type, {
    seat,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    seed,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: s.ctx.map,
    balance: s.ctx.balance,
    mode: s.ctx.mode,
    lane,
  });
}

/** Runs windows the way the match runner does: view in, commands out, nothing else. */
function play(s: Scene, bots: (Bot | null)[], windows: number, onCommand?: (seat: number, cmd: Command) => void): void {
  for (let w = 0; w < windows && s.world.winner === -1; w++) {
    for (let seat = 0; seat < bots.length; seat++) {
      const b = bots[seat];
      if (!b) continue;
      for (const cmd of b.onWindow(buildPlayerView(s.ctx, s.world, seat))) {
        assert.ok(isWellFormed(cmd), `seat ${seat} sent a malformed command: ${JSON.stringify(cmd)}`);
        assert.ok(submitCommand(s.ctx, s.world, seat, cmd), "accepted into the buffer");
        onCommand?.(seat, cmd);
      }
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
}

test("geometry: a lane line runs from the own base to the enemy base", () => {
  const map = tinyMap();
  const a = laneLine(map, "mid", "A");
  const b = laneLine(map, "mid", "B");
  assert.equal(a.length, 60);
  assert.equal(b.length, 60);
  assert.deepEqual(pointAt(a, 0), { x: 10, y: 20 });
  assert.deepEqual(pointAt(a, 30), { x: 40, y: 20 });
  assert.deepEqual(pointAt(b, 10), { x: 60, y: 20 });
  assert.deepEqual(pointAt(a, 999), { x: 70, y: 20 }, "clamped to the line");
  assert.equal(progressOf(a, 25, 23), 15, "projection onto the line");
  assert.equal(progressOf(b, 25, 23), 45);
});

test("bots: the registry knows the three default bots and rejects others", () => {
  assert.deepEqual(Object.keys(BOT_TYPES).sort(), ["denier", "jungler", "laner"]);
  const s = scene();
  assert.throws(() => bot(s, "wizard", 0), /unknown bot type/);
});

test("bots: a bot is a pure function of its views (same views, same commands)", () => {
  const record = (): string[] => {
    const s = scene({ waves: true, armedStructures: true });
    const bots = [bot(s, "laner", 0), bot(s, "denier", 1), bot(s, "laner", 2), bot(s, "jungler", 3)];
    const out: string[] = [];
    play(s, bots, 900, (seat, cmd) => out.push(`${s.world.tick}:${seat}:${JSON.stringify(cmd)}`));
    return out;
  };
  const first = record();
  assert.ok(first.length > 50, "the bots did issue commands");
  assert.deepEqual(record(), first);
});

test("laner: walks its lane, last-hits and buys Augments", () => {
  const s = scene({ waves: true, armedStructures: true });
  const bots = [bot(s, "laner", 0), bot(s, "laner", 1), bot(s, "laner", 2), bot(s, "laner", 3)];
  play(s, bots, 10 * 60 * 3);
  const lastHits = s.world.players.reduce((n, p) => n + p.lastHits, 0);
  assert.ok(lastHits > 10, `last hits: ${lastHits}`);
  const spent = s.world.players.filter((p) => p.spent > 0).length;
  assert.ok(spent >= 2, "bots that came home or died have shopped");
  for (const p of s.world.players) assert.ok(p.spent + p.credits === p.earned, "Credits are conserved");
});

test("laner: stays out of an undefended enemy tower's range without Drone cover", () => {
  const s = scene({ armedStructures: true });
  const a = operative(s, 0);
  place(s, a, 34, 22);
  const laner = bot(s, "laner", 0);
  let minDistance = Infinity;
  for (let w = 0; w < 300; w++) {
    play(s, [laner], 1);
    const d = Math.sqrt((a.x - 50) ** 2 + (a.y - 20) ** 2);
    if (d < minDistance) minDistance = d;
  }
  assert.ok(minDistance > 9.5, `closest approach to the enemy Node: ${minDistance}`);
  assert.equal(a.hp, 600);
});

test("laner: goes home when low on Integrity with an enemy near, and returns healed", () => {
  const s = scene();
  const a = operative(s, 0);
  place(s, a, 40, 22);
  place(s, operative(s, 2), 46, 22);
  a.hp = 60;
  const laner = bot(s, "laner", 0);
  play(s, [laner], 100);
  assert.ok(a.x < 20, `walking home, x = ${a.x}`);
  play(s, [laner], 400);
  assert.ok(a.hp > 500, "healed in the base");
  assert.ok(a.x > 16, "and back out on the lane");
});

test("denier: finishes its own low Drones with the allowOwn switch; the laner never does", () => {
  for (const type of ["denier", "laner"]) {
    const s = scene();
    const a = operative(s, 0);
    place(s, a, 36, 22);
    const own = createDrone(s.ctx, s.world, 0, 0, "melee", 39, 22);
    own.speed = 0;
    own.hp = 40;
    place(s, own, 39, 22);
    const seen: Command[] = [];
    play(s, [bot(s, type, 0)], 20, (_seat, cmd) => seen.push(cmd));
    const denies = seen.filter((c) => c.type === "attack" && c.allowOwn === true);
    if (type === "denier") {
      assert.equal(denies.length, 1);
      assert.equal(own.alive, false);
      assert.equal(s.world.players[0].denies, 1);
    } else {
      assert.equal(denies.length, 0);
      assert.equal(own.alive, true);
    }
  }
});

test("jungler: clears camps of its own half and earns from them", () => {
  const s = scene({ map: loadMap("district"), teamSize: 4 });
  const bots: (Bot | null)[] = [null, null, null, bot(s, "jungler", 3, "top")];
  play(s, bots, 3 * 60 * 10);
  const p = s.world.players[3];
  assert.ok(p.campKills >= 2, `camp kills after three minutes: ${p.campKills}`);
  const e = getEntity(s.world, p.entityId) as Entity;
  assert.ok(e.alive || p.deaths > 0);
});

test("jungler: on a map without camps it plays its lane", () => {
  const map = tinyMap();
  map.camps = [];
  const s = scene({ map, waves: true });
  play(s, [bot(s, "jungler", 0)], 600);
  assert.ok(operative(s, 0).x > 20, "out on the lane");
});
