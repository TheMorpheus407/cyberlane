// Dodging, against the rules core itself. For every kind of threat and a sweep of distances, two things are
// measured in staged scenes: whether any walk at all gets the target out (an oracle that tries 64 directions,
// one scene each, with a plain move command at the first window that shows the threat), and whether the
// dodging script gets out. The script has to succeed exactly where the oracle says it is possible.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, PlayerView, ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, submitCommand } from "@cyberlane/sim";
import type { Scene } from "../../sim/test/helpers.ts";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import { equip } from "../../sim/test/programs.ts";
import type { ScriptHost } from "../src/index.ts";
import { createScriptHost } from "../src/index.ts";
import { loadScript } from "../src/node.ts";
import { hostFor, initFor } from "./helpers.ts";

const QUICK = { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] };
const HIT = [{ block: "dmg.direct", amount: 100 }];

function active(id: string, castTime: number, delivery: Record<string, unknown>): ProgramDef {
  return { id, root: { block: "act.active", castTime, charges: QUICK, do: [delivery] } };
}

interface Case {
  name: string;
  program: ProgramDef;
  /** Distances between caster and target that are tried, in metres. */
  distances: number[];
  /** Where the cast is aimed, given the target's position. */
  aim(tx: number, ty: number, d: number): { x?: number; y?: number };
}

function range(from: number, to: number, step: number): number[] {
  const out: number[] = [];
  for (let d = from; d <= to + 1e-9; d += step) out.push(Math.round(d * 100) / 100);
  return out;
}

const AT_TARGET = (tx: number, ty: number): { x: number; y: number } => ({ x: tx, y: ty });

const CASES: Case[] = [
  {
    name: "a fast narrow shot (0.1 s wind-up, 26 m/s, 1.2 m wide)",
    program: active("needle", 0.1, { block: "del.line", range: 13, width: 1.2, speed: 26, onHit: HIT }),
    distances: range(2, 11.5, 0.5),
    aim: AT_TARGET,
  },
  {
    name: "a slow wide shot (0.3 s wind-up, 12 m/s, 3 m wide)",
    program: active("boulder", 0.3, { block: "del.line", range: 13, width: 3, speed: 12, onHit: HIT }),
    distances: range(2, 11.5, 0.5),
    aim: AT_TARGET,
  },
  {
    name: "a shot without wind-up (20 m/s, 2 m wide)",
    program: active("snap", 0, { block: "del.line", range: 13, width: 2, speed: 20, onHit: HIT }),
    distances: range(2, 11.5, 0.5),
    aim: AT_TARGET,
  },
  {
    name: "an announced circle (0.2 to 1 s of delay, radius 2.5 m)",
    // The delay grows with the "distance" of the case: 0.1 s per metre.
    program: active("mortar", 0, { block: "del.circle", range: 12, radius: 2.5, delay: 0, effects: HIT }),
    distances: range(2, 10, 0.5),
    aim: AT_TARGET,
  },
  {
    name: "an area around the caster (0.5 s wind-up, radius 4 m)",
    program: active("burst", 0.5, { block: "del.nova", radius: 4, effects: HIT }),
    distances: range(1, 4.5, 0.25),
    aim: () => ({}),
  },
  {
    name: "a cone (0.4 s wind-up, 8 m, 60 degrees)",
    program: active("fan", 0.4, { block: "del.cone", range: 8, angle: 60, effects: HIT }),
    distances: range(1.5, 8.5, 0.5),
    aim: AT_TARGET,
  },
  {
    name: "a line area (0.35 s wind-up, 10 m long, 2.4 m wide)",
    program: active("beam", 0.35, { block: "del.line_area", range: 10, width: 2.4, effects: HIT }),
    distances: range(2, 10.5, 0.5),
    aim: AT_TARGET,
  },
];

/** The target (seat 0) at (38, 20) in the open lane; the caster (seat 2) `d` metres to its right. */
function stage(c: Case, d: number): Scene {
  const s = scene();
  let program = c.program;
  if (program.id === "mortar") {
    program = JSON.parse(JSON.stringify(program)) as ProgramDef;
    ((program.root as { do: { delay: number }[] }).do[0]).delay = Math.round(d * 10) / 100;
  }
  equip(s, 2, [program]);
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 22);
  place(s, operative(s, 0), 36, 20);
  // The mortar's caster stands at a fixed 8 m; everything else at the distance of the case.
  place(s, operative(s, 2), 36 + (program.id === "mortar" ? 8 : d), 20);
  run(s, 3);
  return s;
}

function threatVisible(view: PlayerView): boolean {
  return (
    view.zones.some((z) => z.team !== view.team) ||
    view.entities.some((e) => e.team !== view.team && ((e.kind === "projectile" && e.subtype === "program") || (e.kind === "operative" && e.casting !== null)))
  );
}

/** Casts, lets `decide` answer every window for the target, and reports whether the target was hit. */
function playOut(c: Case, d: number, decide: (view: PlayerView, s: Scene) => Command[]): boolean {
  const s = stage(c, d);
  const me = operative(s, 0);
  const before = me.hp;
  const aim = c.aim(me.x, me.y, d);
  assert.ok(submitCommand(s.ctx, s.world, 2, { type: "cast", program: c.program.id, ...aim }), "the cast is accepted");
  for (let w = 0; w < 40; w++) {
    for (const cmd of decide(buildPlayerView(s.ctx, s.world, 0), s)) submitCommand(s.ctx, s.world, 0, cmd);
    run(s, 3);
  }
  assert.ok(s.world.players[2].programs[0].charges === 0, "the cast went through");
  return me.hp < before - 50;
}

/** True if some straight walk, started at the first window that shows the threat, avoids the hit. */
function possible(c: Case, d: number): boolean {
  for (let i = 0; i < 64; i++) {
    const a = (i * Math.PI) / 32;
    let sent = false;
    const hit = playOut(c, d, (view) => {
      if (sent || !threatVisible(view)) return [];
      sent = true;
      return [{ type: "move", x: view.self.x + Math.cos(a) * 8, y: view.self.y + Math.sin(a) * 8 }];
    });
    if (!hit) return true;
  }
  return false;
}

const DODGE = loadScript("assist-dodge");

for (const c of CASES) {
  test(`dodge: ${c.name}: the script gets out exactly where a way out exists`, async () => {
    const report: string[] = [];
    let dodged = 0;
    let unavoidable = 0;
    for (const d of c.distances) {
      const oracle = possible(c, d);
      const host: ScriptHost = await createScriptHost({ package: DODGE, init: initFor(stage(c, d), 0) });
      const hit = playOut(c, d, (view) => host.onWindow(view).commands);
      assert.equal(host.haltReason, null, host.haltReason?.detail);
      report.push(`${d} m: ${oracle ? "possible" : "impossible"}, script ${hit ? "hit" : "out"}`);
      if (oracle && !hit) dodged++;
      if (!oracle) unavoidable++;
      assert.equal(!hit, oracle, `${c.name} at ${d} m\n${report.join("\n")}`);
    }
    // The sweep has to cross the boundary, or it shows nothing.
    assert.ok(dodged > 0 && unavoidable > 0, `the sweep covers both sides: ${dodged} dodged, ${unavoidable} unavoidable\n${report.join("\n")}`);
  });
}

test("dodge: a hit that is not worth the walk is taken, and a channel is not given up for a scratch", async () => {
  const weak = active("tickle", 0.3, { block: "del.line", range: 13, width: 1.2, speed: 12, onHit: [{ block: "dmg.direct", amount: 12 }] });
  const strong = active("tickle", 0.3, { block: "del.line", range: 13, width: 1.2, speed: 12, onHit: [{ block: "dmg.direct", amount: 90 }] });
  const stunning = active("tickle", 0.3, { block: "del.line", range: 13, width: 1.2, speed: 12, onHit: [{ block: "dmg.direct", amount: 5 }, { block: "cc.stun", seconds: 1 }] });
  const tried = async (program: ProgramDef, params?: unknown): Promise<{ moved: boolean; hit: boolean }> => {
    const c: Case = { name: "t", program, distances: [], aim: AT_TARGET };
    const host = await createScriptHost({ package: DODGE, params, init: initFor(stage(c, 9), 0) });
    let moved = false;
    const hit = (() => {
      const s = stage(c, 9);
      const me = operative(s, 0);
      const before = me.hp;
      submitCommand(s.ctx, s.world, 2, { type: "cast", program: "tickle", x: me.x, y: me.y });
      for (let w = 0; w < 40; w++) {
        const cmds = host.onWindow(buildPlayerView(s.ctx, s.world, 0)).commands;
        if (cmds.length > 0) moved = true;
        for (const cmd of cmds) submitCommand(s.ctx, s.world, 0, cmd);
        run(s, 3);
      }
      return me.hp < before - 1;
    })();
    return { moved, hit };
  };
  assert.deepEqual(await tried(weak), { moved: false, hit: true }, "12 points: below the default of 20, taken");
  assert.deepEqual(await tried(strong), { moved: true, hit: false }, "90 points: dodged");
  assert.deepEqual(await tried(stunning), { moved: true, hit: false }, "5 points and a one-second stun: dodged");
  assert.deepEqual(await tried(weak, { min_value: 5 }), { moved: true, hit: false }, "the threshold is a parameter");
});

test("dodge library: threats, positions, the hit test and the escape, on a staged shot", async () => {
  const c = CASES[1];
  const s = stage(c, 9);
  const me = operative(s, 0);
  submitCommand(s.ctx, s.world, 2, { type: "cast", program: c.program.id, x: me.x, y: me.y });
  run(s, 6);
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `
    local dodge = require("cyberlane.dodge")
    local cl = require("cyberlane")
    local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end
    local dodger = dodge.new(cl.init)
    function on_window(view)
      local me = view.self
      T("dodge.threats", function()
        local list = dodge.threats(view)
        assert(#list == 1, "one threat, got " .. #list)
        local t = list[1]
        assert(t.kind == "windup" and t.shape == "strip" and t.program == "boulder" and t.def.id == "boulder")
        assert(t.half == 1.5 and math.abs(t.speed - 12 / 30) < 1e-9 and t.left == 13 and t.ux == -1)
      end)
      T("dodge.positions", function()
        local xs, ys = dodge.positions(view, nil)
        assert(xs[0] == me.x and xs[30] == me.x, "standing: no plan, no movement")
        xs, ys = dodge.positions(view, { x = me.x, y = me.y + 3 })
        assert(ys[3] == me.y, "nothing moves before the command window has passed")
        assert(math.abs(ys[4] - (me.y + 5 / 30)) < 1e-9, "then one step per tick")
        assert(math.abs(ys[40] - (me.y + 3)) < 1e-9, "and it stops at the goal")
        xs, ys = dodge.positions(view, { me.x + 1, me.y }, 10)
        assert(#xs == 10 and xs[10] > me.x, "a goal as a pair, a shorter horizon")
      end)
      T("dodge.hit_tick dodge.will_hit", function()
        local t = dodge.threats(view)[1]
        local stay = dodge.will_hit(view, t)
        assert(stay and stay > 10 and stay < 40, "standing still is hit, at tick " .. tostring(stay))
        assert(dodge.will_hit(view, t, { x = me.x, y = me.y + 4 }) == nil, "walking four metres to the side is not")
        assert(dodge.will_hit(view, t, { x = me.x - 4, y = me.y }) ~= nil, "walking away along the shot is")
        local xs, ys = dodge.positions(view, nil)
        assert(dodge.hit_tick(t, xs, ys, me.radius) == stay)
        assert(dodge.hit_tick(t, xs, ys, 0) >= stay, "a smaller body is hit no earlier")
      end)
      T("dodge.escape", function()
        local list = dodge.threats(view)
        local x, y, metres = dodge.escape(view, list)
        assert(x and math.abs(x - me.x) < 1.1 and math.abs(y - me.y) > 1.4, "sideways out of the path")
        assert(metres <= 2.5, "by the short way: " .. metres)
        assert(dodge.will_hit(view, list[1], { x = x, y = y }) == nil)
        local x2, y2 = dodge.escape(view, list, { toward = { x = me.x, y = me.y + 10 } })
        assert(y2 > me.y, "ties go toward the preferred side")
        local x3, y3 = dodge.escape(view, list, { toward = { x = me.x, y = me.y - 10 } })
        assert(y3 < me.y)
        local x4, y4 = dodge.escape(view, list, { blocked = function(px, py) return py > me.y end, toward = { x = me.x, y = me.y + 10 } })
        assert(y4 < me.y, "a refused side is not taken")
        assert(dodge.escape(view, list, { blocked = function() return true end }) == nil)
      end)
      T("dodge.value dodge.worth dodge.MARGIN dodge.HORIZON", function()
        local t = dodge.threats(view)[1]
        local v = dodge.value(view, t)
        assert(math.abs(v - 100 * 100 / 120) < 1e-9, "100 Tech damage against Firewall 20: " .. v)
        assert(dodge.value(view, { kind = "shot" }) == 80, "an unknown Program counts as 80")
        assert(dodge.worth(view, t, v) == true)
        assert(dodge.worth(view, t, 10) == false)
        assert(dodge.worth(view, t, 10, { min_value = 5 }) == true)
        -- A step aside is an attack not made: with attack_cost the hit has to cost more than that many of your
        -- own attacks deal (50 here).
        assert(dodge.worth(view, t, 60, { attack_cost = 1 }) == true, "more than one attack of 50")
        assert(dodge.worth(view, t, 40, { attack_cost = 1 }) == false, "less than one attack: taken")
        assert(dodge.worth(view, t, 40, { attack_cost = 0 }) == true, "off")
        assert(dodge.worth(view, t, 90, { attack_cost = 2 }) == false and dodge.worth(view, t, 110, { attack_cost = 2 }) == true)
        assert(dodge.worth(view, t, 700, { attack_cost = 10 }) == true, "what would kill is dodged whatever a step costs")
        assert(dodge.worth(view, t, 700) == true, "anything that would kill")
        assert(dodge.MARGIN == 0.1 and dodge.HORIZON == 90)
      end)
      T("dodge.new dodger:react dodger:blocks dodger:blocks_stop", function()
        local x, y, threat = dodger:react(view)
        assert(x and threat.program == "boulder")
        assert(dodger.reason == "dodging" and #dodger.threats == 1)
        assert(dodger:blocks(view, me.x - 3, me.y) == true, "a destination inside the path")
        assert(dodger:blocks(view, x, y) == false)
        assert(dodger:blocks_stop(view) == true, "an order to stand here is an order to be hit")
        local calm = dodge.new(cl.init, { worth = function() return false end })
        local nx, why = calm:react(view)
        assert(nx == nil and why == "not worth", "your own rule decides: " .. tostring(why))
        local held = dodge.new(cl.init)
        local copy = cl.copy(view)
        copy.self.rooted = true
        local hx, hwhy = held:react(copy)
        assert(hx == nil and hwhy == "held")
      end)
    end
  `,
    { log },
  );
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log.filter((l) => !l.startsWith("ok ")), []);
  assert.equal(log.length, 6);
});

// ---- only what can touch an Operative is a threat (balance round 2) ----------------------------------------

/** A ground circle that leaves a zone: 30 Tech damage per pulse, six pulses in three seconds, on the given classes. */
function bog(affects: string[], seconds = 3): ProgramDef {
  return active("bog", 0, { block: "del.circle", range: 12, radius: 2.5, delay: 0.3, atPoint: [{ block: "wld.zone", radius: 2.5, seconds, interval: 0.5, affects, effects: [{ block: "dmg.direct", amount: 30 }] }] });
}

/** Casts the Program at the target, lets the dodging script answer, and reports whether it moved and what it lost. */
async function watched(program: ProgramDef, params?: unknown): Promise<{ moved: boolean; lost: number }> {
  const c: Case = { name: "t", program, distances: [], aim: AT_TARGET };
  const host = await createScriptHost({ package: DODGE, params, init: initFor(stage(c, 8), 0) });
  const s = stage(c, 8);
  const me = operative(s, 0);
  const before = me.hp;
  assert.ok(submitCommand(s.ctx, s.world, 2, { type: "cast", program: program.id, x: me.x, y: me.y }), "the cast is accepted");
  let moved = false;
  for (let w = 0; w < 50; w++) {
    const cmds = host.onWindow(buildPlayerView(s.ctx, s.world, 0)).commands;
    if (cmds.length > 0) moved = true;
    for (const cmd of cmds) submitCommand(s.ctx, s.world, 0, cmd);
    run(s, 3);
  }
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  return { moved, lost: Math.round(before - me.hp) };
}

/** How many threats the library lists once the Program's zone lies on the target: as it reads now, and as it read before. */
async function threatsSeen(program: ProgramDef): Promise<{ now: number; legacy: number }> {
  const c: Case = { name: "t", program, distances: [], aim: AT_TARGET };
  const s = stage(c, 8);
  const me = operative(s, 0);
  assert.ok(submitCommand(s.ctx, s.world, 2, { type: "cast", program: program.id, x: me.x, y: me.y }));
  run(s, 15);
  const log: string[] = [];
  const host = await hostFor(s, 0, `local dodge = require("cyberlane.dodge")\nfunction on_window(view) print(#dodge.threats(view) .. " " .. #dodge.threats(view, true)) end`, { log });
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  const [now, legacy] = log[0].split(" ").map(Number);
  return { now, legacy };
}

test("dodge: a zone, a shot and an announced hit that do not touch Operatives are no threat", async () => {
  // The zone on Drones and camps only (a wave clear): nothing to leave, and nothing is lost by staying.
  assert.deepEqual(await watched(bog(["drone", "neutral"])), { moved: false, lost: 0 });
  // The library as it was before it read the classes counted it as a threat (and a script that asked it kept
  // its attack back for as long as it stood in the zone).
  assert.deepEqual(await threatsSeen(bog(["drone", "neutral"])), { now: 0, legacy: 1 });
  assert.deepEqual(await threatsSeen(bog(["operative", "drone", "neutral"])), { now: 1, legacy: 1 });
  // The same zone on Operatives. A target that is told to leave when leaving saves a fifth of what it has does
  // leave, also when the zone lands before it can be out: the first pulse is lost, the other five of 25 are
  // not. Before, a target inside a zone that was there found no way out at all.
  const real = await watched(bog(["operative", "drone", "neutral"]), { zone_share: 0.2 });
  assert.equal(real.moved, true);
  assert.ok(real.lost >= 10 && real.lost <= 50, `left after at most two pulses (some of it has regenerated since): lost ${real.lost}`);
  // By default a zone is left only if it would take all that is left (dodge.ZONE_SHARE; measured in balance
  // round 2: leaving cost the example scripts more than it saved). 150 points of 600 are taken standing.
  const stays = await watched(bog(["operative", "drone", "neutral"]));
  assert.equal(stays.moved, false);
  assert.ok(stays.lost >= 130, `stood through it: lost ${stays.lost}`);
  // The same zone at seven times the damage would kill: that one is left.
  const deadly = active("bog", 0, { block: "del.circle", range: 12, radius: 2.5, delay: 0.3, atPoint: [{ block: "wld.zone", radius: 2.5, seconds: 3, interval: 0.5, effects: [{ block: "dmg.direct", amount: 210 }] }] });
  const lived = await watched(deadly);
  assert.equal(lived.moved, true);
  assert.ok(lived.lost < 600, `out before the last pulse: lost ${lived.lost}`);
  const frozen = await watched(bog(["operative", "drone", "neutral"]), { legacy: true });
  assert.equal(frozen.moved, false, "legacy: finds no way out of a zone it stands in");
  assert.ok(frozen.lost >= 130, `and stands through all six pulses: lost ${frozen.lost}`);
  // A shot that passes through Operatives without touching them.
  const through = active("comb", 0.3, { block: "del.line", range: 13, width: 1.2, speed: 12, affects: ["drone"], hit: { block: "hit.pierce", max: 6, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: 90 }] });
  assert.deepEqual(await watched(through), { moved: false, lost: 0 });
  // An area around the caster on Drones only, announced by its wind-up.
  const sweep = active("sweep", 0.5, { block: "del.nova", radius: 9, affects: ["drone", "neutral"], effects: [{ block: "dmg.direct", amount: 90 }] });
  assert.deepEqual(await watched(sweep), { moved: false, lost: 0 });
  // A delivery that touches Operatives and carries nothing hostile for them (its zone is for Drones).
  const empty = active("mark", 0, { block: "del.circle", range: 12, radius: 2.5, delay: 0.3, effects: [], atPoint: [{ block: "wld.zone", radius: 2.5, seconds: 3, interval: 0.5, affects: ["drone"], effects: [{ block: "dmg.direct", amount: 30 }] }] });
  assert.deepEqual(await watched(empty), { moved: false, lost: 0 });
});

test("dodge: a zone that is there is worth what leaving it saves", async () => {
  const c: Case = { name: "t", program: bog(["operative", "drone", "neutral"]), distances: [], aim: AT_TARGET };
  const s = stage(c, 8);
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `
    local dodge = require("cyberlane.dodge")
    local programs = require("cyberlane.programs")
    local cl = require("cyberlane")
    local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end
    function on_window(view)
      local me = view.self
      local def = cl.player(2).build.programs[1]
      local node = programs.find(def, "wld.zone")
      local pulse = 30 * 100 / 120
      local function zone(left, dx)
        return { kind = "zone", shape = "circle", x = me.x + (dx or 0), y = me.y, radius = 2.5, from = 1, to = left, def = def, seat = 2, program = "bog", node = node }
      end
      T("a fresh zone around you: the pulses after the moment you can be out", function()
        -- Three metres to its edge at a sixth of a metre per tick, one command window first: out at tick 21.
        -- It pulses at ticks 0, 15, 30, 45, 60 and 75: four of the six are saved.
        local v = dodge.value(view, zone(90))
        assert(math.abs(v - 4 * pulse) < 1e-9, "got " .. v)
      end)
      T("dodge.ZONE_SHARE: a zone about to end is worth nothing, and nothing is never worth a step", function()
        assert(dodge.ZONE_SHARE == 1)
        assert(dodge.value(view, zone(20)) == 0)
        assert(dodge.worth(view, zone(20), 0, { min_value = 0 }) == false)
      end)
      T("a zone you stand in is left only if that saves a share of what you have; one you are not in is avoided for less", function()
        local v = dodge.value(view, zone(90))
        assert(dodge.worth(view, zone(90), v) == false, "100 of 600 points: stay, by default")
        assert(dodge.worth(view, zone(90), v, { zone_share = 0.1 }) == true, "a tenth is enough for a script that says so")
        assert(dodge.worth(view, zone(90), 700) == true, "what would kill is always left")
        assert(dodge.worth(view, zone(90, 6), 75) == true, "not walking in costs little: the ordinary threshold")
        assert(dodge.worth(view, zone(90, 6), 10) == false)
      end)
      T("a zone you are not in is worth half the pulses it has left: whoever walks in does not stay for all of it", function()
        assert(math.abs(dodge.value(view, zone(90, 6)) - 3 * pulse) < 1e-9)
        assert(math.abs(dodge.value(view, zone(40, 6)) - 1 * pulse) < 1e-9, "at 50 ticks of age the pulses at 60 and 75 are left: " .. dodge.value(view, zone(40, 6)))
      end)
      T("without the block it comes from, the old reading: half of the Program's pulses", function()
        local t = zone(90)
        t.node = nil
        assert(math.abs(dodge.value(view, t) - 3 * pulse) < 1e-9)
      end)
    end
  `,
    { log },
  );
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log.filter((l) => !l.startsWith("ok ")), []);
  assert.equal(log.length, 5);
});
