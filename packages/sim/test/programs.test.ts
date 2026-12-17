// Programs as a whole: validation, the runtime's guarantees (captured definitions, fixed order, values read at
// resolution, finite repetition) and the lineage of damage.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BLOCKS, checkBuild, commitBuild, compileProgram, hashWorld, lineageOf, resubmitEnvelope, step, submitCommand } from "../src/index.ts";
import type { CommandEnvelope, ProgramDef } from "../src/index.ts";
import { hit, operative, place, run, scene } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, HIT_50, QUICK, active, cast, chains, compiled, damageTo, duel, equip, errorsOf, recharge, runLog, targeted, totalDamage } from "./programs.ts";

const LINE = { block: "del.line", range: 12, width: 1, speed: 30, onHit: [HIT_50] };

// ---- validation -------------------------------------------------------------------------------------------------

test("validate: a well-formed Program compiles, with defaults filled in and a normalised definition that validates again", () => {
  const p = compiled(active("needle", [LINE]));
  assert.equal(p.kind, "active");
  assert.equal(p.maxCharges, 1);
  assert.deepEqual(p.aims.map((a) => a.kind), ["point"]);
  const line = p.nodes.find((n) => n.block === "del.line");
  assert.ok(line);
  assert.deepEqual([line.p.side, line.p.affects], ["enemy", ["operative", "drone", "neutral"]], "defaults");
  assert.deepEqual(line.chain, ["act.active", "del.line"]);
  // The normalised definition is what views publish; buying it back must give the same Program.
  const again = compiled(JSON.parse(JSON.stringify(p.def)));
  assert.equal(again.key, p.key);
  assert.equal(again.keyHash, p.keyHash);
  assert.ok(Object.isFrozen(p.def) && Object.isFrozen(p.def.root), "definitions cannot be changed after they were checked");
});

test("validate: what cannot be executed is rejected, and the reason names the place and the fix", () => {
  const cases: [string, unknown, RegExp][] = [
    ["unknown block", active("x", [{ block: "del.laser", range: 5 }]), /root\.do\[0\]: unknown block "del\.laser"/],
    ["missing parameter", active("x", [{ block: "del.line", width: 1, speed: 30, onHit: [HIT_50] }]), /root\.do\[0\] \(del\.line\): parameter "range" is missing \(a number between 1 and 300 m\)/],
    ["out of its domain", active("x", [{ ...LINE, speed: 500 }]), /"speed" must be a number between 5 and 80 m\/s, got 500/],
    ["wrong type", active("x", [{ ...LINE, width: "wide" }]), /"width" must be a number between 0\.2 and 6 m, got "wide"/],
    ["not a number", active("x", [{ ...LINE, range: null }]), /"range" must be/],
    ["unknown parameter", active("x", [{ ...LINE, colour: "red" }]), /unknown parameter "colour" \(this block has: range, width, speed/],
    ["illegal enum", targeted("x", [{ block: "dmg.direct", amount: 5, type: "fire" }]), /"type" must be one of tech, kinetic, override, got "fire"/],
    ["illegal class", active("x", [{ ...LINE, affects: ["operative", "tree"] }]), /"affects" must be a list with one or more of operative, drone, neutral, structure/],
    ["not whole", active("x", [{ block: "del.cone", range: 5, angle: 45.5, effects: [HIT_50] }]), /"angle" must be a whole number between 10 and 180 degrees/],
    ["block in the wrong place", active("x", [{ block: "rch.time", seconds: 5 }]), /a source block cannot stand here; this place takes delivery or action or effect or condition blocks/],
    ["effect without a unit", active("x", [HIT_50]), /this effect needs a unit to land on; put it inside a delivery/],
    ["no charges", { id: "x", root: { block: "act.active", do: [LINE] } }, /"charges" is missing/],
    ["empty sources", { id: "x", root: { block: "act.active", charges: { block: "act.charges", sources: [] }, do: [LINE] } }, /"sources" must not be empty/],
    ["a list where one block belongs", { id: "x", root: { block: "act.active", charges: [QUICK], do: [LINE] } }, /root\.charges: expected a block/],
    ["root is not an activation", { id: "x", root: LINE }, /a delivery block cannot stand here; this place takes root blocks/],
    ["bad id", { id: "Needle Shot", root: {} }, /id must be 1 to 32 lower-case letters/],
    ["bad proc", { ...active("x", [LINE]), proc: 1.5 }, /proc must be a number between 0 and 1, got 1\.5/],
    ["unknown field", { ...active("x", [LINE]), price: 0 }, /unknown field "price"/],
    ["two units in one cast", active("x", [{ block: "del.target_enemy", range: 5, effects: [HIT_50] }, { block: "del.target_ally", range: 5, effects: [{ block: "def.heal", amount: 5 }] }]), /asks for an enemy \(del\.target_enemy\) and for an ally/],
    ["bad amount", targeted("x", [{ block: "dmg.direct", amount: { flat: 10, luck: 2 } }]), /"amount" must be a number up to 5000, or an object with any of flat, weaponPower/],
    ["not an object", "needle", /a Program must be an object/],
  ];
  for (const [what, def, pattern] of cases) {
    const errors = errorsOf(def);
    assert.ok(errors.length > 0, `${what}: rejected`);
    assert.match(errors.join("\n"), pattern, what);
  }
});

test("validate: every reason is reported at once, not only the first", () => {
  const errors = errorsOf(active("x", [{ block: "del.line", range: 0, width: 99, speed: 30, onHit: [{ block: "dmg.direct", amount: -1 }] }]));
  assert.equal(errors.length, 3, errors.join(" | "));
});

test("validate: repetition is finite and bounded before anything is bought", () => {
  // del.delay repeats a fixed number of times; the count has a domain.
  assert.match(errorsOf(active("x", [{ block: "del.delay", seconds: 1, repeat: 1000, then: [{ block: "del.nova", radius: 2, effects: [HIT_50] }] }])).join("\n"), /"repeat" must be a whole number between 0 and 20/);
  // Nested repetition multiplies; beyond the server's limit the Program is refused with the number and a way out.
  const nova = { block: "del.nova", radius: 2, effects: [HIT_50] };
  let node: unknown = nova;
  for (let i = 0; i < 4; i++) node = { block: "del.delay", seconds: 0.1, repeat: 20, then: [node] };
  const errors = errorsOf(active("x", [node])).join("\n");
  assert.match(errors, /one activation can set off up to \d+ effect resolutions; the server's limit is 20000\. Lower a repeat count/);
  // The same nesting with small counts is fine: there is no arbitrary depth limit.
  node = nova;
  for (let i = 0; i < 4; i++) node = { block: "del.delay", seconds: 0.1, repeat: 2, then: [node] };
  assert.deepEqual(errorsOf(active("x", [node])), []);
  const s = scene();
  const big = { id: "x", root: { block: "act.active", charges: QUICK, do: new Array(200).fill(LINE) } };
  assert.match(compileProgram(big, BLOCKS, s.ctx.rules.programs).errors.join("\n"), /more than 120 blocks/);
});

test("validate: a build is checked as a whole: unique ids, and trigger cycles need a finite chain count", () => {
  const s = scene();
  const settings = s.ctx.rules.programs;
  const daemon = (id: string, proc: number, chain?: number): ReturnType<typeof compiled> =>
    compiled({ id, proc, root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", ...(chain === undefined ? {} : { chain }), effects: [HIT_50] } } });
  assert.match(checkBuild([compiled(active("a", [LINE])), compiled(active("a", [LINE]))], settings).join("\n"), /two Programs share the id "a"/);
  assert.deepEqual(checkBuild([daemon("d", 0)], settings), [], "a Daemon whose hits trigger nothing is not a cycle");
  assert.match(checkBuild([daemon("d", 0.5)], settings).join("\n"), /Program "d": its hits trigger on-hit Daemons \(proc 0\.5\) and it is an on-hit Daemon itself/);
  assert.deepEqual(checkBuild([daemon("d", 0.5, 0)], settings), [], "chain 0 is a finite count");
  // A cycle through two Daemons: each needs its own count.
  const two = checkBuild([daemon("d1", 1), daemon("d2", 1, 1)], settings);
  assert.equal(two.length, 1);
  assert.match(two[0], /Program "d1"/);
  const many: ReturnType<typeof compiled>[] = [];
  for (let i = 0; i < 25; i++) many.push(compiled(active("p" + i, [LINE])));
  assert.match(checkBuild(many, settings).join("\n"), /at most 24 Programs on this server; this one has 25/);
});

// ---- runtime ----------------------------------------------------------------------------------------------------

test("runtime: a cast captures its definition; rebuilding or selling the Program does not change what is under way", () => {
  const s = duel(10);
  const a = operative(s, A);
  const b = operative(s, B);
  const shot = (amount: number): ProgramDef => active("shot", [{ block: "del.line", range: 14, width: 1, speed: 15, onHit: [{ block: "dmg.direct", amount, type: "override" }] }]);
  equip(s, A, [shot(50)]);
  cast(s, A, "shot", { x: 60, y: 17 });
  // The shot is in flight. The owner goes home and rebuilds the Program into a stronger one, then sells it.
  place(s, a, 6, 18);
  equip(s, A, [shot(500)]);
  equip(s, A, []);
  place(s, a, 36, 17);
  assert.equal(totalDamage(runLog(s, 40), b), 50, "the shot does what it was cast to do");
});

test("runtime: repetition counters are fixed when the timer is set and run out exactly, also without their Program", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const waves = active("waves", [{ block: "del.delay", seconds: 0.5, repeat: 4, interval: 0.5, then: [{ block: "del.nova", radius: 8, effects: [{ block: "dmg.direct", amount: 10, type: "override" }] }] }]);
  equip(s, A, [waves]);
  cast(s, A, "waves");
  place(s, a, 6, 18);
  equip(s, A, []);
  place(s, a, 36, 17);
  // The area is centred where the timer was set, not where the owner stands now.
  place(s, a, 20, 20);
  assert.equal(totalDamage(runLog(s, 200), b), 40, "four repetitions, no more, no fewer");
});

test("runtime: effects resolve in a fixed order: seat by seat, and within a Program in the order of the definition", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  // Both shield themselves and hit each other in the same window. Order within one Program: shield first.
  const trade = (id: string): ProgramDef =>
    active(id, [{ block: "def.shield", amount: 30, seconds: 2 }, { block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] }]);
  equip(s, A, [trade("ta")]);
  equip(s, B, [trade("tb")]);
  for (const e of [a, b]) {
    e.baseRegen = 0;
    e.regen = 0;
  }
  // Seat 2 submits first; the commands are still applied in seat order.
  submitCommand(s.ctx, s.world, B, { type: "cast", program: "tb", target: a.alias[1] });
  submitCommand(s.ctx, s.world, A, { type: "cast", program: "ta", target: b.alias[0] });
  const log = runLog(s, 4);
  // Shields are in place before any damage of the tick is applied, whoever cast first.
  assert.deepEqual([a.hp, b.hp], [530, 530]);
  const casts = log.filter((e) => e.type === "cast").map((e) => (e.type === "cast" ? e.seat : -1));
  assert.deepEqual(casts, [A, B]);
});

test("runtime: Programs are deterministic: the same commands give the same hashes, and a replay reproduces them", () => {
  const record: CommandEnvelope[][] = [];
  const play = (replay: CommandEnvelope[][] | null): string[] => {
    const s = duel(7, { waves: true, armedStructures: true });
    const kit = [
      active("shot", [{ block: "del.line", range: 14, width: 1.2, speed: 20, hit: { block: "hit.pierce", max: 3 }, onHit: [HIT_50, { block: "cc.slow", pct: 0.3, seconds: 1 }] }]),
      active("pool", [{ block: "del.circle", range: 10, radius: 2, delay: 0.5, atPoint: [{ block: "wld.zone", radius: 3, seconds: 3, effects: [{ block: "dmg.dot", amount: 20, seconds: 1 }] }] }]),
      { id: "spark", proc: 0.5, root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", chain: 1, effects: [{ block: "dmg.direct", amount: 9 }, { block: "cc.knockback", distance: 1 }] } } },
      active("dash", [{ block: "mob.dash", distance: 5 }, { block: "def.shield", amount: 80, seconds: 2 }]),
    ];
    equip(s, A, kit as never);
    equip(s, B, kit as never);
    const hashes: string[] = [];
    for (let w = 0; w < 500; w++) {
      hashes.push(hashWorld(s.world));
      const envelopes: CommandEnvelope[] = [];
      if (replay) {
        for (const env of replay[w]) resubmitEnvelope(s.ctx, s.world, env);
      } else {
        for (const seat of [A, B]) {
          const me = operative(s, seat);
          const foe = operative(s, seat === A ? B : A);
          const k = (w * 7 + seat * 3) % 23;
          const cmds: unknown[] = [];
          if (k === 0) cmds.push({ type: "cast", program: "shot", x: foe.x, y: foe.y });
          if (k === 5) cmds.push({ type: "cast", program: "pool", x: foe.x, y: foe.y });
          if (k === 9) cmds.push({ type: "attack", target: foe.alias[s.world.players[seat].team] });
          if (k === 14) cmds.push({ type: "cast", program: "dash", x: me.x + (seat === A ? 3 : -3), y: me.y + 1 });
          if (k === 18) cmds.push({ type: "move", x: 36 + ((w * 5) % 12), y: 15 + (w % 9) });
          for (const cmd of cmds) {
            const env = submitCommand(s.ctx, s.world, seat, cmd);
            if (env) envelopes.push(env);
          }
        }
        record.push(JSON.parse(JSON.stringify(envelopes)) as CommandEnvelope[]);
      }
      for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
    }
    hashes.push(hashWorld(s.world));
    return hashes;
  };
  const first = play(null);
  const second = play(record);
  assert.deepEqual(second, first);
  assert.ok(new Set(first).size > 480, "and the state changes from window to window");
});

// ---- lineage ----------------------------------------------------------------------------------------------------

/** A shot that leaves a zone where it hits, which puts damage over time on whoever stands in it. */
const MORTAR = active("mortar", [
  {
    block: "del.line",
    range: 14,
    width: 1,
    speed: 20,
    onHit: [{ block: "wld.zone", radius: 2.5, seconds: 3, interval: 0.5, effects: [{ block: "dmg.dot", amount: 300, seconds: 1, interval: 0.25, type: "override" }] }],
  },
]);

function mortarScene(): Scene {
  const s = duel(8);
  equip(s, A, [MORTAR]);
  const b = operative(s, B);
  b.baseSpeed = 0;
  b.speed = 0;
  return s;
}

test("lineage: damage from a shot that made a zone that set a damage over time names owner, Program and the chain of blocks", () => {
  const s = mortarScene();
  const b = operative(s, B);
  const log = cast(s, A, "mortar", { x: 60, y: 17 }, 40).log;
  const hits = damageTo(log, b);
  assert.ok(hits.length >= 3);
  for (const h of hits) {
    const l = lineageOf(h.instance);
    assert.ok(l);
    assert.deepEqual([l.seat, l.programId, l.kind], [A, "mortar", "program"]);
    assert.deepEqual(l.chain, ["act.active", "del.line", "wld.zone", "dmg.dot"]);
    assert.equal(l.path, "root.do[0].onHit[0].effects[0]");
    assert.equal(h.instance.sourceKind, "dot");
    assert.equal(h.instance.attackerSeat, A);
  }
  assert.equal(new Set(hits.map((h) => lineageOf(h.instance)?.activationId)).size, 1, "all of it goes back to the one cast");
  assert.equal(lineageOf({ ...hits[0].instance, exec: null }), null, "damage without an execution has no lineage");
});

test("lineage: the chain survives its owner's death and its Program's sale, and the kill is still credited", () => {
  const s = mortarScene();
  const a = operative(s, A);
  const b = operative(s, B);
  const p = s.world.players[A];
  cast(s, A, "mortar", { x: 60, y: 17 }, 3);
  // The shot is in the air. Its owner dies, and while dead sells the Program.
  hit(s, a, 9999, operative(s, 3));
  run(s, 1);
  assert.equal(a.alive, false);
  const q = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.ok(q.ok, "a dead Operative may shop");
  assert.equal(p.programs.length, 0);
  b.hp = 200;
  const log = runLog(s, 60);
  assert.deepEqual([...new Set(chains(log, b))], ["act.active > del.line > wld.zone > dmg.dot"]);
  assert.equal(b.alive, false, "the zone's damage over time killed");
  assert.equal(p.kills, 1, "and the dead owner, who no longer has the Program, is credited");
  const kill = log.find((e) => e.type === "kill");
  assert.ok(kill && kill.type === "kill" && kill.killerSeat === A && kill.source === "dot");
});

test("lineage: basic attacks and on-hit Daemons are told apart", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [{ id: "spark", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 5 }] } } }]);
  hit(s, b, 10, a);
  const log = damageTo(runLog(s, 3), b);
  assert.equal(log.length, 1);
  const l = lineageOf(log[0].instance);
  assert.ok(l);
  assert.deepEqual([l.kind, l.chain.join(" > ")], ["daemon", "act.passive > trg.on_attack_hit > dmg.direct"]);
  recharge(s, A);
});
