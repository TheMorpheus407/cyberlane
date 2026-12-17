// The information boundary, seen from inside a script: two worlds that differ only in what the script's team
// cannot see must give the script identical observations, window after window. The observer below writes down
// everything it can get: the whole view, every event handed to on_event, and what the API's read functions
// answer. Its notes from the two worlds are compared as text.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView, createDrone, step } from "@cyberlane/sim";
import type { Scene } from "../../sim/test/helpers.ts";
import { hit, operative, place, scene, send } from "../../sim/test/helpers.ts";
import { equip } from "../../sim/test/programs.ts";
import type { ScriptHost } from "../src/index.ts";
import { hostFor } from "./helpers.ts";

const OBSERVER = `
local cl = require("cyberlane")
local notes = {}
local function note(text) notes[#notes + 1] = text end

local function dump(v, seen)
  local t = type(v)
  if t == "table" then
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    local parts = {}
    for i = 1, #keys do parts[i] = tostring(keys[i]) .. "=" .. dump(v[keys[i]]) end
    return "{" .. table.concat(parts, ",") .. "}"
  elseif t == "number" then
    return string.format("%.6f", v)
  end
  return tostring(v)
end

function on_event(ev) note("event " .. dump(ev)) end

function on_window(view)
  note("view " .. dump(view))
  note("enemies " .. #cl.enemies() .. " allies " .. #cl.allies() .. " neutrals " .. #cl.neutrals() .. " shots " .. #cl.projectiles() .. " zones " .. #cl.zones())
  note("camps " .. dump(cl.camps()))
  note("score " .. dump(cl.score()))
  note("control " .. dump(cl.control()))
  for seat = 0, #view.players - 1 do note("build " .. seat .. " " .. dump(cl.build(seat))) end
  local text = table.concat(notes, "\\n")
  notes = {}
  for i = 1, #text, 400 do print(string.sub(text, i, i + 399)) end
end
`;

interface Watched {
  scene: Scene;
  host: ScriptHost;
  log: string[];
}

async function watch(s: Scene, seat: number): Promise<Watched> {
  const log: string[] = [];
  const host = await hostFor(s, seat, OBSERVER, { log, limits: { instructionsPerWindow: 50_000_000 } });
  assert.equal(host.haltReason, null);
  return { scene: s, host, log };
}

/** What the script wrote down in this window. */
function observe(w: Watched, seat: number): string {
  w.log.length = 0;
  const result = w.host.onWindow(buildPlayerView(w.scene.ctx, w.scene.world, seat));
  assert.equal(w.host.haltReason, null, w.host.haltReason?.detail);
  assert.equal(result.log.length < 200, true, "the notes fit into the log of a window");
  return w.log.join("");
}

function tick(s: Scene, n: number): void {
  for (let i = 0; i < n; i++) step(s.ctx, s.world);
}

/** Team A watches the lane from x = 30; everything beyond about x = 44 is fog. Seat 3 is parked far away. */
function fogScene(): Scene {
  const s = scene();
  place(s, operative(s, 0), 30, 22);
  place(s, operative(s, 1), 26, 18);
  place(s, operative(s, 3), 72, 22);
  place(s, operative(s, 2), 60, 22);
  return s;
}

const ZONE_SHOT = {
  id: "mire",
  root: {
    block: "act.active",
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 2 }] },
    do: [{ block: "del.circle", range: 11, radius: 2.6, delay: 0.4, atPoint: [{ block: "wld.zone", radius: 2.6, seconds: 3, interval: 0.5, effects: [{ block: "dmg.direct", amount: 8 }] }] }],
  },
};

test("a script observes nothing of what happens in the fog", async () => {
  const x = fogScene();
  const y = fogScene();
  // Both enemies own the same build (builds are public); what they do with it differs.
  for (const s of [x, y]) equip(s, 2, [ZONE_SHOT as never]);
  // World y: the hidden enemy stands elsewhere, is hurt, is rich, and there is one more Drone in the fog.
  place(y, operative(y, 2), 66, 17);
  operative(y, 2).hp = 123;
  y.world.players[2].credits = 4321;
  const a = await watch(x, 0);
  const b = await watch(y, 0);
  const a1 = await watch(x, 1);
  const b1 = await watch(y, 1);
  let compared = 0;
  for (let w = 0; w < 60; w++) {
    if (w === 5) createDrone(y.ctx, y.world, 1, 0, "ranged", 62, 20);
    // In world y only, the hidden Operative walks, casts zones into the fog and shoots its own Drone.
    if (w % 10 === 0) send(y, 2, { type: "move", x: 58 + (w % 20), y: 16 + (w % 3) * 4 });
    if (w % 15 === 7) send(y, 2, { type: "cast", program: "mire", x: 64, y: 20 });
    if (w === 30) hit(y, operative(y, 3), 200, operative(y, 2));
    tick(x, 3);
    tick(y, 3);
    assert.equal(observe(a, 0), observe(b, 0), `window ${w}, seat 0`);
    assert.equal(observe(a1, 1), observe(b1, 1), `window ${w}, seat 1`);
    compared++;
  }
  assert.equal(compared, 60);
  assert.ok(a.log.join("").length > 2000, "the observer does write down the view");
  // The other team does see the difference, through the same observer.
  const c = await watch(x, 2);
  const d = await watch(y, 2);
  assert.notEqual(observe(c, 2), observe(d, 2));
});

test("a script sees an enemy exactly while its team sees it, with true values", async () => {
  const s = fogScene();
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `local cl = require("cyberlane")
     function on_window(view)
       local foes = cl.enemies("operative")
       if #foes == 0 then print("none") else print(#foes, foes[1].x, foes[1].y, foes[1].integrity, foes[1].seat, foes[1].targetId) end
     end`,
    { log },
  );
  const look = (): string => {
    log.length = 0;
    host.onWindow(buildPlayerView(s.ctx, s.world, 0));
    return log[0];
  };
  assert.equal(look(), "none");
  place(s, operative(s, 2), 42, 22);
  assert.equal(look(), "1\t42.0\t22.0\t600.0\t2\tnil");
  place(s, operative(s, 2), 60, 22);
  assert.equal(look(), "none", "gone again when it leaves");
});

test("a departed unit and its nested tables are unreachable from the next view", async () => {
  const s = fogScene();
  const log: string[] = [];
  const host = await hostFor(s, 0, `
    local cl = require("cyberlane")
    local departed, nested
    local function check(value, seen)
      if type(value) ~= "table" or seen[value] then return end
      seen[value] = true
      assert(value ~= departed and value ~= nested, "old entity reachable")
      assert(rawget(value, "private_marker") == nil, "old data reachable")
      for key, child in pairs(value) do check(key, seen); check(child, seen) end
      check(getmetatable(value), seen)
    end
    function on_window(view)
      local foes = cl.enemies("operative") -- populate the host's current index as well
      if not departed then
        assert(#foes == 1)
        departed = foes[1]
        nested = {private_marker = "retained by the script"}
        departed.private_marker = nested
        print("visible")
      else
        assert(#foes == 0 and cl.unit(departed.id) == nil)
        check(view, {})
        assert(departed.private_marker == nested, "retained snapshots remain valid")
        print("unreachable")
      end
    end`, {log});
  place(s, operative(s, 2), 42, 22);
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  place(s, operative(s, 2), 60, 22);
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log, ["visible", "unreachable"]);
});

test("damage from the fog arrives without the attacker", async () => {
  const s = fogScene();
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `function on_event(ev) if ev.type == "damage" then print(ev.target, ev.attacker, ev.amount, ev.sourceKind) end end
     function on_window(view) end`,
    { log },
  );
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  tick(s, 1);
  hit(s, operative(s, 0), 50, operative(s, 2));
  tick(s, 2);
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  const self = buildPlayerView(s.ctx, s.world, 0).self.id;
  assert.deepEqual(log, [`${self}\tnil\t50.0\tbasicAttack`]);
});

test("status events of the host are made from the view alone", async () => {
  // An enemy carries a slow. In one world it walks into the fog and the slow ends there; in the other it walks
  // into the fog and keeps it. A script learns of neither, and it is told "removed" only while it can see.
  const SLOW = { id: "chill", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 1 }] }, do: [{ block: "del.target_enemy", range: 20, effects: [{ block: "cc.slow", pct: 0.5, seconds: 10 }] }] } };
  const make = (): Scene => {
    const s = fogScene();
    place(s, operative(s, 2), 40, 22);
    equip(s, 0, [SLOW as never]);
    return s;
  };
  const x = make();
  const y = make();
  const script = `function on_event(ev) if ev.type == "status" then print(ev.change, ev.kind, ev.hostile, ev.value) end end function on_window() end`;
  const logs: string[][] = [[], []];
  const hosts = [await hostFor(x, 1, script, { log: logs[0] }), await hostFor(y, 1, script, { log: logs[1] })];
  const both = (): void => {
    hosts[0].onWindow(buildPlayerView(x.ctx, x.world, 1));
    hosts[1].onWindow(buildPlayerView(y.ctx, y.world, 1));
  };
  both();
  for (const s of [x, y]) send(s, 0, { type: "cast", program: "chill", target: buildPlayerView(s.ctx, s.world, 0).entities.find((e) => e.seat === 2)?.id });
  for (let w = 0; w < 4; w++) {
    tick(x, 3);
    tick(y, 3);
    both();
  }
  assert.deepEqual(logs[0], ["applied\tslow\ttrue\t0.5"]);
  // Out of sight. In world y the slow is taken away while nobody of team A looks.
  for (const s of [x, y]) place(s, operative(s, 2), 62, 22);
  y.world.statuses.length = 0;
  operative(y, 2).statusCount = 0;
  for (let w = 0; w < 4; w++) {
    tick(x, 3);
    tick(y, 3);
    both();
  }
  assert.deepEqual(logs[0], ["applied\tslow\ttrue\t0.5"], "nothing is reported about a unit that left the view");
  assert.deepEqual(logs[1], logs[0]);
  // Back in sight: the script now sees what is the case in each world.
  for (const s of [x, y]) place(s, operative(s, 2), 40, 22);
  both();
  assert.deepEqual(logs[0], ["applied\tslow\ttrue\t0.5", "applied\tslow\ttrue\t0.5"]);
  assert.deepEqual(logs[1], ["applied\tslow\ttrue\t0.5"]);
});

test("the price preview answers from public content only", async () => {
  // Two worlds in which the script's own situation differs (Credits, reservations, place): the preview is the
  // same, because it is the published price function and knows nothing about a match.
  const x = fogScene();
  const y = fogScene();
  y.world.players[0].credits = 99999;
  y.world.players[2].credits = 1;
  place(y, operative(y, 2), 64, 18);
  const script = `
    local cl = require("cyberlane")
    function on_window(view)
      local b = cl.build()
      b.augments.weapon = 2
      b.programs[#b.programs + 1] = { id = "needle", root = { block = "act.active", castTime = 0.1,
        charges = { block = "act.charges", max = 1, sources = { { block = "rch.time", seconds = 5 } } },
        ["do"] = { { block = "del.line", range = 13, width = 1.2, speed = 26, onHit = { { block = "dmg.direct", amount = 70 } } } } } }
      local price = cl.price(b)
      local detail = cl.explain(b)
      print(price, detail.total, #detail.programs, cl.validate(b.programs[1]))
      local bad, why, errors = cl.price({ augments = { weapon = 2 }, programs = { { id = "x", root = { block = "del.laser" } } } })
      print(bad, why, #errors)
      print(cl.validate({ id = "x", root = { block = "act.active" } }))
    end`;
  const logs: string[][] = [[], []];
  const hx = await hostFor(x, 0, script, { log: logs[0] });
  const hy = await hostFor(y, 0, script, { log: logs[1] });
  hx.onWindow(buildPlayerView(x.ctx, x.world, 0));
  hy.onWindow(buildPlayerView(y.ctx, y.world, 0));
  assert.equal(hx.haltReason, null, hx.haltReason?.detail);
  assert.deepEqual(logs[0], logs[1]);
  const [price, total, programs, valid] = logs[0][0].split("\t");
  assert.ok(Number(price) > 500, logs[0][0]);
  assert.equal(price, total);
  assert.equal(programs, "1");
  assert.equal(valid, "true");
  assert.match(logs[0][1], /^nil\tinvalidProgram\t1$/);
  assert.match(logs[0][2], /^false\ttable:/);
});

test("protocol v5 attackCharge, attack.extraTargets, and attackArc arrive cleanly in Lua with strict fog filtering", async () => {
  // Two worlds: seat 2 is visible to seat 0; seat 3 is stealthed right beside seat 2 in world y and far away in world x.
  // In world y, seat 2 also holds partial private attackCharge fill (0.65); Lua on seat 0 must observe identical views & events!
  const mk = (stealthedNear: boolean): Scene => {
    const s = fogScene();
    place(s, operative(s, 0), 43, 22);
    place(s, operative(s, 2), 46, 22);
    place(s, operative(s, 3), 72, 22); // starts in fog so casting stealth emits no visible cast event
    const split = {
      id: "sp",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_attack_hit", affects: ["operative", "drone"], effects: [{ block: "del.split", count: 2, spread: 8, share: 0.6, speed: 0, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }] },
      },
    };
    const chain = {
      id: "ch",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 2 }] },
        do: [{ block: "del.target_enemy", range: 12, effects: [{ block: "del.chain", jumps: 2, jumpRange: 8, falloff: 1, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }] }],
      },
    };
    const arc = {
      id: "arc",
      root: {
        block: "act.passive",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 10 }] },
        trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 40, type: "override" }] },
      },
    };
    const cloak = {
      id: "cloak",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 5 }] },
        do: [{ block: "vis.stealth", seconds: 6 }],
      },
    };
    equip(s, 0, [split as never, chain as never]);
    equip(s, 2, [arc as never], {}, false);
    equip(s, 3, [cloak as never]);
    // The Drone stands: a marching one is pushed by the hidden body beside it and pushes the visible Operative in
    // turn, which is body contact and not what this test is about.
    createDrone(s.ctx, s.world, 1, 0, "melee", 47.5, 22).speed = 0;
    s.world.players[2].programs[0].charges = 0;
    s.world.players[2].programs[0].fill = stealthedNear ? 0.65 : 0.0;
    if (stealthedNear) send(s, 3, { type: "cast", program: "cloak" });
    tick(s, 3);
    if (stealthedNear) place(s, operative(s, 3), 47, 22);
    tick(s, 3);
    return s;
  };
  const x = mk(false);
  const y = mk(true);
  const wx = await watch(x, 0);
  const wy = await watch(y, 0);
  const v0x = buildPlayerView(x.ctx, x.world, 0);
  const v0y = buildPlayerView(y.ctx, y.world, 0);
  const foeX = v0x.entities.find((e) => e.seat === 2)!;
  const foeY = v0y.entities.find((e) => e.seat === 2)!;
  assert.equal(foeX.attackCharge, 0);
  assert.equal(foeY.attackCharge, 0);

  // Fire basic attack (split -> attack.extraTargets) and chain (-> attackArc) in both worlds; Lua observes identical dumps!
  send(x, 0, { type: "attack", target: foeX.id });
  send(y, 0, { type: "attack", target: foeY.id });
  let atkLogX = "";
  for (let w = 0; w < 3; w++) {
    tick(x, 3);
    tick(y, 3);
    const ox = observe(wx, 0);
    const oy = observe(wy, 0);
    assert.equal(ox, oy, `Lua received identical view + attack.extraTargets on window ${w}`);
    atkLogX += ox;
  }
  assert.match(atkLogX, /extraTargets=/, "Lua received attack.extraTargets for visible secondary Drone");

  send(x, 0, { type: "cast", program: "ch", target: foeX.id });
  send(y, 0, { type: "cast", program: "ch", target: foeY.id });
  let arcLogX = "";
  for (let w = 0; w < 3; w++) {
    tick(x, 3);
    tick(y, 3);
    const ox = observe(wx, 0);
    const oy = observe(wy, 0);
    assert.equal(ox, oy, `Lua received identical attackArc on window ${w}`);
    arcLogX += ox;
  }
  assert.match(arcLogX, /type=attackArc/, "Lua received protocol v5 attackArc event");
});
