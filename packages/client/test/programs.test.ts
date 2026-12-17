// Program descriptions, the icon focus and the icon mapping, checked on every example Program, every Program of the
// bot builds, the Uplink and a few constructed Programs that cover the remaining blocks: readable text without
// placeholders, long numbers or block ids; the key figures that apply; tiles that exist on disk; the focus rule on
// small cases with real prices.
import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import type { BalanceData, CompiledProgram, ProgramDef, ProgramPrice } from "@cyberlane/sim";
import { BLOCKS, compileProgram, compileRules, createPreview, DEFAULT_CATALOGUE, DEFAULT_PRICING } from "@cyberlane/sim";
import type { ProgramDescription } from "../src/programs/describe.ts";
import { describeProgram } from "../src/programs/describe.ts";
import type { IconRule } from "../src/programs/focus.ts";
import { FOCUS_CATEGORIES, ICON_SETS, PROGRAM_ICONS, parseTile, programFocus, programIcon } from "../src/programs/focus.ts";

const repo = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const balance = JSON.parse(readFileSync(resolve(repo, "content/balance.json"), "utf8")) as BalanceData;
const rules = compileRules(balance);
const preview = createPreview(balance, DEFAULT_PRICING, 3);
const BLOCK_IDS = Object.keys(BLOCKS);

function time(seconds: number, max = 1): unknown {
  return { block: "act.charges", max, sources: [{ block: "rch.time", seconds }] };
}

/** Constructed Programs for the blocks and parameters that the examples and the bot builds do not use. */
const COVERAGE: ProgramDef[] = [
  {
    id: "cov-strike",
    name: "Coverage Strike",
    root: {
      block: "act.active",
      castTime: 0.5,
      charges: {
        block: "act.charges",
        max: 2,
        sources: [
          { block: "rch.hit", count: 3, classes: ["enemyDrone"], with: "attack" },
          { block: "rch.last_hit", count: 2 },
          { block: "rch.damage_taken", amount: 300 },
          { block: "rch.still", seconds: 4 },
          { block: "rch.cover", seconds: 6 },
        ],
      },
      cost: { block: "res.cost", integrity: 20, bandwidth: 10, energy: 5 },
      recast: { block: "act.recast", window: 3, stages: [{ block: "act.stage", do: [{ block: "mob.leap", distance: 6 }] }] },
      do: [{ block: "del.line_area", range: 10, width: 2, effects: [{ block: "dmg.execute", threshold: 0.2 }, { block: "cc.root", seconds: 1 }] }],
    },
  },
  {
    id: "cov-disc",
    root: {
      block: "act.active",
      charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 6 }, { block: "rch.catch" }] },
      do: [
        {
          block: "del.line",
          range: 10,
          width: 1,
          speed: 20,
          hit: { block: "hit.return", max: 3, factor: 0.5 },
          onHit: [
            { block: "dmg.dot", type: "kinetic", amount: 10, seconds: 3, interval: 1 },
            { block: "st.debuff", stat: "plating", amount: 10, seconds: 3 },
          ],
        },
      ],
    },
  },
  {
    id: "cov-cone",
    name: "Coverage Cone",
    root: {
      block: "act.active",
      charges: time(8),
      do: [
        {
          block: "del.cone",
          range: 6,
          angle: 60,
          effects: [{ block: "cc.airborne", seconds: 0.75 }, { block: "cc.knockback", distance: 4 }, { block: "vis.reveal", seconds: 2 }],
        },
        { block: "del.attack", count: 2, window: 4, onHit: [{ block: "dmg.direct", amount: 30, pctOf: "current", pct: 0.05 }] },
      ],
    },
  },
  {
    id: "cov-ally",
    name: "Coverage Aid",
    root: {
      block: "act.active",
      charges: time(10),
      do: [
        {
          block: "del.target_ally",
          range: 8,
          effects: [
            { block: "def.shield", amount: 50, seconds: 2 },
            { block: "def.heal", amount: 40 },
            { block: "st.buff", stat: "regen", amount: 5, seconds: 5 },
          ],
        },
      ],
    },
  },
  {
    id: "cov-daemon",
    name: "Coverage Daemon",
    root: {
      block: "act.passive",
      standing: [{ block: "st.buff", stat: "weaponPower", amount: 10 }, { block: "del.self", effects: [{ block: "cc.slow", pct: 0.1, seconds: 1 }] }],
      trigger: {
        block: "trg.periodic",
        seconds: 5,
        effects: [
          {
            block: "del.nova",
            radius: 4,
            effects: [
              { block: "cnd.hp", above: 0.5, then: [{ block: "dmg.direct", amount: 20 }], else: [{ block: "cc.slow", pct: 0.2, seconds: 1 }] },
            ],
          },
        ],
      },
    },
  },
  {
    id: "cov-channel",
    name: "Coverage Channel",
    root: {
      block: "act.channel",
      seconds: 3,
      interval: 1,
      charges: time(20),
      onStart: [{ block: "mob.haste", pct: 0.2, seconds: 3 }],
      onTick: [{ block: "del.circle", range: 8, radius: 3, effects: [{ block: "dmg.direct", amount: 15 }] }],
      onComplete: [{ block: "cd.reduce", scope: "others", seconds: 2, fill: 0.25 }],
    },
  },
  {
    id: "cov-toggle",
    name: "Coverage Stance",
    root: {
      block: "act.toggle",
      group: "stance",
      charges: time(2),
      upkeep: { block: "res.cost", energy: 3 },
      while: [{ block: "st.buff", stat: "plating", amount: 15 }],
    },
  },
  {
    id: "cov-echo",
    name: "Coverage Echo",
    root: {
      block: "act.active",
      charges: time(9),
      do: [
        {
          block: "del.delay",
          seconds: 0.5,
          repeat: 3,
          interval: 0.5,
          then: [
            {
              block: "del.nova",
              radius: 3,
              effects: [{ block: "dmg.direct", amount: { weaponPower: 0.4 } }, { block: "cc.slow", pct: 0.2, seconds: 0.5 }],
            },
          ],
        },
        { block: "cnd.time_in_state", state: "still", seconds: 2, else: [{ block: "mob.haste", pct: 0.3, seconds: 2 }] },
      ],
    },
  },
  {
    id: "cov-dart",
    name: "Coverage Dart",
    root: {
      block: "act.active",
      charges: time(7),
      do: [
        {
          block: "del.line",
          range: 16,
          width: 0.6,
          speed: 40,
          affects: ["operative", "structure"],
          hit: { block: "hit.first" },
          onHit: [{ block: "cc.pull", to: "origin", distance: 3 }],
          onEnd: [
            { block: "del.circle", range: 0, radius: 2, effects: [{ block: "dmg.direct", type: "kinetic", amount: { flat: 25, perMetre: 1.5 } }] },
          ],
        },
      ],
    },
  },
  {
    id: "cov-hex",
    root: {
      block: "act.active",
      charges: time(10),
      cost: { block: "res.cost", bandwidth: 20, credits: 15 },
      do: [{ block: "del.target_enemy", range: 7, effects: [{ block: "cc.silence", seconds: 1.5 }, { block: "st.vulnerable", pct: 0.2, seconds: 4 }] }],
    },
  },
  { id: "cov-home", name: "Coverage Home", root: { block: "act.active", castTime: 2, charges: time(60), do: [{ block: "mob.teleport" }] } },
  {
    id: "cov-split",
    name: "Coverage Split",
    proc: 0.25,
    root: {
      block: "act.passive",
      standing: [{ block: "def.lifesteal", pct: 0.1, sources: ["basicAttack"] }],
      trigger: {
        block: "trg.on_attack_hit",
        chain: 0,
        effects: [
          {
            block: "del.split",
            count: 2,
            spread: 4,
            share: 0.4,
            effects: [{ block: "dmg.direct", type: "kinetic", amount: { weaponPower: 1 } }],
          },
        ],
      },
    },
  },
  {
    id: "cov-arc",
    name: "Coverage Arc",
    root: {
      block: "act.passive",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 60 }] },
      trigger: {
        block: "trg.on_attack_hit",
        effects: [
          {
            block: "del.chain",
            jumps: 3,
            jumpRange: 5,
            falloff: 1,
            effects: [{ block: "dmg.direct", type: "tech", amount: { flat: 45, weaponPower: 0.25 } }],
          },
        ],
      },
    },
  },
  {
    id: "cov-thorns",
    name: "Coverage Thorns",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_damage_taken",
        sources: ["basicAttack"],
        effects: [{ block: "dmg.direct", type: "tech", amount: { flat: 12, plating: 0.25 } }],
      },
    },
  },
  {
    id: "cov-controls",
    name: "Coverage Controls",
    root: {
      block: "act.active",
      charges: time(14),
      do: [
        {
          block: "del.target_enemy",
          range: 8,
          effects: [
            { block: "cc.taunt", seconds: 1 },
            { block: "cc.fear", seconds: 1, slowPct: 0.2 },
            { block: "cc.charm", seconds: 1, slowPct: 0.2 },
            { block: "cc.blind", seconds: 2 },
            { block: "cc.disarm", seconds: 2 },
            { block: "cc.sleep", seconds: 2 },
            { block: "cc.suppress", seconds: 1 },
            { block: "cc.ground", seconds: 2 },
            { block: "cc.tether", to: "caster", seconds: 2, breakRange: 7, onHold: [{ block: "cc.root", seconds: 1 }] },
            { block: "cc.polymorph", seconds: 1.5, slowPct: 0.3 },
            { block: "cc.break", seconds: 3 },
          ],
        },
      ],
    },
  },
  {
    id: "cov-protects",
    name: "Coverage Protects",
    root: {
      block: "act.active",
      charges: time(20),
      do: [
        { block: "def.invulnerable", seconds: 1.5 },
        { block: "def.untargetable", seconds: 1 },
        { block: "def.damage_reduction", pct: 0.25, flat: 10, seconds: 4 },
        { block: "def.health_floor", minPct: 0.1, seconds: 3 },
        { block: "def.evasion", seconds: 3, hits: 3 },
        { block: "vis.disguise", as: "melee", seconds: 6 },
        { block: "wld.pickup", range: 6, radius: 1.2, seconds: 8, who: "ally", onPickup: [{ block: "def.heal", amount: 50 }] },
      ],
    },
  },
  {
    id: "cov-conditions",
    name: "Coverage Conditions",
    root: {
      block: "act.active",
      charges: time(10),
      do: [
        {
          block: "del.target_enemy",
          range: 10,
          effects: [
            {
              block: "cnd.target_status",
              status: "slow",
              then: [
                {
                  block: "cnd.facing",
                  relation: "behind",
                  then: [
                    {
                      block: "cnd.isolation",
                      radius: 5,
                      then: [
                        {
                          block: "cnd.line_of_sight",
                          from: "caster",
                          then: [
                            {
                              block: "cnd.distance",
                              from: "caster",
                              below: 10,
                              then: [
                                {
                                  block: "cnd.terrain",
                                  who: "target",
                                  near: "wall",
                                  radius: 2,
                                  then: [{ block: "dmg.direct", amount: 50 }],
                                },
                              ],
                            },
                          ],
                        },
                      ],
                    },
                  ],
                },
              ],
            },
          ],
        },
      ],
    },
  },
  {
    id: "cov-death-trg",
    name: "Coverage Aftermath",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_death",
        effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 60 }] }],
      },
    },
  },
  {
    id: "cov-chance-trg",
    name: "Coverage Rhythm",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.chance",
        on: "attack",
        pct: 0.25,
        effects: [{ block: "dmg.direct", amount: 40 }],
      },
    },
  },
  ...DEFAULT_CATALOGUE.programs.map((entry) => ({ ...entry.def, id: `cov-cat-${entry.id}` })),
];

/** Programs that take their owner home. */
const RECALL = ["uplink", "cov-home"];

function examplePrograms(): ProgramDef[] {
  const dir = resolve(repo, "content/programs/examples");
  const out: ProgramDef[] = [];
  for (const f of readdirSync(dir).filter((x) => x.endsWith(".json")).sort()) {
    out.push(...(JSON.parse(readFileSync(resolve(dir, f), "utf8")) as { programs: ProgramDef[] }).programs);
  }
  return out;
}

function buildPrograms(): ProgramDef[] {
  const out: ProgramDef[] = [UPLINK];
  for (const spec of Object.values(BUILDS)) {
    for (const step of spec.opening) if ("program" in step && !out.some((p) => p.id === step.program.id)) out.push(step.program);
  }
  return out;
}

function compile(def: unknown): CompiledProgram {
  const r = compileProgram(def, BLOCKS, rules.programs);
  if (!r.ok || !r.program) throw new Error(`${(def as ProgramDef).id} does not compile: ${r.errors.join("; ")}`);
  return r.program;
}

function priceOf(def: ProgramDef): ProgramPrice {
  const e = preview.explain({ augments: {}, programs: [def] });
  if ("reason" in e) throw new Error(`${def.id} cannot be priced: ${e.reason} ${e.errors.join("; ")}`);
  return e.programs[0];
}

interface Case {
  def: ProgramDef;
  prog: CompiledProgram;
  price: ProgramPrice;
  desc: ProgramDescription;
}

const CASES: Case[] = examplePrograms()
  .concat(buildPrograms(), COVERAGE)
  .map((def) => {
    const prog = compile(def);
    const price = priceOf(def);
    return { def, prog, price, desc: describeProgram(prog, price) };
  });

function byId(id: string): Case {
  const c = CASES.find((x) => x.def.id === id);
  if (!c) throw new Error(`no Program "${id}" among the cases`);
  return c;
}

function fact(c: Case, label: string): string | undefined {
  return c.desc.facts.find((f) => f.label === label)?.value;
}

function assertReadable(text: string, where: string): void {
  assert.ok(text.trim().length > 0, `${where}: empty text`);
  for (const bad of ["undefined", "NaN", "[object", "null", "Infinity"]) assert.ok(!text.includes(bad), `${where}: "${text}" contains "${bad}"`);
  for (const id of BLOCK_IDS) assert.ok(!text.includes(id), `${where}: "${text}" contains the block id ${id}`);
  assert.ok(!/\d\.\d{3,}/.test(text), `${where}: "${text}" has a number with more than two decimals`);
}

test("programs: every example has a readable description", () => {
  for (const c of CASES) {
    const d = c.desc;
    assertReadable(d.summary, `${c.def.id} summary`);
    assert.ok(d.summary.endsWith("."), `${c.def.id}: the summary is a sentence: ${d.summary}`);
    assert.ok(d.lines.length > 0, `${c.def.id}: no lines`);
    for (const l of d.lines) {
      assertReadable(l.text, `${c.def.id} line`);
      assert.ok(Number.isInteger(l.depth) && l.depth >= 0, `${c.def.id}: depth ${l.depth}`);
    }
    for (const f of d.facts) {
      assertReadable(f.label, `${c.def.id} fact label`);
      assertReadable(f.value, `${c.def.id} fact ${f.label}`);
    }
    assert.equal(d.name, c.prog.name);
    assert.equal(d.kind, c.prog.kind);
    assert.equal(d.aim, c.prog.aims[0].kind);
  }
});

test("programs: the cases use every registered block", () => {
  const used = new Set<string>();
  for (const c of CASES) for (const n of c.prog.nodes) used.add(n.block);
  assert.deepEqual(BLOCK_IDS.filter((id) => !used.has(id)), []);
});

test("programs: key figures name range, damage, charges and recharge where they apply", () => {
  for (const c of CASES) {
    const p = c.prog;
    const aim = p.aims[0];
    const ranged =
      ((aim.kind === "enemy" || aim.kind === "ally") && aim.range > 0) ||
      p.nodes.some((n) => n.atCast && ((typeof n.p.range === "number" && n.p.range > 0) || n.block === "del.global"));
    const damaging = p.nodes.some((n) => n.block.startsWith("dmg."));
    const costly = p.cost.integrity + p.cost.bandwidth + p.cost.energy > 0;
    assert.equal(fact(c, "Range") !== undefined, ranged, `${c.def.id}: Range`);
    assert.equal(fact(c, "Damage") !== undefined, damaging, `${c.def.id}: Damage`);
    assert.equal(c.desc.damageType !== null, damaging, `${c.def.id}: damage type`);
    assert.equal(fact(c, "Charges") !== undefined, p.maxCharges > 1, `${c.def.id}: Charges`);
    assert.equal(fact(c, "Recharge") !== undefined, p.sources.length > 0, `${c.def.id}: Recharge`);
    assert.equal(fact(c, "Cost") !== undefined, costly, `${c.def.id}: Cost`);
    assert.equal(fact(c, "Wind-up") !== undefined, p.castSeconds > 0, `${c.def.id}: Wind-up`);
  }
  const needle = byId("needle");
  assert.equal(fact(needle, "Range"), "13 m");
  assert.equal(fact(needle, "Damage"), "60 Tech (+0.6 x Compute)");
  assert.equal(fact(needle, "Recharge"), "6 s");
  assert.equal(fact(needle, "Cost"), "25 Bandwidth");
  assert.equal(fact(needle, "Wind-up"), "0.1 s");
  assert.equal(fact(byId("floorcharge"), "Charges"), "3");
  assert.equal(fact(byId("rip"), "Recharge"), "9 s or 1 takedown");
  assert.equal(fact(byId("pacer"), "Recharge"), "120 m walked");
  assert.equal(fact(byId("gridsurge"), "Range"), "Global");
  assert.equal(fact(byId("uplink"), "Channel"), "4 s, broken by damage");
  assert.equal(fact(byId("cov-toggle"), "Upkeep"), "3 Energy per second");
  assert.deepEqual(byId("lance").desc.lines, [
    { depth: 0, text: "Skillshot line: 14 m, 1.6 m wide, 22 m/s, pierces up to 6 units (-15% per unit)" },
    { depth: 1, text: "On hit: 60 Tech damage (+0.5 x Compute)" },
    { depth: 1, text: "Slow 30% for 1.5 s" },
  ]);
  assert.equal(byId("lance").desc.summary, "Fires a piercing skillshot that deals Tech damage and slows.");
});

test("programs: recall is set exactly for Programs that take their owner home", () => {
  for (const c of CASES) assert.equal(c.desc.recall, RECALL.indexOf(c.def.id) >= 0, c.def.id);
});

test("programs: every icon tile resolves to an existing file", () => {
  const refs: string[] = [PROGRAM_ICONS.fallback];
  const rulesOf = (list: IconRule[] | undefined): void => {
    for (const r of list ?? []) refs.push(r.tile);
  };
  rulesOf(PROGRAM_ICONS.overrides);
  for (const id of Object.keys(PROGRAM_ICONS.blocks)) {
    refs.push(PROGRAM_ICONS.blocks[id].tile);
    rulesOf(PROGRAM_ICONS.blocks[id].rules);
  }
  const file = (set: string, tile: number): string => resolve(repo, "art/icons/round16/tiles", set, `${tile < 10 ? "0" : ""}${tile}.png`);
  for (const ref of refs) {
    const t = parseTile(ref);
    assert.ok(existsSync(file(t.set, t.tile)), `${ref}: no file`);
  }
  for (const c of CASES) {
    const icon = programIcon(c.prog, c.price);
    assert.ok(existsSync(file(icon.set, icon.tile)), `${c.def.id}: ${icon.set}/${icon.tile} has no file`);
    assert.equal(icon.damageType, c.desc.damageType, `${c.def.id}: tint and description agree`);
  }
  for (const set of ICON_SETS) assert.equal(PROGRAM_ICONS.sets[set].length, 16, `${set}: one motif per tile`);
  for (const t of ["kinetic", "tech", "override"] as const) assert.match(PROGRAM_ICONS.tints[t] ?? "", /^#[0-9a-f]{6}$/i, `tint ${t}`);
  assert.throws(() => parseTile("attack/17"));
  assert.throws(() => parseTile("weapons/01"));
});

test("programs: every block that can be a focus has an icon mapping", () => {
  for (const id of BLOCK_IDS) {
    if (FOCUS_CATEGORIES.indexOf(BLOCKS[id].category) >= 0) assert.ok(PROGRAM_ICONS.blocks[id], `${id} has no entry in content/program-icons.json`);
  }
  const known = (id: string, where: string): void => assert.ok(BLOCKS[id], `${where}: "${id}" is not a registered block`);
  for (const id of Object.keys(PROGRAM_ICONS.blocks)) known(id, "blocks");
  for (const id of PROGRAM_ICONS.transparent) known(id, "transparent");
  const check = (r: IconRule, where: string): void => {
    for (const id of (r.via ?? []).concat(r.within ?? [], r.contains ?? [], r.hit ?? [])) known(id, where);
  };
  for (const r of PROGRAM_ICONS.overrides) check(r, "overrides");
  for (const id of Object.keys(PROGRAM_ICONS.blocks)) for (const r of PROGRAM_ICONS.blocks[id].rules ?? []) check(r, id);
});

test("programs: the focus is the most expensive effect, else the delivery, else the root", () => {
  const focusOf = (def: ProgramDef, priced = true): string => {
    const prog = compile(def);
    return programFocus(prog, priced ? priceOf(def) : undefined).block;
  };
  const bigDamage: ProgramDef = {
    id: "f-damage",
    root: {
      block: "act.active",
      charges: time(6),
      do: [
        {
          block: "del.line",
          range: 12,
          width: 1,
          speed: 25,
          onHit: [{ block: "cc.slow", pct: 0.1, seconds: 0.2 }, { block: "dmg.direct", amount: 200 }],
        },
      ],
    },
  };
  assert.equal(focusOf(bigDamage), "dmg.direct");
  const stun: ProgramDef = {
    id: "f-stun",
    root: {
      block: "act.active",
      charges: time(10),
      do: [{ block: "del.target_enemy", range: 6, effects: [{ block: "dmg.direct", amount: 5 }, { block: "cc.stun", seconds: 1.5 }] }],
    },
  };
  assert.equal(focusOf(stun), "cc.stun");
  assert.equal(focusOf({ id: "f-dash", root: { block: "act.active", charges: time(10), do: [{ block: "mob.dash", distance: 6 }] } }), "mob.dash");
  const markOnly: ProgramDef = {
    id: "f-mark",
    root: {
      block: "act.active",
      charges: time(5),
      do: [{ block: "del.line", range: 10, width: 1, speed: 20, onHit: [{ block: "stk.stack", key: "tag" }] }],
    },
  };
  const markProg = compile(markOnly);
  const markPrice = priceOf(markOnly);
  const priced = (path: string): boolean => markPrice.lines.some((l) => l.path === path && l.credits > 0);
  assert.ok(markProg.nodes.every((n) => (n.spec.category !== "effect" && n.spec.category !== "action") || !priced(n.path)));
  assert.equal(programFocus(markProg, markPrice).block, "del.line");

  // Without a price: the delivery, then the root.
  assert.equal(programFocus(byId("needle").prog).block, "del.line");
  assert.equal(programFocus(byId("quicken").prog).block, "act.active");
  // del.self counts only if there is no other delivery.
  const selfAndNova: ProgramDef = {
    id: "f-self",
    root: {
      block: "act.active",
      charges: time(5),
      do: [
        { block: "del.self", effects: [{ block: "cc.slow", pct: 0.2, seconds: 1 }] },
        { block: "del.nova", radius: 3, effects: [{ block: "stk.stack", key: "tag" }] },
      ],
    },
  };
  assert.equal(focusOf(selfAndNova, false), "del.nova");
  const selfOnly: ProgramDef = {
    id: "f-selfonly",
    root: { block: "act.active", charges: time(5), do: [{ block: "del.self", effects: [{ block: "cc.slow", pct: 0.2, seconds: 1 }] }] },
  };
  assert.equal(focusOf(selfOnly, false), "del.self");

  // Ties go to the first block in tree order.
  const stunProg = compile(stun);
  const dmgPath = stunProg.nodes.find((n) => n.block === "dmg.direct")?.path ?? "";
  const stunPath = stunProg.nodes.find((n) => n.block === "cc.stun")?.path ?? "";
  const tie: ProgramPrice = {
    id: "f-stun",
    name: "f-stun",
    retained: false,
    credits: 200,
    usesPerMinute: 1,
    g: 1,
    lines: [
      { program: "f-stun", path: stunPath, block: "cc.stun", term: "value", credits: 100 },
      { program: "f-stun", path: dmgPath, block: "dmg.direct", term: "value", credits: 60 },
      { program: "f-stun", path: dmgPath, block: "dmg.direct", term: "on Drones and camps", credits: 40 },
    ],
  };
  assert.equal(programFocus(stunProg, tie).block, "dmg.direct");
});

test("programs: icons follow the focus and its delivery", () => {
  const expected: Record<string, string> = {
    needle: "attack/1",
    lance: "attack/2",
    longbore: "attack/2",
    pulse: "control/5",
    lock: "control/2",
    spike: "attack/6",
    implosion: "attack/7",
    mire: "control/1",
    gridsurge: "attack/8",
    stasisdome: "control/12",
    floorcharge: "utility/10",
    snarewire: "utility/10",
    sting: "utility/14",
    third: "utility/14",
    thirdmark: "control/9",
    barbs: "control/9",
    uplink: "utility/13",
    pacer: "utility/2",
    slip: "utility/4",
    bulwark: "control/11",
    patch: "control/16",
    quicken: "utility/15",
    warbanner: "utility/16",
    mendtrack: "control/16",
    speedtrack: "utility/1",
    scoutdart: "utility/5",
    boltfrost: "control/2",
    boltseeker: "attack/6",
    anchorline: "control/4",
    "cov-disc": "attack/15",
    "cov-cone": "control/6",
  };
  for (const id of Object.keys(expected)) {
    const c = byId(id);
    const icon = programIcon(c.prog, c.price);
    assert.equal(`${icon.set}/${icon.tile}`, expected[id], `${id} (focus ${icon.focus.block})`);
  }
  const types: Record<string, string | null> = {
    needle: "tech",
    sendoff: "kinetic",
    third: "override",
    towcable: "override",
    bulwark: null,
    uplink: null,
  };
  for (const id of Object.keys(types)) assert.equal(programIcon(byId(id).prog, byId(id).price).damageType, types[id], id);
});
