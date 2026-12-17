// The default bots and the neutral objectives (M5): who takes a pickup, who captures and defends the Relay, and
// when a group goes for the Wrecker or leaves it alone.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity } from "@cyberlane/sim";
import { buildPlayerView, dropPickup, getEntity, isWellFormed, step, submitCommand, teamName } from "@cyberlane/sim";
import type { Bot } from "../src/index.ts";
import { createBot } from "../src/index.ts";
import type { Scene } from "../../sim/test/helpers.ts";
import { hit, loadMap, operative, place, scene } from "../../sim/test/helpers.ts";

const RELAY = { x: 120, y: 47 };
const PIT = { x: 120, y: 103 };
/** Team A's roster on District: solo lane, two on the duo lane, the jungler. */
const ROSTER: [string, string][] = [["laner", "top"], ["laner", "bottom"], ["denier", "bottom"], ["jungler", "top"]];

function district(objectives: Record<string, unknown> = {}): Scene {
  return scene({ map: loadMap("district"), teamSize: 4, balance: { objectives: { relay: { firstSeconds: 1 }, wrecker: { firstSpawnSeconds: 1 }, ...objectives } } });
}

function bot(s: Scene, type: string, seat: number, lane: string): Bot {
  const p = s.world.players[seat];
  return createBot(type, {
    seat,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    seed: 7,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: s.ctx.map,
    balance: s.ctx.balance,
    mode: s.ctx.mode,
    lane,
  });
}

/** Bots for team A's four seats; team B's Operatives stand where a test puts them. */
function teamA(s: Scene): (Bot | null)[] {
  const bots: (Bot | null)[] = ROSTER.map(([type, lane], seat) => bot(s, type, seat, lane));
  for (let seat = 4; seat < 8; seat++) bots.push(null);
  return bots;
}

function play(s: Scene, bots: (Bot | null)[], seconds: number, until?: () => boolean): void {
  const windows = Math.round((seconds * s.ctx.rules.tickRate) / s.ctx.windowTicks);
  for (let w = 0; w < windows && s.world.winner === -1; w++) {
    if (until && until()) return;
    for (let seat = 0; seat < bots.length; seat++) {
      const b = bots[seat];
      if (!b) continue;
      for (const cmd of b.onWindow(buildPlayerView(s.ctx, s.world, seat))) {
        assert.ok(isWellFormed(cmd), `seat ${seat} sent a malformed command: ${JSON.stringify(cmd)}`);
        assert.ok(submitCommand(s.ctx, s.world, seat, cmd), "accepted into the buffer");
      }
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
}

function wrecker(s: Scene): Entity {
  return getEntity(s.world, s.world.wrecker.entityId) as Entity;
}

test("objectives: the bot nearest to a pickup takes it, the others stay with their work", () => {
  const s = district();
  const bots = teamA(s);
  place(s, operative(s, 0), 112, 25);
  place(s, operative(s, 3), 104, 27);
  dropPickup(s.ctx, s.world, "BITE", 120, 25, 0, -1);
  play(s, bots, 6, () => s.world.players[0].buffs.length > 0);
  assert.deepEqual(s.world.players[0].buffs.map((b) => b.name), ["BITE"], "the nearer bot holds it");
  assert.equal(s.world.players[3].buffs.length, 0);
  // A pickup under an enemy tower is left alone.
  const tower = s.world.structures.find((t) => t.team === 1 && t.subtype === "outer" && t.lane === 0) as Entity;
  dropPickup(s.ctx, s.world, "ESCORT", tower.x - 4, tower.y, 0, -1);
  play(s, bots, 8);
  assert.equal(s.world.players.slice(0, 4).some((p) => p.buffs.some((b) => b.name === "ESCORT")), false);
});

test("objectives: a bot captures the free Relay, and the team defends it when the mast shows an enemy capture", () => {
  const s = district();
  // Nobody plays team B here and its structures do not shoot: its Core has to outlast the Relay's lock.
  for (const e of s.world.structures) {
    if (e.team === 1 && e.subtype === "core") {
      e.maxHp *= 100;
      e.hp = e.maxHp;
    }
  }
  const bots = teamA(s);
  play(s, bots, 150, () => s.world.relay.owner === 0);
  assert.equal(s.world.relay.owner, 0, "captured within the first minutes");
  const lockedUntil = s.world.relay.lockedUntil;
  play(s, bots, 200, () => s.world.tick >= lockedUntil);
  assert.ok(s.world.tick >= lockedUntil, `the lock has run out (tick ${s.world.tick}, locked until ${lockedUntil}, winner ${s.world.winner}, owner ${s.world.relay.owner})`);
  // Start the defense with a laner within response distance regardless of where the opening took it.
  place(s, operative(s, 0), 120, 34);
  // An enemy steps into the circle. It does not fight back, so a defender that comes drives it down.
  const enemy = operative(s, 4);
  place(s, enemy, RELAY.x + 3, RELAY.y);
  play(s, bots, 30, () => enemy.hp < enemy.maxHp);
  assert.ok(enemy.hp < enemy.maxHp, "a defender came and shot at it");
  assert.equal(s.world.relay.owner, 0, "and the Relay was not lost");
});

test("objectives: a group takes a Wrecker it can afford and leaves alone one it cannot", () => {
  // Two enemies have just died (the kill feed tells every bot), so team A outnumbers team B by two.
  const stage = (s: Scene): (Bot | null)[] => {
    const bots = teamA(s);
    for (const [seat, x, y] of [[0, 110, 103], [1, 108, 100], [3, 108, 106]]) place(s, operative(s, seat), x, y);
    // A whole number of command windows, so that the bots read the kill feed at a window boundary.
    for (let i = 0; i < 33; i++) step(s.ctx, s.world);
    for (const seat of [4, 5]) hit(s, operative(s, seat), 99999, operative(s, 2));
    return bots;
  };
  // At the start of a match three regulation Operatives need 27 seconds for 4000 Integrity and would lose more
  // than half of theirs: no call, even with the enemy down by two.
  const hard = district();
  const hardBots = stage(hard);
  play(hard, hardBots, 25);
  assert.equal(wrecker(hard).hp, wrecker(hard).maxHp, "nobody started the fight");
  assert.equal(hard.world.wrecker.takenBy, -1);
  // A Wrecker of 1000 Integrity is down in seven seconds: the three of them gather and take it.
  const easy = district({ wrecker: { firstSpawnSeconds: 1, neutral: { integrity: 1000 } } });
  const easyBots = stage(easy);
  play(easy, easyBots, 40, () => easy.world.wrecker.takenBy >= 0);
  assert.equal(easy.world.wrecker.takenBy, 0);
  // At even numbers the same group leaves the same Wrecker alone.
  const even = district({ wrecker: { firstSpawnSeconds: 1, neutral: { integrity: 1000 } } });
  const evenBots = teamA(even);
  for (const [seat, x, y] of [[0, 110, 103], [1, 108, 100], [3, 108, 106]]) place(even, operative(even, seat), x, y);
  play(even, evenBots, 25);
  assert.equal(wrecker(even).hp, wrecker(even).maxHp, "no call without an advantage in numbers");
  assert.ok(Math.abs(PIT.x - 120) < 1);
});

test("objectives: the jungler values a buff camp above a camp that pays Credits only", () => {
  // The Relay and the Wrecker are off here, so that the camps are the only thing to decide about.
  const s = scene({ map: loadMap("district"), teamSize: 4, balance: { objectives: { relay: { implemented: false }, wrecker: { implemented: false } } } });
  const jungler = bot(s, "jungler", 3, "top");
  // At the junction below the strays camp of the bottom loop: the strays (70 Credits) are 14 m away, the hounds
  // with BITE (80 Credits and the buff) further. Worth per second sends it to the hounds.
  const hounds = s.ctx.map.camps.find((c) => c.side === "A" && c.type === "hounds") as { x: number; y: number };
  place(s, operative(s, 3), 91.5, 75);
  for (let i = 0; i < 31 * 30; i++) step(s.ctx, s.world);
  const moves = jungler.onWindow(buildPlayerView(s.ctx, s.world, 3)).filter((c) => c.type === "move");
  assert.deepEqual(moves, [{ type: "move", x: hounds.x, y: hounds.y }], "it sets off for the buff camp");
  // With the buffs switched off in the data the same bot takes the nearest camp for its Credits.
  const plain = scene({ map: loadMap("district"), teamSize: 4, balance: { buffs: { BITE: { implemented: false }, ESCORT: { implemented: false }, OVERCLOCK: { implemented: false } }, objectives: { relay: { implemented: false }, wrecker: { implemented: false } } } });
  const other = bot(plain, "jungler", 3, "top");
  place(plain, operative(plain, 3), 91.5, 75);
  for (let i = 0; i < 31 * 30; i++) step(plain.ctx, plain.world);
  const commands = other.onWindow(buildPlayerView(plain.ctx, plain.world, 3));
  assert.ok(commands.length > 0, "it does something");
  assert.ok(!commands.some((c) => c.type === "move" && c.x === hounds.x && c.y === hounds.y), "without buffs the hounds are not the first choice");
});
