// The complete scripts of docs/scripting/tutorial.md (the Lua blocks that start with "-- file: main.lua") run
// as written, each in a staged scene that gives it something to do. A script of the tutorial that halts, or
// that does not do what its station says, fails here.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import type { Command, ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, createDrone, step, submitCommand } from "@cyberlane/sim";
import type { Scene } from "../../sim/test/helpers.ts";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import { equip } from "../../sim/test/programs.ts";
import { createScriptHost } from "../src/index.ts";
import { loadScript } from "../src/node.ts";
import { hostFor, initFor } from "./helpers.ts";

const TUTORIAL = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "docs", "scripting", "tutorial.md");

/** The complete scripts of the tutorial, in the order of the text. */
function scripts(): string[] {
  const text = readFileSync(TUTORIAL, "utf8");
  const found: string[] = [];
  const fence = /```lua\n([\s\S]*?)```/g;
  for (let m = fence.exec(text); m; m = fence.exec(text)) if (m[1].startsWith("-- file: main.lua")) found.push(m[1]);
  return found;
}

const program = (build: string, id: string): ProgramDef => (BUILDS[build].opening.find((s) => "program" in s && s.program.id === id) as { program: ProgramDef }).program;

/** Seat 0 in the lane with two line shots, an enemy Operative with a line shot of its own, and Drones. */
function stage(): Scene {
  const s = scene();
  equip(s, 0, [program("poke", "needle"), program("poke", "lance"), UPLINK], { weapon: 1 });
  equip(s, 2, [program("poke", "needle"), program("zone", "mire")]);
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 1), 12, 18);
  place(s, operative(s, 2), 42, 20);
  place(s, operative(s, 3), 70, 22);
  run(s, 3);
  return s;
}

interface Outcome {
  log: string[];
  sent: Command[];
}

/** Runs a script for seat 0; `each` may act for the other seats before every window. */
async function fly(s: Scene, source: string, windows: number, each?: (window: number) => void): Promise<Outcome> {
  const log: string[] = [];
  const sent: Command[] = [];
  const host = await hostFor(s, 0, source, { log });
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  for (let w = 0; w < windows; w++) {
    if (each) each(w);
    const result = host.onWindow(buildPlayerView(s.ctx, s.world, 0));
    assert.equal(host.haltReason, null, host.haltReason?.detail);
    for (const cmd of result.commands) {
      sent.push(cmd);
      submitCommand(s.ctx, s.world, 0, cmd);
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  return { log, sent };
}

const types = (o: Outcome): Set<string> => new Set(o.sent.map((c) => c.type));

test("tutorial: the text has eleven complete scripts", () => {
  assert.equal(scripts().length, 11);
});

test("tutorial 0: the first script says where it stands", async () => {
  const o = await fly(stage(), scripts()[0], 60);
  assert.match(o.log[0], /^seat 0 on team A, map Tiny$/);
  assert.match(o.log[1], /s: at 36, 20 with \d+ Integrity and \d+ Credits$/);
  assert.equal(o.sent.length, 0);
});

test("tutorial 1: both orbwalkers shoot and walk, and the one from the library gives no attack time away", async () => {
  const hp = (s: Scene): number => operative(s, 2).hp;
  const naive = stage();
  const before = hp(naive);
  // Eight seconds: long enough for several shots, short enough that the target is still alive at the end.
  const first = await fly(naive, scripts()[1], 80);
  assert.ok(types(first).has("attack") && types(first).has("move"));
  const library = stage();
  const second = await fly(library, scripts()[2], 80);
  assert.ok(types(second).has("attack") && types(second).has("move"));
  const lostNaive = before - hp(naive);
  const lostLibrary = before - hp(library);
  assert.ok(lostNaive > 0, "the first orbwalker hits");
  assert.ok(lostLibrary >= lostNaive, `the library's orbwalker deals at least as much: ${lostLibrary} against ${lostNaive}`);
});

test("tutorial 2: the last-hit script takes the Drone that its shot will kill, and leaves the healthy one", async () => {
  const s = stage();
  place(s, operative(s, 2), 66, 20);
  const low = createDrone(s.ctx, s.world, 1, 0, "melee", 40, 19);
  const healthy = createDrone(s.ctx, s.world, 1, 0, "melee", 40, 21);
  low.hp = 20;
  const full = healthy.hp;
  const o = await fly(s, scripts()[3], 40);
  assert.ok(low.hp <= 0, "the low Drone is dead");
  assert.equal(healthy.hp, full, "the healthy one was not shot");
  assert.deepEqual([...types(o)], ["attack"]);
  assert.equal(s.world.players[0].lastHits, 1);
});

test("tutorial 3: the dodging script steps out of a line shot", async () => {
  const s = stage();
  const me = operative(s, 0);
  // From the far end of the shot's range: from six metres nobody walks out of it.
  place(s, operative(s, 2), 47.5, 20);
  const before = me.hp;
  const o = await fly(s, scripts()[4], 30, (w) => {
    if (w === 2) submitCommand(s.ctx, s.world, 2, { type: "cast", program: "needle", x: me.x, y: me.y });
  });
  assert.ok(o.log.some((l) => l.includes("stepping out of needle")), o.log.join(" | "));
  assert.ok(types(o).has("move"));
  assert.equal(me.hp, before, "the shot missed");
});

test("tutorial 4: Programs are read from public builds, and line shots are led and cast", async () => {
  const told = await fly(stage(), scripts()[5], 3);
  assert.equal(told.log.length, 2, told.log.join(" | "));
  assert.match(told.log[0], /^seat 2 has needle: active, needs point, reaches 13\.0 m, about \d+ damage, holds for 0\.0 s$/);
  assert.match(told.log[1], /^seat 2 has mire: /);
  const s = stage();
  const before = operative(s, 2).hp;
  const shots = await fly(s, scripts()[6], 40);
  const casts = shots.sent.filter((c) => c.type === "cast");
  assert.ok(casts.length >= 2, "both line shots go out");
  assert.ok(operative(s, 2).hp < before, "and one of them hits a standing target");
});

test("tutorial 5: the shopping script asks for prices and buys the cheaper step", async () => {
  const s = stage();
  place(s, operative(s, 0), 8, 20);
  s.world.players[0].credits = 3000;
  const price = buildPlayerView(s.ctx, s.world, 0).self.buildPrice;
  const o = await fly(s, scripts()[7], 6);
  assert.equal(o.log.length, 5, o.log.join(" | "));
  for (const line of o.log) assert.match(line, /^one level of \w+ +costs +\d+ Credits now$/);
  assert.deepEqual([...types(o)], ["commit"]);
  assert.ok(buildPlayerView(s.ctx, s.world, 0).self.buildPrice > price, "the build grew");
});

test("tutorial 5: the adaptive buyer answers the enemies' builds: Plating, Firewall, Control resilience", async () => {
  const buys = async (enemies: ProgramDef[]): Promise<{ log: string[]; augments: Record<string, number> }> => {
    const s = stage();
    for (const seat of [2, 3]) equip(s, seat, enemies);
    place(s, operative(s, 0), 8, 20);
    s.world.players[0].credits = 3000;
    const o = await fly(s, scripts()[8], 4);
    assert.deepEqual([...types(o)], ["commit"], o.log.join(" | "));
    return { log: o.log, augments: s.world.players[0].build.augments };
  };
  // Basic attacks only: Plating. Two line shots each: Firewall. A stun each: Control resilience first.
  const level = (a: Record<string, number>, id: string): number => a[id] ?? 0;
  const basic = await buys([]);
  assert.match(basic.log[0], /^0 Tech, 100 Kinetic, 0\.0 s held: plating for \d+$/);
  assert.ok(level(basic.augments, "plating") >= 1 && level(basic.augments, "firewall") === 0, JSON.stringify(basic.augments));
  const shots = await buys([program("poke", "needle"), program("poke", "lance")]);
  assert.match(shots.log[0], /^240 Tech, 100 Kinetic, 0\.0 s held: firewall for \d+$/);
  assert.ok(level(shots.augments, "firewall") >= 1 && level(shots.augments, "plating") === 0, JSON.stringify(shots.augments));
  const stun = await buys([program("burst", "lock")]);
  assert.match(stun.log[0], /1\.6 s held: resilience for \d+$/);
  assert.ok(level(stun.augments, "resilience") >= 1, JSON.stringify(stun.augments));
});

test("tutorial 6: the shortest bot, with the manifest from the text, plays without Programs", async () => {
  const text = readFileSync(TUTORIAL, "utf8");
  const main = /```lua\n(local pilot = require\("common\.pilot"\)[\s\S]*?)```/.exec(text);
  const manifest = /```json\n(\{\s*"name": "bot-mine"[\s\S]*?)```/.exec(text);
  assert.ok(main && manifest, "the text has the bot and its manifest");
  const common = loadScript("bot-baseline").files;
  const s = stage();
  const log: string[] = [];
  const host = await createScriptHost({
    package: { manifest: JSON.parse(manifest[1]), files: { ...common, "main.lua": main[1] } },
    params: { lane: "mid", role: "lane" },
    init: initFor(s, 0),
    onLog: (line) => log.push(line),
  });
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  const before = operative(s, 2).hp;
  const sent = new Set<string>();
  for (let w = 0; w < 100; w++) {
    const result = host.onWindow(buildPlayerView(s.ctx, s.world, 0));
    assert.equal(host.haltReason, null, host.haltReason?.detail);
    for (const cmd of result.commands) {
      sent.add(cmd.type);
      submitCommand(s.ctx, s.world, 0, cmd);
    }
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  assert.ok(sent.has("attack"), [...sent].join(","));
  assert.ok(operative(s, 2).hp < before, "it fights the Operative in its lane");
});

test("tutorial 9: the key script waits for its key, then attacks the nearest enemy Operative", async () => {
  const text = readFileSync(TUTORIAL, "utf8");
  const manifest = /```json\n(\{\s*"name": "my-engage"[\s\S]*?)```/.exec(text);
  assert.ok(manifest, "the text has the manifest with the key");
  const s = stage();
  const host = await createScriptHost({ package: { manifest: JSON.parse(manifest[1]), files: { "main.lua": scripts()[9] } }, init: initFor(s, 0) });
  const window = (): Command[] => {
    const result = host.onWindow(buildPlayerView(s.ctx, s.world, 0));
    assert.equal(host.haltReason, null, host.haltReason?.detail);
    for (const cmd of result.commands) submitCommand(s.ctx, s.world, 0, cmd);
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
    return result.commands;
  };
  for (let w = 0; w < 5; w++) assert.deepEqual(window(), []);
  host.deliver({ type: "key", action: "engage", down: true });
  const enemy = buildPlayerView(s.ctx, s.world, 0).players[2].entityId;
  assert.deepEqual(window(), [{ type: "attack", target: enemy }]);
});

test("tutorial 10: the drawing script keeps one ring, marks the nearest enemy and says when it is in reach, and sends nothing", async () => {
  const s = stage();
  const host = await hostFor(s, 0, scripts()[10]);
  const kinds: string[][] = [];
  for (let w = 0; w < 3; w++) {
    const r = host.onWindow(buildPlayerView(s.ctx, s.world, 0));
    assert.equal(host.haltReason, null, host.haltReason?.detail);
    assert.equal(r.commands.length, 0);
    kinds.push(r.draws.map((d) => `${d.kind}:${d.key}`));
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  assert.deepEqual(kinds[2], ["ring:range", "marker:target", "line:aim", "text:state"]);
});
