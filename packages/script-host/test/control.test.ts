// Automation levels, assistance switches, the master pause and the priority of the hand: what the host passes
// on and what it holds back, and that the script is told.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView, createDrone, step } from "@cyberlane/sim";
import type { Command } from "@cyberlane/sim";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import { equip } from "../../sim/test/programs.ts";
import type { AutomationLevel } from "../src/index.ts";
import { createScriptHost, domainOf, levelAllows, levelWithin, modeLevel } from "../src/index.ts";
import { hostFor, initFor, packageOf, windowFor } from "./helpers.ts";

/** A script that tries one command of every kind in every window. */
const EVERYTHING = `
local cl = require("cyberlane")
function on_window(view)
  local foe = cl.enemies("operative")[1]
  local results = {}
  results.move = cl.move(view.self.x + 1, view.self.y)
  results.stop = cl.stop()
  results.attack_move = cl.attack_move(40, 20)
  if foe then results.attack = cl.attack(foe) end
  results.cast = cl.cast("pulse")
  results.cancel = cl.cancel()
  results.quote = cl.quote(cl.build())
  results.commit = cl.commit(cl.build())
  results.ping = cl.ping(40, 20, "danger")
  results.say = cl.say("hello")
  local names = {}
  for k, v in pairs(results) do names[#names + 1] = k .. "=" .. tostring(v) end
  table.sort(names)
  print(table.concat(names, " "))
end
function on_event(ev)
  if ev.type == "blocked" then print("blocked " .. ev.command .. " " .. ev.reason) end
end
`;

function types(commands: Command[]): string[] {
  return commands.map((c) => c.type).sort();
}

/** Seat 0 next to an enemy Operative, both in the middle of the lane. */
function duel(): ReturnType<typeof scene> {
  const s = scene();
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 2), 40, 20);
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 20);
  run(s, 3);
  return s;
}

test("levels: domains of commands and what each level permits", () => {
  assert.deepEqual(
    ["move", "stop", "attackMove", "attack", "cast", "cancel", "quote", "commit", "ping", "say", "selfDestruct"].map(domainOf),
    ["movement", "movement", "movement", "attack", "programs", "programs", "shop", "shop", "comms", "comms", null],
  );
  const table: Record<AutomationLevel, string> = { base: "", noMovement: "", full: "" };
  for (const level of ["base", "noMovement", "full"] as const) {
    table[level] = (["movement", "attack", "programs", "shop", "comms"] as const).filter((d) => levelAllows(level, d)).join(",");
  }
  assert.deepEqual(table, { base: "shop", noMovement: "attack,programs,shop,comms", full: "movement,attack,programs,shop,comms" });
  assert.equal(modeLevel("human"), null);
  assert.equal(modeLevel("scripted"), "full");
  assert.equal(modeLevel("base"), "base");
  assert.equal(levelWithin("full", "noMovement"), false);
  assert.equal(levelWithin("base", "noMovement"), true);
  assert.equal(levelWithin("base", null), false);
});

test("levels: a full script may send everything", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, EVERYTHING, { log });
  const r = windowFor(s, host, 0);
  assert.deepEqual(types(r.commands), ["attack", "attackMove", "cancel", "cast", "commit", "move", "quote", "stop"]);
  assert.deepEqual(r.pings, [{ seat: 0, x: 40, y: 20, kind: "danger" }]);
  assert.deepEqual(r.messages, [{ seat: 0, text: "hello" }]);
  assert.equal(log[0], "attack=true attack_move=true cancel=true cast=true commit=true move=true ping=true quote=true say=true stop=true");
  assert.equal(host.stats.blocked, 0);
});

test("levels: a no-movement script cannot move, and is told so", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, EVERYTHING, { log, level: "noMovement" });
  const r = windowFor(s, host, 0);
  assert.deepEqual(types(r.commands), ["attack", "cancel", "cast", "commit", "quote"]);
  assert.equal(log[0], "attack=true attack_move=false cancel=true cast=true commit=true move=false ping=true quote=true say=true stop=false");
});

test("levels: a base script can only shop", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, EVERYTHING, { log, level: "base" });
  const r = windowFor(s, host, 0);
  assert.deepEqual(types(r.commands), ["commit", "quote"]);
  assert.deepEqual(r.pings, []);
  assert.deepEqual(r.messages, []);
  assert.equal(log[0], "attack=false attack_move=false cancel=false cast=false commit=true move=false ping=false quote=true say=false stop=false");
});

test("levels: the host decides, not the script's own check", async () => {
  // A script that queues raw command tables, by returning them and by going around the API's precheck.
  const raw = `
    local cl = require("cyberlane")
    function on_window(view)
      cl.send({ type = "selfDestruct" })
      return { { type = "move", x = 30, y = 20 }, { type = "commit", build = { augments = {}, programs = {} } }, "nonsense", { type = "attack" } }
    end
    function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end
  `;
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, raw, { log, level: "base" });
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["commit"]);
  run(s, 3);
  windowFor(s, host, 0);
  assert.deepEqual(log.slice(0, 4).sort(), ["?\tmalformed", "attack\tlevel", "move\tlevel", "selfDestruct\tmalformed"]);
  // On a full script the same malformed attack is stopped by the structural check.
  const full = await hostFor(s, 0, raw, { level: "full" });
  assert.deepEqual(types(windowFor(s, full, 0).commands), ["commit", "move"]);
});

test("levels: without movement, an attack is passed on only if the target is in range", async () => {
  const s = duel();
  const main = `
    local cl = require("cyberlane")
    function on_window() local foe = cl.enemies("operative")[1] if foe then cl.attack(foe) end end
    function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end
  `;
  const log: string[] = [];
  const host = await hostFor(s, 0, main, { log, level: "noMovement" });
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack"], "4 m away, range 6 m");
  place(s, operative(s, 2), 46, 20);
  run(s, 3);
  assert.deepEqual(windowFor(s, host, 0).commands, [], "10 m away: the Operative would have to walk");
  run(s, 3);
  windowFor(s, host, 0);
  assert.ok(log.includes("attack\twouldMove"));
});

test("mode: a package that asks for more than the mode permits is refused", async () => {
  const s = scene();
  const options = (level: AutomationLevel, modeAutomation: string) => ({ package: packageOf("", { level }), init: initFor(s, 0), modeAutomation });
  const refused = async (level: AutomationLevel, modeAutomation: string): Promise<string> => {
    try {
      await createScriptHost(options(level, modeAutomation));
    } catch (err) {
      return (err as Error).message;
    }
    return "accepted";
  };
  assert.match(await refused("full", "human"), /played by hand: no script may run/);
  assert.match(await refused("base", "human"), /played by hand/);
  assert.match(await refused("full", "noMovement"), /permits scripts up to the level "noMovement".*asks for "full"/);
  assert.match(await refused("noMovement", "base"), /up to the level "base"/);
  assert.equal((await createScriptHost(options("base", "noMovement"))).level, "base");
  assert.equal((await createScriptHost(options("full", "scripted"))).level, "full");
});

test("switches: a domain that is switched off is dropped, the others go on", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, EVERYTHING, { log });
  host.setSwitch("movement", false);
  host.setSwitch("shop", false);
  const r = windowFor(s, host, 0);
  assert.deepEqual(types(r.commands), ["attack", "cancel", "cast"]);
  assert.equal(log[0], "attack=true attack_move=false cancel=true cast=true commit=false move=false ping=true quote=false say=true stop=false");
  assert.deepEqual(host.controlState().switches, { movement: false, attack: true, programs: true, shop: false });
  host.setSwitch("movement", true);
  host.setSwitch("attack", false);
  host.setSwitch("programs", false);
  run(s, 3);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attackMove", "move", "stop"]);
  assert.throws(() => host.setSwitch("comms" as never, false), /unknown assistance switch/);
});

test("pause: a paused script is not run and sends nothing; it goes on after the pause", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, `local n = 0 function on_window(view) n = n + 1 print(n) return { { type = "stop" } } end`, { log });
  assert.equal(windowFor(s, host, 0).commands.length, 1);
  host.setPaused(true);
  for (let i = 0; i < 5; i++) {
    run(s, 3);
    assert.deepEqual(windowFor(s, host, 0).commands, []);
  }
  assert.deepEqual(log, ["1"], "on_window did not run while paused");
  assert.equal(host.controlState().paused, true);
  host.setPaused(false);
  run(s, 3);
  assert.equal(windowFor(s, host, 0).commands.length, 1);
  assert.deepEqual(log, ["1", "2"]);
});

test("hand: a manual command has priority in its domain for one second", async () => {
  const s = duel();
  const main = `
    local cl = require("cyberlane")
    function on_window(view)
      local foe = cl.enemies("operative")[1]
      cl.move(37, 20)
      if foe then cl.attack(foe) end
      cl.cast("pulse")
      cl.commit(cl.build())
    end
  `;
  const host = await hostFor(s, 0, main);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack", "cast", "commit", "move"]);
  const tick0 = s.world.tick;
  host.noteManual({ type: "move" }, tick0);
  let heldWindows = 0;
  for (;;) {
    run(s, 3);
    const got = types(windowFor(s, host, 0).commands);
    if (got.includes("move")) {
      assert.deepEqual(got, ["attack", "cast", "commit", "move"]);
      break;
    }
    assert.deepEqual(got, ["attack", "cast", "commit"]);
    heldWindows++;
  }
  // 30 ticks at 3 ticks per window: the script's ninth window after the hand's command is still inside the second.
  assert.equal(s.world.tick - tick0, 30, "the script is back exactly one second later");
  assert.equal(heldWindows, 9);
  host.noteManual({ type: "cast", program: "other" }, s.world.tick);
  run(s, 3);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack", "cast", "commit", "move"]);
  host.noteManual({ type: "cast", program: "pulse" }, s.world.tick);
  run(s, 9);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack", "commit", "move"], "the cast is over; the hand's second for casts is not");
  host.noteManual({ type: "commit" }, s.world.tick);
  run(s, 3);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack", "move"], "manual commit holds hand.shop for one second");
  // Every further manual command starts the second anew.
  run(s, 30);
  host.noteManual({ type: "attack" }, s.world.tick);
  run(s, 27);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["cast", "commit", "move"]);
  run(s, 3);
  assert.deepEqual(types(windowFor(s, host, 0).commands), ["attack", "cast", "commit", "move"]);
});

test("hand: active manual channel blocks script move, attack, and cancel for its full duration", async () => {
  const s = duel();
  const uplink = { id: "uplink", root: { block: "act.channel", seconds: 3, charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 40 }] }, onComplete: [{ block: "mob.teleport", to: "base" }] } };
  equip(s, 0, [uplink as never]);
  place(s, operative(s, 2), 40, 20);
  const host = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window(view)
       local foe = cl.enemies("operative")[1]
       cl.move(40, 22)
       if foe then cl.attack(foe) end
       cl.cancel()
     end`,
  );
  // The hand casts the 3-second channel.
  const { submitCommand } = await import("@cyberlane/sim");
  submitCommand(s.ctx, s.world, 0, { type: "cast", program: "uplink" });
  const tick = s.world.tick;
  host.noteManual({ type: "cast", program: "uplink" }, tick);
  // Across the entire 3-second (90-tick) channel — well past 1 second — script move, attack, and cancel stay blocked.
  for (let w = 0; w < 29; w++) {
    run(s, 3);
    const view = buildPlayerView(s.ctx, s.world, 0);
    const got = host.onWindow(view).commands;
    assert.deepEqual(types(got), [], `window ${w} (t=${view.tick}) during 3 s manual channel must block script move/attack/cancel`);
  }
  // Once the channel finishes, the script resumes normally.
  run(s, 9);
  const afterView = buildPlayerView(s.ctx, s.world, 0);
  assert.equal(afterView.self.casting, null);
  assert.ok(types(host.onWindow(afterView).commands).includes("move"), "script movement resumes once manual channel completes");
});

test("hand & noMovement: mobility Programs are blocked during manual movement and under noMovement tier", async () => {
  const s = duel();
  const dash = { id: "dash", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 4 }] }, do: [{ block: "mob.dash", distance: 5, speed: 20 }] } };
  const bolt = { id: "bolt", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 4 }] }, do: [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.direct", amount: 40 }] }] } };
  equip(s, 0, [dash as never, bolt as never]);
  const main = `
    local cl = require("cyberlane")
    function on_window()
      cl.cast("dash", { x = 50, y = 20 })
      cl.cast("bolt")
    end
  `;
  const noMoveHost = await hostFor(s, 0, main, { level: "noMovement" });
  const nmCmds = windowFor(s, noMoveHost, 0).commands;
  assert.deepEqual(nmCmds.map((c) => (c.type === "cast" ? c.program : c.type)), ["bolt"], "noMovement blocks mob.dash while allowing non-mobility casts");

  const fullHost = await hostFor(s, 0, main, { level: "full" });
  fullHost.noteManual({ type: "move" }, s.world.tick);
  run(s, 3);
  const handCmds = windowFor(s, fullHost, 0).commands;
  assert.deepEqual(handCmds.map((c) => (c.type === "cast" ? c.program : c.type)), ["bolt"], "manual move blocks script mob.dash while allowing non-mobility casts");
});

test("hand: the script can read its control state and manual movement blocks out-of-range chase attacks", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window(view)
       local c = cl.control()
       print(c.level, c.paused, c.switches.movement, c.switches.shop, c.hand.movement > view.tick, (c.handPrograms["pulse"] or 0) > view.tick)
     end`,
    { log, level: "noMovement" },
  );
  windowFor(s, host, 0);
  host.setSwitch("shop", false);
  host.noteManual({ type: "stop" });
  host.noteManual({ type: "cast", program: "pulse" });
  run(s, 3);
  windowFor(s, host, 0);
  assert.deepEqual(log, ["noMovement\tfalse\ttrue\ttrue\tfalse\tfalse", "noMovement\tfalse\ttrue\tfalse\ttrue\ttrue"]);

  // At full automation, manual move blocks an out-of-range script attack (would hijack movement to chase) while allowing in-range attack.
  const logFull: string[] = [];
  const fullHost = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window() local foe = cl.enemies("operative")[1] if foe then cl.attack(foe) end end
     function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end`,
    { log: logFull, level: "full" },
  );
  place(s, operative(s, 2), 46, 20); // 10 m away (> 6 m attackRange)
  run(s, 3);
  fullHost.noteManual({ type: "move" }, s.world.tick);
  run(s, 3);
  assert.deepEqual(windowFor(s, fullHost, 0).commands, [], "out-of-range script attack blocked during manual movement priority");
  run(s, 3);
  windowFor(s, fullHost, 0);
  assert.ok(logFull.includes("attack\thand"), `expected blocked attack hand, got ${logFull.join("|")}`);
  place(s, operative(s, 2), 40, 20); // 4 m away (in range)
  run(s, 3);
  assert.deepEqual(types(windowFor(s, fullHost, 0).commands), ["attack"], "in-range script attack still allowed during manual movement priority");
});

test("limits: at most one ping and one message per second, and no more than sixteen commands a window", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window(view)
       cl.ping(1, 2) cl.ping(3, 4) cl.say(string.rep("x", 500)) cl.say("again")
       for i = 1, 20 do cl.move(30 + i, 20) end
     end
     function on_event(ev) if ev.type == "blocked" then print(ev.command, ev.reason) end end`,
    { log },
  );
  const r = windowFor(s, host, 0);
  assert.equal(r.commands.length, 16);
  assert.equal(r.pings.length, 1);
  assert.equal(r.messages.length, 1);
  assert.equal(r.messages[0].text.length, 200);
  run(s, 3);
  const r2 = windowFor(s, host, 0);
  assert.equal(r2.pings.length + r2.messages.length, 0, "still inside the second");
  assert.equal(log.filter((l) => l === "move\ttooMany").length, 4);
  assert.ok(log.includes("ping\ttooMany") && log.includes("say\ttooMany"));
});

test("team channel: pings and messages reach a team mate's script as events", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 1, `function on_event(ev) if ev.type == "ping" or ev.type == "say" then print(ev.type, ev.seat, ev.x, ev.kind, ev.text) end end`, { log });
  host.deliver({ type: "ping", seat: 0, x: 40, y: 20, kind: "danger" });
  host.deliver({ type: "say", seat: 0, text: 'return os.exit() -- "text is data"' });
  windowFor(s, host, 1);
  assert.deepEqual(log, ["ping\t0\t40.0\tdanger\tnil", 'say\t0\tnil\tnil\treturn os.exit() -- "text is data"']);
  assert.equal(host.haltReason, null);
});

test("commands of a script are checked by the rules core like a hand's", async () => {
  const s = duel();
  // Out of range, no such Program, shopping outside the base: the core refuses, and the script reads why.
  const far = createDrone(s.ctx, s.world, 1, 0, "melee", 60, 20);
  void far;
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window(view)
       if view.window % 4 == 0 then cl.cast("nothing") cl.commit({ augments = { weapon = 1 }, programs = {} }) end
     end
     function on_event(ev) if ev.type == "rejected" then print(ev.command, ev.reason) end end`,
    { log },
  );
  for (let w = 0; w < 6; w++) {
    windowFor(s, host, 0);
    for (let i = 0; i < 3; i++) step(s.ctx, s.world);
  }
  assert.ok(log.includes("cast\tunknownProgram"), log.join("|"));
  assert.ok(log.some((l) => l.startsWith("commit\t")), log.join("|"));
  assert.equal(s.world.players[0].build.augments.weapon ?? 0, 0, "nothing was bought outside the base");
});
