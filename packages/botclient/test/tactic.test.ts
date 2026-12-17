// The generic tactic: it reads what a Program does from its definition, and plays builds it has never seen:
// control before damage, the dodgeable shot while the target is held, protection when hurt, flight with a dash.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, ProgramDef } from "@cyberlane/sim";
import { DEFAULT_PRICING, buildPlayerView, createPreview, isWellFormed, step, submitCommand, teamName } from "@cyberlane/sim";
import type { Bot, BuildSpec } from "../src/index.ts";
import { BUILDS, analyse, createBuildBot } from "../src/index.ts";
import type { Scene } from "../../sim/test/helpers.ts";
import { loadBalance, operative, place, scene } from "../../sim/test/helpers.ts";
import { cast, equip, recharge } from "../../sim/test/programs.ts";

const time = (seconds: number): unknown => ({ block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds }] });
const preview = createPreview(loadBalance(), DEFAULT_PRICING, 3);
const STATS = { weaponPower: 50, compute: 0, maxIntegrity: 600 };

function read(def: ProgramDef): ReturnType<typeof analyse> {
  const r = preview.validate(def);
  assert.ok(r.program, r.errors.join(" | "));
  return analyse(r.program, STATS);
}

function botFor(s: Scene, spec: BuildSpec, seat: number): Bot {
  const p = s.world.players[seat];
  return createBuildBot(spec)({ seat, team: teamName(p.team), slot: p.slot, teamSize: s.ctx.teamSize, seed: 7, tickRate: s.ctx.rules.tickRate, windowTicks: s.ctx.windowTicks, map: s.ctx.map, balance: s.ctx.balance, mode: s.ctx.mode, pricing: DEFAULT_PRICING, lane: "mid" });
}

function play(s: Scene, bots: (Bot | null)[], windows: number, onCommand?: (seat: number, cmd: Command, tick: number) => void): void {
  for (let w = 0; w < windows && s.world.winner === -1; w++) {
    for (let seat = 0; seat < bots.length; seat++) {
      const b = bots[seat];
      if (!b) continue;
      for (const cmd of b.onWindow(buildPlayerView(s.ctx, s.world, seat))) {
        assert.ok(isWellFormed(cmd), JSON.stringify(cmd));
        assert.ok(submitCommand(s.ctx, s.world, seat, cmd));
        onCommand?.(seat, cmd, s.world.tick);
      }
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
}

function spec(name: string, programs: ProgramDef[], dodge = false): BuildSpec {
  return { name, idea: "test", opening: programs.map((program) => ({ program })), kit: [], plans: [["integrity"]], dodge, uplink: null };
}

const HOLD: ProgramDef = { id: "hold", root: { block: "act.active", charges: time(12), do: [{ block: "del.target_enemy", range: 9, affects: ["operative"], effects: [{ block: "cc.root", seconds: 1.5 }] }] } };
const BOLT: ProgramDef = { id: "bolt", root: { block: "act.active", castTime: 0.3, charges: time(6), do: [{ block: "del.line", range: 14, width: 1, speed: 12, affects: ["operative"], onHit: [{ block: "dmg.direct", amount: 90 }] }] } };
const WARD: ProgramDef = { id: "ward", root: { block: "act.active", charges: time(10), do: [{ block: "def.shield", amount: 120, seconds: 4 }] } };
const HOP: ProgramDef = { id: "hop", root: { block: "act.active", charges: time(10), do: [{ block: "mob.dash", distance: 7 }] } };

test("tactic: a definition is read for aim, shape, reach and what it does", () => {
  const lock = read(BUILDS.burst.opening.map((s) => ("program" in s ? s.program : null)).find((p) => p !== null && p.id === "lock") as ProgramDef);
  assert.deepEqual([lock.aim, lock.shape, lock.castRange, lock.stun, lock.damage, lock.bandwidth, lock.hostile], ["enemy", "target", 8, 0.8, 10, 90, true]);
  const bolt = read(BOLT);
  assert.deepEqual([bolt.aim, bolt.shape, bolt.reach, bolt.speed, bolt.width, bolt.windup, bolt.damage, bolt.multi], ["point", "line", 14, 12, 1, 0.3, 90, false]);
  const mire = read(BUILDS.zone.opening.map((step) => ("program" in step ? step.program : null)).find((p) => p !== null && p.id === "mire") as ProgramDef);
  assert.deepEqual([mire.shape, mire.radius, mire.delay, mire.multi, mire.affects.includes("drone")], ["circle", 2.6, 0.4, true, true]);
  assert.ok(mire.damage > 0 && mire.slow > 0);
  const ward = read(WARD);
  assert.deepEqual([ward.aim, ward.hostile, ward.shield, ward.shape], ["none", false, 120, "none"]);
  const hop = read(HOP);
  assert.deepEqual([hop.move, hop.moveDistance, hop.groundMobility, hop.blink], ["aim", 7, true, false]);
  const finish = read({ id: "f", root: { block: "act.active", charges: time(9), do: [{ block: "del.target_enemy", range: 6, effects: [{ block: "dmg.execute", threshold: 0.2 }] }] } });
  assert.equal(finish.needsLow, 0.2);
  const sting = read({ id: "s", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 10 }] } } });
  assert.equal(sting.kind, "passive");
  // A chosen drawback is no reason to cast: the self-slow does not make the Program hostile to anyone.
  const burden = read({ id: "b", root: { block: "act.active", charges: time(9), do: [{ block: "def.heal", amount: 100 }, { block: "del.self", effects: [{ block: "cc.slow", pct: 0.5, seconds: 2 }] }] } });
  assert.deepEqual([burden.hostile, burden.heal, burden.slow], [false, 100, 0]);
});

test("tactic: control comes first, and the shot that could be dodged follows while the target is held", () => {
  const s = scene({ waves: false });
  // The target dodges whatever it can: alone, the slow bolt from eleven metres never lands on it.
  const bots = [botFor(s, spec("combo", [BOLT, HOLD]), 0), null, botFor(s, spec("dummy", [], true), 2), null];
  for (const seat of [0, 2]) s.world.players[seat].credits = 6000;
  play(s, bots, 12);
  assert.deepEqual(s.world.players[0].build.programs.map((p) => p.id), ["bolt", "hold"]);
  place(s, operative(s, 0), 34, 17);
  place(s, operative(s, 2), 42, 17);
  recharge(s, 0);
  const casts: { program: string; tick: number }[] = [];
  const before = operative(s, 2).hp;
  play(s, bots, 40, (seat, cmd, tick) => {
    if (seat === 0 && cmd.type === "cast") casts.push({ program: cmd.program, tick });
  });
  assert.ok(casts.length >= 2, JSON.stringify(casts));
  assert.equal(casts[0].program, "hold", "the root opens");
  assert.equal(casts[1].program, "bolt", "the bolt follows");
  assert.ok(casts[1].tick - casts[0].tick <= 2 * s.ctx.windowTicks, "within two windows, while the root lasts");
  assert.ok(before - operative(s, 2).hp >= 60, "and it lands");
});

test("tactic: a hurt bot shields itself, and one that flees uses its dash toward home", () => {
  const s = scene({ waves: false });
  const bots = [botFor(s, spec("safe", [WARD, HOP]), 0), null, botFor(s, spec("plain", []), 2), null];
  for (const seat of [0, 2]) s.world.players[seat].credits = 6000;
  play(s, bots, 12);
  const me = operative(s, 0);
  place(s, me, 38, 17);
  place(s, operative(s, 2), 43, 17);
  recharge(s, 0);
  me.hp = me.maxHp * 0.5;
  const used: string[] = [];
  play(s, bots, 6, (seat, cmd) => {
    if (seat === 0 && cmd.type === "cast") used.push(cmd.program);
  });
  assert.ok(used.includes("ward"), `shield when hurt and under fire: ${used.join(", ")}`);
  me.hp = me.maxHp * 0.12;
  const x = me.x;
  play(s, bots, 6, (seat, cmd) => {
    if (seat === 0 && cmd.type === "cast") used.push(cmd.program);
  });
  assert.ok(used.includes("hop"), `dash when leaving: ${used.join(", ")}`);
  assert.ok(me.x < x - 5, "toward its own base");
});

test("tactic: resources and charges are respected: nothing is cast that cannot be paid", () => {
  const s = scene({ waves: false });
  const dear: ProgramDef = { id: "dear", root: { block: "act.active", charges: time(2), cost: { block: "res.cost", bandwidth: 200 }, do: [{ block: "del.target_enemy", range: 9, effects: [{ block: "dmg.direct", amount: 10 }] }] } };
  const bots = [botFor(s, spec("dear", [dear]), 0), null, botFor(s, spec("plain", []), 2), null];
  for (const seat of [0, 2]) s.world.players[seat].credits = 6000;
  play(s, bots, 12);
  place(s, operative(s, 0), 36, 17);
  place(s, operative(s, 2), 42, 17);
  recharge(s, 0);
  let casts = 0;
  play(s, bots, 80, (seat, cmd) => {
    if (seat === 0 && cmd.type === "cast") casts++;
  });
  const refused = s.world.seatEvents[0].filter((ev) => ev.type === "rejected");
  // 300 Bandwidth and 3 per second: one cast at once, a second after about 33 seconds; eight seconds allow one.
  assert.equal(casts, 1);
  assert.deepEqual(refused, []);
});

test("dodging: a build bot decides whether leaving is worth it; a weak zone is no reason to give up its place", () => {
  const zone = (amount: number, extra: unknown[] = []): ProgramDef => ({ id: "zone", root: { block: "act.active", charges: time(5), do: [{ block: "del.circle", range: 12, radius: 3, atPoint: [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, effects: [{ block: "dmg.direct", amount }, ...extra] }] }] } });
  const left = (program: ProgramDef): boolean => {
    const s = scene({ waves: false });
    const dodger = botFor(s, spec("steady", [], true), 0);
    place(s, operative(s, 0), 34, 17);
    place(s, operative(s, 2), 42, 17);
    equip(s, 2, [program]);
    cast(s, 2, "zone", { x: 34, y: 17 }, 1);
    let moved = false;
    play(s, [dodger], 6, (_seat, cmd) => {
      if (cmd.type === "move" && Math.abs(cmd.x - 34) + Math.abs(cmd.y - 17) > 2 && cmd.x < 40) moved = true;
    });
    return moved;
  };
  assert.equal(left(zone(4)), false, "twelve points over the next pulses: it stays");
  assert.equal(left(zone(40)), true, "a fifth of its Integrity: it leaves");
});
