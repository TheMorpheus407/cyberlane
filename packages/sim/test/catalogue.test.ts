import assert from "node:assert/strict";
import test from "node:test";
import balance from "../../../content/balance.json" with { type: "json" };
import pricing from "../../../content/pricing.json" with { type: "json" };
import {
  BLOCKS,
  DEFAULT_CATALOGUE,
  amountPartsOf,
  commitBuild,
  compileRules,
  createPreview,
  describeAmount,
  quoteBuild,
} from "../src/index.ts";
import type { BalanceData, BuildRequest, PricingData, ProgramDef } from "../src/index.ts";
import { scene } from "./helpers.ts";

const BAL = balance as BalanceData;
const PRC = pricing as PricingData;

function preview() {
  return createPreview(BAL, PRC, 6, 1);
}

function liveMatch(credits = 50_000) {
  const s = scene({ teamSize: 1, windowTicks: 6 });
  s.world.players[0].credits = credits;
  return s;
}

test("all 23 body stats have up/down steps, hit their caps, and refund cleanly", () => {
  const pv = preview();
  const empty: BuildRequest = { augments: {}, programs: [] };
  const stats = pv.statEntries(empty);
  assert.equal(stats.length, 23, "all 23 body Augments are listed");
  for (const s of stats) {
    assert.equal(s.level, 0);
    assert.ok(s.up, `${s.id} has an up step at level 0`);
    assert.equal(s.down, null, `${s.id} has no down step at level 0`);
    assert.ok(s.up.cost > 0, `${s.id} up step costs credits`);
    assert.equal(s.up.refund, 0);
    const after = pv.statEntries(s.up.build).find((e) => e.id === s.id)!;
    assert.equal(after.level, 1);
    assert.ok(after.down, `${s.id} has a down step at level 1`);
    assert.equal(after.down.cost, 0);
    assert.equal(after.down.refund, s.up.cost, `${s.id} sells back for the full cost at sellRefund=1`);
    assert.equal(after.down.price, 0);

    const maxed: BuildRequest = { augments: { [s.id]: s.maxLevel }, programs: [] };
    const atCap = pv.statEntries(maxed).find((e) => e.id === s.id)!;
    // Levels have no cap: only a stat that sits on its limit at the reference level offers no further step.
    const onLimit = s.id === "critChance" || s.id === "chassis";
    assert.equal(atCap.up === null, onLimit, `${s.id} goes on beyond its reference level ${s.maxLevel}`);
    assert.ok(atCap.down, `${s.id} can step down from its reference level`);
  }
});

test("every starter active and every attack passive compiles, prices > 0, levels up/down, and removes cleanly", () => {
  const pv = preview();
  const empty: BuildRequest = { augments: {}, programs: [] };
  const offers = pv.additionSteps(empty);
  assert.equal(offers.length, DEFAULT_CATALOGUE.programs.length);
  const actives = offers.filter((o) => o.entryKind === "active");
  const passives = offers.filter((o) => o.entryKind === "passive");
  assert.ok(actives.length >= 12, `at least 12 active starters (got ${actives.length})`);
  assert.ok(passives.length >= 13, `at least 13 passives (got ${passives.length})`);

  const expectedPassives = [
    "splitfire",
    "chargedarc",
    "blastcore",
    "siphon",
    "sharpshot",
    "cryo",
    "overdrive",
    "breach",
    "reaper",
    "barbedplate",
  ];
  for (const id of expectedPassives) {
    assert.ok(passives.some((o) => o.targetId === id), `passive ${id} is offered`);
  }

  for (const offer of offers) {
    assert.ok(offer.cost > 0, `${offer.id} costs > 0 CR (got ${offer.cost})`);
    assert.equal(offer.refund, 0);
    assert.ok(offer.program, `${offer.id} exposes its ProgramDef`);
    const pc = pv.programCatalogue(offer.build, offer.program.id);
    assert.ok(pc, `${offer.id} produces a ProgramCatalogue once installed`);
    assert.ok(pc.steps.some((s) => s.kind === "param" || s.kind === "scaling"), `${offer.id} has levellable steps`);
    assert.ok(pc.remove, `${offer.id} can be removed`);
    assert.equal(pc.remove.cost, 0);
    assert.equal(pc.remove.refund, offer.cost, `removing ${offer.id} refunds its full price`);
    assert.equal(pc.remove.price, 0);
  }
});

test("scaling readout matches '20 + 50% Weapon power = 45' and updates with Augments", () => {
  const pv = preview();
  const baseStanding = pv.standing({});
  assert.equal(baseStanding.weaponPower, 50);
  const bd = describeAmount({ flat: 20, weaponPower: 0.5 }, baseStanding);
  assert.equal(bd.flat, 20);
  assert.equal(bd.total, 45);
  assert.equal(bd.text, "20 + 50% Weapon power = 45");

  const boosted = pv.describeAmount({ flat: 20, weaponPower: 0.5 }, { weapon: 2 });
  assert.equal(boosted.total, 60);
  assert.equal(boosted.text, "20 + 50% Weapon power = 60");

  // Starter Programs ship with live scaling from the start.
  const contactOffer = pv.findStep({ augments: {}, programs: [] }, "add:contact")!;
  const contactCat = pv.programCatalogue(contactOffer.build, "contact")!;
  assert.equal(contactCat.amounts.length, 1);
  assert.equal(contactCat.amounts[0].breakdown.text, "20 + 30% Weapon power = 35");

  // Stepping weaponPower scaling up by 10% raises it to 40% = 40.
  const scaleUp = contactCat.steps.find((s) => s.field === "amount.weaponPower" && s.direction === "up");
  assert.ok(scaleUp, "contact offers weaponPower scaling step up");
  assert.equal(scaleUp.kind, "scaling");
  assert.equal(scaleUp.before, "30%");
  assert.equal(scaleUp.after, "40%");
  assert.equal(scaleUp.resolvedBefore, "20 + 30% Weapon power = 35");
  assert.equal(scaleUp.resolvedAfter, "20 + 40% Weapon power = 40");
});

test("attack passives expose their defining levellable axes", () => {
  const pv = preview();
  const empty: BuildRequest = { augments: {}, programs: [] };

  const split = pv.findStep(empty, "add:splitfire")!;
  const splitFields = new Set(pv.programCatalogue(split.build, "splitfire")!.steps.map((s) => `${s.block}:${s.field}:${s.direction}`));
  for (const key of [
    "del.split:count:up",
    "del.split:count:down",
    "del.split:spread:up",
    "del.split:spread:down",
    "del.split:share:up",
    "del.split:share:down",
    ":proc:up",
    ":proc:down",
  ]) {
    assert.ok(splitFields.has(key), `splitfire exposes ${key}`);
  }

  const arc = pv.findStep(empty, "add:chargedarc")!;
  const arcFields = new Set(pv.programCatalogue(arc.build, "chargedarc")!.steps.map((s) => `${s.block}:${s.field}:${s.direction}`));
  for (const key of [
    "del.chain:jumps:up",
    "del.chain:jumps:down",
    "del.chain:jumpRange:up",
    "del.chain:jumpRange:down",
    "rch.hit:count:up",
    "rch.distance:metres:up",
    "dmg.direct:amount.flat:up",
    "dmg.direct:amount.weaponPower:up",
    "dmg.direct:amount.compute:up",
  ]) {
    assert.ok(arcFields.has(key), `chargedarc exposes ${key}`);
  }
});

test("block additions and removals respect validity, friendliness, and full refunds", () => {
  const pv = preview();
  const needleBuild = pv.findStep({ augments: {}, programs: [] }, "add:needle")!.build;
  const cat = pv.programCatalogue(needleBuild, "needle")!;

  const addSlow = cat.steps.find((s) => s.kind === "blockAdd" && s.field === "cc.slow");
  assert.ok(addSlow, "Needle can add Slow");
  assert.ok(addSlow.cost > 0);
  const afterSlow = pv.programCatalogue(addSlow.build, "needle")!;
  const remSlow = afterSlow.steps.find((s) => s.kind === "blockRemove" && s.field === "cc.slow");
  assert.ok(remSlow, "Slow can be removed back out of Needle");
  assert.equal(remSlow.refund, addSlow.cost);
  assert.equal(remSlow.price, pv.price(needleBuild));

  // Sole required damage payload cannot be removed on its own, only via programRemove.
  const remSoleDmg = cat.steps.find((s) => s.kind === "blockRemove" && s.field === "dmg.direct");
  assert.equal(remSoleDmg, undefined, "removing sole required payload is not offered");

  // Innate Uplink cannot be inspected or removed as a purchased Program.
  assert.equal(pv.programCatalogue(needleBuild, "uplink"), null);
  assert.equal(pv.findStep(needleBuild, "remove:uplink"), null);

  // Overdrive's self-targeted stk.stack must not offer hostile additions on itself.
  const overdriveBuild = pv.findStep({ augments: {}, programs: [] }, "add:overdrive")!.build;
  const overdriveCat = pv.programCatalogue(overdriveBuild, "overdrive")!;
  const badHostile = overdriveCat.steps.find((s) => s.kind === "blockAdd" && s.path.includes("stk.stack") && s.field === "cc.slow");
  assert.equal(badHostile, undefined);
});

test("shields and heals where they land: on-hit Daemons, Mode switches both ways, shapes in a trigger, conditions, channels", () => {
  const pv = preview();
  const empty: BuildRequest = { augments: {}, programs: [] };
  const sold = (id: string) => pv.findStep(empty, `add:${id}`)!.build;
  const stepOf = (build: BuildRequest, id: string, stepId: string) => pv.programCatalogue(build, id)!.steps.find((s) => s.id === stepId);
  const rootOf = (build: BuildRequest) => build.programs![0].root as Record<string, unknown> & { do?: { block: string }[]; trigger?: { effects: { block: string }[] } };

  // An on-hit Daemon is offered Shield and Heal in its trigger: there they are the owner's.
  for (const block of ["def.shield", "def.heal"]) {
    const add = stepOf(sold("cryo"), "cryo", `prog:cryo:root.trigger:effects:add:${block}`);
    assert.ok(add && add.cost > 0, `Cryo is offered ${block} on hit`);
  }

  // Buffer as an on-hit passive keeps its shield in the trigger; back as a cast, the shield is not handed to an enemy.
  const onHit = stepOf(sold("buffer"), "buffer", "prog:buffer:root:act:trg.on_attack_hit")!;
  assert.deepEqual(rootOf(onHit.build).trigger!.effects.map((e) => e.block), ["def.shield"]);
  const back = stepOf(onHit.build, "buffer", "prog:buffer:root:act:act.active")!;
  assert.deepEqual(rootOf(back.build).do!.map((e) => e.block), ["def.shield"]);
  // A Daemon that slows the unit hit and shields its owner splits the same way as a cast.
  const slowAndShield = stepOf(sold("cryo"), "cryo", "prog:cryo:root.trigger:effects:add:def.shield")!;
  const cast = stepOf(slowAndShield.build, "cryo", "prog:cryo:root:act:act.active")!;
  assert.deepEqual(rootOf(cast.build).do!.map((e) => e.block), ["del.target_enemy", "def.shield"]);

  // Mend's ally heal is the owner's in a trigger; Rescue, which may not pick its owner, gets no on-hit form.
  const mend = stepOf(sold("mend"), "mend", "prog:mend:root:act:trg.on_attack_hit")!;
  assert.deepEqual(rootOf(mend.build).trigger!.effects.map((e) => e.block), ["def.heal"]);
  assert.equal(stepOf(sold("rescue"), "rescue", "prog:rescue:root:act:trg.on_attack_hit"), undefined);

  // Below a trigger, no shape is offered that needs a unit to aim at.
  const aimed = pv.programCatalogue(sold("chargedarc"), "chargedarc")!.steps.filter((s) => s.kind === "shape" && (s.field === "del.target_enemy" || s.field === "del.target_ally"));
  assert.deepEqual(aimed.map((s) => s.id), []);

  // In a condition below an enemy delivery a heal would land on the enemy: not offered there.
  const cond: ProgramDef = {
    id: "needle",
    name: "Needle",
    root: {
      block: "act.active",
      castTime: 0.15,
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 16 }] },
      do: [{ block: "del.line", range: 8, width: 0.6, speed: 24, onHit: [{ block: "cnd.hp", who: "target", below: 0.5, then: [{ block: "dmg.direct", amount: 20 }] }] }],
    },
  };
  const condSteps = pv.programCatalogue({ augments: {}, programs: [cond] }, "needle")!.steps;
  assert.equal(condSteps.find((s) => s.kind === "blockAdd" && s.field === "def.heal" && s.path.includes("cnd.hp")), undefined);
  assert.ok(condSteps.find((s) => s.kind === "blockAdd" && s.field === "def.heal" && s.path === "root"), "the cast itself still takes a heal");

  // A channel takes Life drain and Haste at its start, as a cast takes them in its `do`.
  const channel = stepOf(sold("needle"), "needle", "prog:needle:root:act:act.channel")!;
  const channelSteps = pv.programCatalogue(channel.build, "needle")!.steps;
  for (const block of ["def.lifesteal", "mob.haste"]) assert.ok(channelSteps.find((s) => s.id === `prog:needle:root:onStart:add:${block}`), `a channel is offered ${block}`);
});

test("every registered block's non-inert numeric and amount parameters are offered by the catalogue", () => {
  const pv = preview();
  const rules = compileRules(BAL);

  // Build valid Programs covering all 64 blocks in BLOCKS, including optional/conditional parameters.
  const programs: ProgramDef[] = [
    {
      id: "p_line",
      name: "LineKit",
      root: {
        block: "act.active",
        castTime: 0.2,
        charges: {
          block: "act.charges",
          max: 2,
          sources: [
            { block: "rch.time", seconds: 10 },
            { block: "rch.hit", count: 3, classes: ["enemyOperative"] },
            { block: "rch.last_hit", count: 2 },
            { block: "rch.takedown", count: 1 },
            { block: "rch.damage_taken", amount: 200 },
            { block: "rch.distance", metres: 30 },
            { block: "rch.still", seconds: 4 },
            { block: "rch.cover", seconds: 4 },
          ],
        },
        cost: { block: "res.cost", integrity: 20, bandwidth: 15, energy: 10, credits: 10 },
        recast: {
          block: "act.recast",
          window: 4,
          stages: [
            {
              block: "act.stage",
              do: [{ block: "del.line_area", range: 7, width: 1.5, effects: [{ block: "cc.root", seconds: 0.75 }, { block: "cc.silence", seconds: 1 }] }],
            },
          ],
        },
        do: [
          {
            block: "del.line",
            range: 9,
            width: 0.8,
            speed: 20,
            hit: { block: "hit.pierce", max: 3, falloff: 0.8 },
            onHit: [
              { block: "dmg.direct", amount: { flat: 30, weaponPower: 0.2, perMetre: 2 }, pctOf: "max", pct: 0.04, pctCap: 100 },
              { block: "cc.stun", seconds: 0.5, perMetre: 0.05, maxSeconds: 1.5 },
              { block: "cc.knockback", distance: 2, speed: 12 },
              { block: "vis.reveal", seconds: 3 },
            ],
          },
        ],
      },
    },
    {
      id: "p_ret",
      name: "ReturnKit",
      root: {
        block: "act.active",
        castTime: 0.1,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }, { block: "rch.catch", count: 1 }] },
        do: [
          {
            block: "del.line",
            range: 8,
            width: 0.6,
            speed: 20,
            hit: { block: "hit.return", max: 3, factor: 0.6 },
            onHit: [
              { block: "dmg.dot", amount: { flat: 15, compute: 0.2, perMetre: 1 }, seconds: 3, interval: 0.5, pctOf: "current", pct: 0.02, pctCap: 50 },
              { block: "cc.pull", distance: 2, speed: 12, gap: 1 },
              { block: "cc.airborne", seconds: 0.5 },
            ],
          },
        ],
      },
    },
    {
      id: "p_deliv",
      name: "DelivKit",
      root: {
        block: "act.channel",
        seconds: 2,
        interval: 0.5,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 12 }] },
        onStart: [
          { block: "del.target_enemy", range: 6, speed: 20, effects: [{ block: "st.vulnerable", pct: 0.15, seconds: 3 }, { block: "dmg.execute", threshold: 0.1 }] },
        ],
        onTick: [
          { block: "del.cone", range: 5, angle: 60, effects: [{ block: "cc.slow", pct: 0.25, seconds: 1.5 }] },
          { block: "del.nova", radius: 3, effects: [{ block: "cd.reduce", scope: "self", seconds: 1, fill: 0.1 }] },
        ],
        onComplete: [
          { block: "del.circle", range: 6, radius: 2, delay: 0.5, effects: [{ block: "dmg.direct", amount: 30 }] },
          { block: "del.global", side: "enemy", effects: [{ block: "vis.reveal", seconds: 2 }] },
        ],
      },
    },
    {
      id: "p_ally",
      name: "AllyKit",
      root: {
        block: "act.active",
        castTime: 0.1,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] },
        do: [
          { block: "del.target_ally", range: 6, effects: [{ block: "def.heal", amount: { flat: 30, compute: 0.3 }, seconds: 1 }, { block: "def.shield", amount: { flat: 30, maxIntegrity: 0.05 }, seconds: 2 }] },
          {
            block: "del.line",
            side: "ally",
            range: 8,
            width: 0.8,
            speed: 20,
            onHit: [
              {
                block: "stk.stack",
                key: "ally_mark",
                on: "target",
                op: "add",
                add: 1,
                max: 4,
                seconds: 4,
                onAdd: [
                  { block: "def.heal", amount: { flat: 10, perMetre: 1, perStack: 5 } },
                  { block: "def.shield", amount: { flat: 10, perMetre: 1, perStack: 5 }, seconds: 2 },
                ],
              },
            ],
          },
        ],
      },
    },
    {
      id: "p_mob",
      name: "MobKit",
      root: {
        block: "act.active",
        castTime: 0.1,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 12 }] },
        do: [
          { block: "mob.dash", distance: 3, speed: 16 },
          { block: "mob.blink", distance: 3 },
          { block: "mob.leap", distance: 3, speed: 14 },
          { block: "mob.haste", pct: 0.25, seconds: 2 },
          { block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.15, seconds: 4, sources: ["basicAttack"] }] },
          { block: "del.attack", count: 2, window: 4, onHit: [{ block: "dmg.direct", amount: 25 }] },
          { block: "del.delay", seconds: 0.5, repeat: 2, interval: 0.5, then: [{ block: "wld.zone", radius: 2.5, seconds: 3, interval: 0.5, effects: [{ block: "dmg.direct", amount: 15 }] }] },
        ],
      },
    },
    {
      id: "p_trap",
      name: "TrapKit",
      root: {
        block: "act.active",
        castTime: 0.1,
        charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 12 }] },
        do: [
          {
            block: "wld.trap",
            range: 5,
            radius: 1.5,
            arm: 0.6,
            seconds: 30,
            revealRange: 3,
            maxActive: 3,
            onTrigger: [
              {
                block: "cnd.hp",
                below: 0.5,
                then: [{ block: "dmg.direct", amount: 30 }],
              },
              {
                block: "cnd.hp",
                above: 0.5,
                then: [{ block: "dmg.direct", amount: 20 }],
              },
            ],
          },
        ],
      },
    },
    {
      id: "p_stacks",
      name: "StackKit",
      proc: 0.5,
      root: {
        block: "act.passive",
        trigger: {
          block: "trg.on_attack_hit",
          every: 2,
          chain: 1,
          effects: [
            { block: "del.split", count: 2, spread: 4, share: 0.4, speed: 25, effects: [{ block: "dmg.direct", amount: { weaponPower: 1 } }] },
            { block: "del.chain", jumps: 3, jumpRange: 5, falloff: 0.8, delay: 0.2, effects: [{ block: "dmg.direct", amount: 25 }] },
            {
              block: "stk.stack",
              key: "mark",
              on: "target",
              op: "add",
              add: 1,
              max: 5,
              seconds: 4,
              threshold: 3,
              onAdd: [
                { block: "st.buff", stat: "weaponPower", amount: 10, perStack: 5, seconds: 4 },
                { block: "st.debuff", stat: "plating", amount: 5, perStack: 5, seconds: 4 },
              ],
              onThreshold: [
                { block: "dmg.direct", amount: { flat: 20, perStack: 10 } },
                { block: "dmg.dot", amount: { flat: 10, perStack: 5 }, seconds: 3, interval: 0.5 },
              ],
            },
          ],
        },
      },
    },
    {
      id: "p_periodic",
      name: "PeriodicKit",
      root: {
        block: "act.passive",
        trigger: {
          block: "trg.periodic",
          seconds: 3,
          effects: [
            {
              block: "cnd.time_in_state",
              state: "undamaged",
              seconds: 3,
              then: [{ block: "del.self", effects: [{ block: "def.shield", amount: 25, seconds: 2 }] }],
            },
          ],
        },
      },
    },
    {
      id: "p_thorns_toggle",
      name: "ThornsKit",
      root: {
        block: "act.passive",
        trigger: {
          block: "trg.on_damage_taken",
          sources: ["basicAttack"],
          effects: [
            {
              block: "stk.stack",
              key: "mark",
              on: "target",
              op: "consume",
              max: 5,
              onConsume: [{ block: "dmg.direct", amount: { flat: 10, perStack: 15 } }],
            },
          ],
        },
      },
    },
  ];

  // Also test act.toggle and mob.teleport separately (since maxProgramsPerBuild is 8).
  const extraPrograms: ProgramDef[] = [
    {
      id: "p_toggle",
      name: "ToggleKit",
      root: {
        block: "act.toggle",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 4 }] },
        upkeep: { block: "res.cost", energy: 10 },
        while: [
          { block: "del.self", effects: [{ block: "st.buff", stat: "plating", amount: 15 }] },
          { block: "wld.sensor", count: 2, vision: 10, distance: 4, integrity: 150, speed: 10, orbitSeconds: 6 },
        ],
      },
    },
    {
      id: "p_boost",
      name: "BoostKit",
      root: {
        block: "act.active",
        castTime: 0.1,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] },
        do: [{ block: "st.boost", stat: "recharge", amount: 0.3, seconds: 4 }],
      },
    },
    {
      id: "p_tp",
      name: "TeleportKit",
      root: {
        block: "act.channel",
        seconds: 3,
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 30 }] },
        onComplete: [{ block: "mob.teleport", to: "base" }],
      },
    },
    {
      id: "p_prot",
      name: "ProtKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 30 }] },
        do: [
          { block: "def.spell_shield", charges: 1, seconds: 3 },
          { block: "def.cleanse", scope: "all", immuneSeconds: 1 },
          { block: "def.stasis", seconds: 2 },
          { block: "def.invulnerable", seconds: 1.5 },
          { block: "def.untargetable", seconds: 1 },
          { block: "def.damage_reduction", pct: 0.3, flat: 15, seconds: 3 },
          { block: "def.health_floor", minPct: 0.1, seconds: 3 },
          { block: "def.evasion", seconds: 2.5, hits: 2 },
          { block: "def.projectile_block", range: 3, radius: 2.5, seconds: 2.5, integrity: 300, follow: false },
        ],
      },
    },
    {
      id: "p_ctrl",
      name: "CtrlKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [
          {
            block: "del.target_enemy",
            range: 8,
            effects: [
              { block: "cc.taunt", seconds: 1.5 },
              { block: "cc.fear", seconds: 1.5, slowPct: 0.3 },
              { block: "cc.charm", seconds: 1.5, slowPct: 0.35 },
              { block: "cc.blind", seconds: 2 },
              { block: "cc.disarm", seconds: 2 },
              { block: "cc.sleep", seconds: 2.5 },
              { block: "cc.suppress", seconds: 1 },
              { block: "cc.ground", seconds: 2.5 },
              { block: "cc.tether", to: "caster", seconds: 1.5, breakRange: 6, onHold: [{ block: "cc.root", seconds: 1 }] },
              { block: "cc.polymorph", seconds: 1.5, slowPct: 0.4 },
              { block: "cc.break", seconds: 3 },
            ],
          },
        ],
      },
    },
    {
      id: "p_dmg",
      name: "DmgKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 18 }] },
        do: [
          {
            block: "del.line",
            range: 9,
            width: 0.8,
            speed: 24,
            hit: { block: "hit.bounce", bounces: 2, bounceRange: 5, falloff: 0.85 },
            onHit: [
              { block: "dmg.echo", seconds: 3, pct: 0.25, flat: 25, type: "tech", from: "owner" },
              { block: "st.heal_reduction", pct: 0.4, seconds: 4 },
            ],
          },
          {
            block: "del.line",
            range: 9,
            width: 0.8,
            speed: 24,
            hit: { block: "hit.stick", delay: 2 },
            onEnd: [{ block: "del.nova", radius: 2.5, effects: [{ block: "dmg.direct", amount: 30, type: "tech" }] }],
          },
        ],
      },
    },
    {
      id: "p_cnd",
      name: "CndKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 16 }] },
        do: [
          {
            block: "del.target_enemy",
            range: 9,
            effects: [
              { block: "cnd.target_status", status: "cc", then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.facing", relation: "behind", then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.isolation", radius: 5, then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.line_of_sight", from: "caster", then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.distance", from: "caster", below: 5, then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.distance", from: "caster", above: 6, then: [{ block: "dmg.direct", amount: 25 }] },
              { block: "cnd.terrain", who: "target", near: "wall", radius: 1.5, then: [{ block: "dmg.direct", amount: 25 }] },
            ],
          },
        ],
      },
    },
    {
      id: "p_trg_death",
      name: "DeathKit",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 50 }] }] },
      },
    },
    {
      id: "p_trg_chance",
      name: "ChanceKit",
      root: {
        block: "act.passive",
        trigger: { block: "trg.chance", on: "attack", pct: 0.3, effects: [{ block: "dmg.direct", amount: 30 }] },
      },
    },
    {
      id: "p_trg_kill",
      name: "KillKit",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_kill", on: "takedown", at: "self", effects: [{ block: "def.heal", amount: 50 }] },
      },
    },
    {
      id: "p_trg_cast",
      name: "CastKit",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_cast", every: 1, effects: [{ block: "def.shield", amount: 50, seconds: 3 }] },
      },
    },
    {
      id: "p_trg_phit",
      name: "ProgHitKit",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_program_hit", every: 1, effects: [{ block: "dmg.direct", amount: 25 }] },
      },
    },
    {
      id: "p_trg_low",
      name: "LowHpKit",
      root: {
        block: "act.passive",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 60 }] },
        trigger: { block: "trg.low_health", below: 0.3, effects: [{ block: "def.shield", amount: 120, seconds: 4 }] },
      },
    },
    {
      id: "p_vis",
      name: "VisKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [
          { block: "vis.stealth", seconds: 2 },
          { block: "vis.camouflage", seconds: 8, detectRadius: 6 },
          { block: "vis.true_sight", radius: 10, seconds: 5 },
          { block: "vis.disguise", as: "melee", seconds: 10 },
          { block: "vis.remote_view", range: 12, vision: 10, seconds: 20, integrity: 120, maxActive: 2 },
          { block: "wld.decoy", distance: 8, seconds: 4, integrity: 200 },
        ],
      },
    },
    {
      id: "p_mob",
      name: "MobKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [
          { block: "mob.grapple", range: 10, width: 0.6, speed: 32, pullSpeed: 30, terrain: true },
          { block: "mob.return", seconds: 4, auto: true },
          { block: "mob.terrain_pass", seconds: 3 },
          { block: "mob.portal", range: 12, radius: 1.2, seconds: 8, twoWay: true, bothTeams: false },
        ],
      },
    },
    {
      id: "p_mob_unit",
      name: "MobUnitKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [{ block: "del.target_ally", range: 10, includeSelf: false, effects: [{ block: "mob.swap" }, { block: "mob.carry_ally", speed: 32 }] }],
      },
    },
    {
      id: "p_wld",
      name: "WldKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [
          { block: "wld.turret", range: 6, attackRange: 7, integrity: 260, amount: 25, aps: 1, seconds: 20, maxActive: 2 },
          { block: "wld.pet", integrity: 350, moveSpeed: 5, attackRange: 2, amount: 28, aps: 1, seconds: 20, maxActive: 1 },
          { block: "wld.clone", damageShare: 0.35, damageTakenMul: 2, integrity: 400, seconds: 10 },
          { block: "wld.wall", range: 9, width: 4, seconds: 4, integrity: 200 },
          { block: "wld.enclosure", range: 8, radius: 3.5, seconds: 3.5, integrity: 200 },
          { block: "wld.pickup", range: 6, radius: 1.2, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 50 }] },
          { block: "wld.smoke", range: 8, radius: 3.5, seconds: 4 },
          { block: "ter.brush", range: 8, radius: 2.5, seconds: 25, maxActive: 2 },
        ],
      },
    },
    {
      id: "p_wld_scale",
      name: "WldScaleKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 20 }] },
        do: [
          {
            block: "del.line",
            range: 9,
            width: 0.8,
            speed: 24,
            onHit: [
              {
                block: "stk.stack",
                key: "ws",
                on: "target",
                op: "add",
                add: 1,
                max: 3,
                seconds: 5,
                threshold: 3,
                onThreshold: [
                  { block: "wld.turret", range: 6, attackRange: 7, integrity: 260, amount: 25, aps: 1, seconds: 20, maxActive: 2 },
                  { block: "wld.pet", integrity: 350, moveSpeed: 5, attackRange: 2, amount: 28, aps: 1, seconds: 20, maxActive: 1 },
                ],
              },
            ],
          },
        ],
      },
    },
    {
      id: "p_sig",
      name: "SigKit",
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 60 }] },
        do: [
          { block: "def.revive", seconds: 4, delay: 2, hpPct: 0.5 },
          { block: "def.rewind", seconds: 3, keepHigherHp: true },
          { block: "cc.time_stop", range: 8, radius: 3.5, seconds: 2.5, alliesFrozen: true },
          { block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 20, seconds: 6 },
          { block: "cd.reset", charges: 1 },
          { block: "del.target_enemy", range: 8, effects: [{ block: "cc.banish", seconds: 2 }, { block: "st.steal", stat: "weaponPower", pct: 0.15, flat: 10, seconds: 5 }] },
        ],
      },
    },
  ];

  extraPrograms.push(...DEFAULT_CATALOGUE.programs
    .filter((entry) => ["signalcopy", "targetredirect", "campcommand"].includes(entry.id))
    .map((entry) => entry.def));
  const coveredParams = new Set<string>();
  const coveredBlocks = new Set<string>();

  for (const list of [programs, extraPrograms]) {
    for (const def of list) {
      const compiled = pv.validate(def);
      assert.equal(compiled.ok, true, `${def.id} compiles: ${compiled.errors.join("; ")}`);
      for (const node of compiled.program!.nodes) coveredBlocks.add(node.block);
    }
    const req: BuildRequest = { augments: {}, programs: list };
    const ex = pv.explain(req);
    assert.equal("reason" in ex, false, `fixture build valid: ${"reason" in ex ? ex.reason : ""}`);
    for (const def of list) {
      const pc = pv.programCatalogue(req, def.id);
      assert.ok(pc, `${def.id} produces a catalogue`);
      for (const s of pc.steps) {
        if (s.kind === "param" || s.kind === "scaling") coveredParams.add(`${s.block}.${s.field}`);
      }
    }
  }

  // hit.first is the implicit default of del.line when hit is omitted; add it to coveredBlocks check.
  coveredBlocks.add("hit.first");

  assert.equal(coveredBlocks.size, Object.keys(BLOCKS).length, "test fixture visits all registered blocks");

  for (const [blockId, spec] of Object.entries(BLOCKS)) {
    for (const [paramKey, ps] of Object.entries(spec.params)) {
      if (ps.kind === "number") {
        assert.ok(coveredParams.has(`${blockId}.${paramKey}`), `catalogue offers numeric param ${blockId}.${paramKey}`);
      } else if (ps.kind === "amount") {
        for (const part of Object.keys(amountPartsOf(0))) {
          assert.ok(coveredParams.has(`${blockId}.${paramKey}.${part}`), `catalogue offers amount part ${blockId}.${paramKey}.${part}`);
        }
      }
    }
  }
  assert.equal(rules.programs.maxProgramsPerBuild, 24);
});

test("findStep resolves every step in buildCatalogue and commits with exact quoted cost/refund", () => {
  const pv = preview();
  const { ctx, world } = liveMatch(50_000);
  let cur: BuildRequest = { augments: {}, programs: [] };

  // Buy Needle, buy Split Fire, upgrade Weapon, then verify findStep + live commitBuild for up and down steps.
  for (const stepId of ["add:needle", "add:splitfire", "stat:weapon:up"]) {
    const step = pv.findStep(cur, stepId);
    assert.ok(step, `findStep locates ${stepId}`);
    const q = quoteBuild(ctx, world, 0, step.build);
    assert.equal(q.ok, true);
    assert.equal(q.cost, step.cost);
    assert.equal(q.refund, step.refund);
    const c = commitBuild(ctx, world, 0, step.build, { revision: q.revision, cost: q.cost, refund: q.refund });
    assert.equal(c.ok, true);
    cur = step.build;
  }

  const full = pv.catalogue(cur);
  assert.ok(full.steps.length > 40);
  for (const step of full.steps) {
    const found = pv.findStep(cur, step.id);
    assert.ok(found, `findStep resolves ${step.id}`);
    assert.equal(found.cost, step.cost);
    assert.equal(found.refund, step.refund);
  }

  // Test selling back down to empty via live commitBuild with exact refund.
  const creditsBeforeSell = world.players[0].credits;
  const remSplit = pv.findStep(cur, "remove:splitfire")!;
  assert.ok(remSplit.refund > 0);
  const qSell = quoteBuild(ctx, world, 0, remSplit.build);
  assert.equal(qSell.ok, true);
  assert.equal(qSell.cost, 0);
  assert.equal(qSell.refund, remSplit.refund);
  const cSell = commitBuild(ctx, world, 0, remSplit.build, { revision: qSell.revision, cost: 0, refund: qSell.refund });
  assert.equal(cSell.ok, true);
  assert.equal(world.players[0].credits, creditsBeforeSell + remSplit.refund);
});

test("additionSteps respects maxProgramsPerBuild", () => {
  const pv = preview();
  const limit = compileRules(BAL).programs.maxProgramsPerBuild;
  let cur: BuildRequest = { augments: {}, programs: [] };
  for (let i = 0; i < limit; i++) {
    const step = pv.findStep(cur, "add:needle")!;
    assert.ok(step, `add:needle allowed at count ${i}`);
    cur = step.build;
  }
  assert.equal(cur.programs!.length, limit);
  assert.deepEqual(pv.additionSteps(cur), []);
});

test("reachability: every block in BLOCKS is reachable from the empty build using only catalogue steps", () => {
  const pv = preview();
  const empty: BuildRequest = { augments: {}, programs: [] };
  const reached = new Set<string>();

  const recordBlocks = (def: ProgramDef): void => {
    const compiled = pv.validate(def);
    assert.equal(compiled.ok, true, `${def.id} reached via catalogue must compile`);
    for (const node of compiled.program!.nodes) {
      // Only count hit.first if explicitly present in def JSON (not implicitly defaulted by compiler).
      if (node.block === "hit.first" && !JSON.stringify(def).includes('"hit.first"')) continue;
      reached.add(node.block);
    }
  };

  // BFS over structural catalogue steps (programAdd, blockAdd, shape, activation, hitRule, sourceAdd, conditionWrap).
  const STRUCTURAL = new Set(["blockAdd", "shape", "activation", "hitRule", "sourceAdd", "conditionWrap"]);
  const queue: { build: BuildRequest; progId: string; depth: number }[] = [];
  const seenStates = new Set<string>();

  for (const add of pv.additionSteps(empty)) {
    if (!add.program) continue;
    recordBlocks(add.program);
    const key = pv.validate(add.program).program!.key;
    if (!seenStates.has(key)) {
      seenStates.add(key);
      queue.push({ build: add.build, progId: add.program.id, depth: 1 });
    }
  }

  while (queue.length > 0 && reached.size < Object.keys(BLOCKS).length) {
    const cur = queue.shift()!;
    const cat = pv.programCatalogue(cur.build, cur.progId);
    if (!cat) continue;
    for (const step of cat.steps) {
      if (!STRUCTURAL.has(step.kind)) continue;
      const nextProg = step.build.programs?.find((p) => p.id === cur.progId);
      if (!nextProg) continue;
      recordBlocks(nextProg);
      if (cur.depth < 2) {
        const key = pv.validate(nextProg).program!.key;
        if (!seenStates.has(key)) {
          seenStates.add(key);
          queue.push({ build: step.build, progId: cur.progId, depth: cur.depth + 1 });
        }
      }
    }
  }

  const missing = Object.keys(BLOCKS).filter((id) => !reached.has(id)).sort();
  assert.deepEqual(missing, [], `blocks unreachable from empty build via catalogue: ${missing.join(", ")}`);
});

test("round-trip: walking empty -> deep builds -> empty via catalogue steps restores exact Credits", () => {
  const pv = preview();
  const sequences: { name: string; up: string[]; down: string[] }[] = [
    {
      name: "skillshot + return + catch + recast + airborne + condition + stats",
      up: [
        "add:needle",
        "stat:compute:up",
        "stat:attackRange:up",
        "prog:needle:root.do[0]:hit:hit.return",
        "prog:needle:root.charges:sources:add:rch.catch",
        "prog:needle:root:recast:add:act.recast",
        "prog:needle:root.do[0]:onHit:add:cc.airborne",
        "prog:needle:root.do[0].onHit[0]:wrap:cnd.hp.below",
        "prog:needle:root.do[0].onHit[0].then[0]:amount.compute:up",
      ],
      down: [
        "prog:needle:root.do[0].onHit[0].then[0]:amount.compute:down",
        "prog:needle:root.do[0].onHit[0]:remove",
        "prog:needle:root.do[0].onHit[1]:remove",
        "prog:needle:root.recast:remove",
        "prog:needle:root.charges.sources[1]:remove",
        "prog:needle:root.do[0]:hit:hit.first",
        "remove:needle",
        "stat:attackRange:down",
        "stat:compute:down",
      ],
    },
    {
      name: "shape swap + channel + teleport + sensor toggle + boost",
      up: [
        "add:buffer",
        "prog:buffer:root.do[0]:shape:del.target_ally",
        "prog:buffer:root:act:act.channel",
        "prog:buffer:root:onComplete:add:mob.teleport",
        "add:orbit",
        "prog:orbit:root:act:act.toggle",
        "add:overclock",
        "prog:overclock:root.standing[0]:amount:up",
      ],
      down: [
        "prog:overclock:root.standing[0]:amount:down",
        "remove:overclock",
        "remove:orbit",
        "prog:buffer:root.onComplete[1]:remove",
        "remove:buffer",
      ],
    },
    {
      name: "attack passives + pull + delay + snare",
      up: [
        "add:splitfire",
        "prog:splitfire:root.trigger.effects[0]:count:up",
        "prog:splitfire:root.trigger.effects[0]:spread:up",
        "prog:splitfire:root.trigger.effects[0]:effects:add:cc.pull",
        "add:chargedarc",
        "prog:chargedarc:root.trigger.effects[0]:jumps:up",
        "add:snare",
        "prog:snare:root.do[0]:wrap:del.delay",
      ],
      down: [
        "prog:snare:root.do[0]:remove",
        "remove:snare",
        "prog:chargedarc:root.trigger.effects[0]:jumps:down",
        "remove:chargedarc",
        "prog:splitfire:root.trigger.effects[0].effects[1]:remove",
        "prog:splitfire:root.trigger.effects[0]:spread:down",
        "prog:splitfire:root.trigger.effects[0]:count:down",
        "remove:splitfire",
      ],
    },
  ];

  for (const seq of sequences) {
    const startCredits = 50_000;
    const { ctx, world } = liveMatch(startCredits);
    let cur: BuildRequest = { augments: {}, programs: [] };
    for (const id of [...seq.up, ...seq.down]) {
      const step = pv.findStep(cur, id);
      assert.ok(step, `${seq.name}: step "${id}" exists`);
      const q = quoteBuild(ctx, world, 0, step.build);
      assert.equal(q.ok, true, `${seq.name}: quote ok for "${id}" (${q.reason}: ${q.errors.join("; ")})`);
      assert.equal(q.cost, step.cost, `${seq.name}: quote cost matches preview for "${id}"`);
      assert.equal(q.refund, step.refund, `${seq.name}: quote refund matches preview for "${id}"`);
      const c = commitBuild(ctx, world, 0, step.build, { revision: q.revision, cost: q.cost, refund: q.refund });
      assert.equal(c.ok, true, `${seq.name}: commit ok for "${id}"`);
      cur = step.build;
    }
    assert.equal(world.players[0].price, 0, `${seq.name}: final build price returns to 0`);
    assert.equal(world.players[0].build.programs.length, 0, `${seq.name}: all Programs removed`);
    assert.equal(world.players[0].credits, startCredits, `${seq.name}: Credits return to exact start at sellRefund=1`);
  }
});

test("monotonicity: no free steps up and no zero-refund steps down across the whole catalogue", () => {
  const previews = [
    { label: "human 1v1 (8t)", pv: createPreview(BAL, PRC, 8, 1) },
    { label: "scripted 4v4 (3t)", pv: createPreview(BAL, PRC, 3, 4) },
  ];
  const isLateralSwitch = (id: string, kind: string): boolean =>
    kind === "mode" || id.includes(":set:") || kind === "shape" || kind === "activation" || kind === "hitRule";

  for (const { label, pv } of previews) {
    // 1. All 17 body stats up from empty and back down from level 1.
    const empty: BuildRequest = { augments: {}, programs: [] };
    for (const st of pv.statEntries(empty)) {
      assert.ok(st.up && st.up.cost >= 1, `${label}: stat ${st.id} up costs >= 1 (got ${st.up?.cost})`);
      const down = pv.statEntries(st.up.build).find((e) => e.id === st.id)?.down;
      assert.ok(down && down.refund >= 1, `${label}: stat ${st.id} down refunds >= 1 (got ${down?.refund})`);
    }

    // 2. Every starter active and passive alone: every directional step up costs >= 1, every directional step down refunds >= 1.
    const adds = pv.additionSteps(empty);
    const badUps: string[] = [];
    const badDowns: string[] = [];
    for (const add of adds) {
      if (add.cost < 1) badUps.push(`${add.id} (cost=${add.cost})`);
      const pc = pv.programCatalogue(add.build, add.program!.id);
      assert.ok(pc, `${label}: catalogue exists for ${add.id}`);
      if (pc.remove && pc.remove.refund < 1) badDowns.push(`${pc.remove.id} (refund=${pc.remove.refund})`);
      for (const s of pc.steps) {
        if (isLateralSwitch(s.id, s.kind)) continue;
        if (s.direction === "up" && s.cost < 1) {
          badUps.push(`${s.id} (${s.before}->${s.after}, p=${pc.price}->${s.price})`);
        } else if (s.direction === "down" && s.refund < 1) {
          badDowns.push(`${s.id} (${s.before}->${s.after}, p=${pc.price}->${s.price})`);
        }
      }
    }
    assert.deepEqual(badUps, [], `${label}: zero-cost up steps found`);
    assert.deepEqual(badDowns, [], `${label}: zero-refund down steps found`);

    // 3. Explicit regression check on Needle and Split Fire steps + multi-Program augmented sample builds.
    const sampleBuilds: { name: string; steps: string[] }[] = [
      { name: "mage", steps: ["stat:compute:up", "stat:compute:up", "add:needle", "add:ripple", "add:buffer"] },
      { name: "marksman", steps: ["stat:weapon:up", "stat:fireRate:up", "stat:attackRange:up", "add:splitfire", "add:chargedarc"] },
      { name: "vanguard", steps: ["stat:integrity:up", "stat:plating:up", "stat:chassis:up", "add:snare", "add:spellward", "add:stance"] },
    ];
    for (const sample of sampleBuilds) {
      let cur: BuildRequest = empty;
      for (const sid of sample.steps) {
        const st = pv.findStep(cur, sid);
        assert.ok(st && st.cost >= 1, `${label} ${sample.name}: setup step ${sid} costs >= 1`);
        cur = st.build;
      }
      const cat = pv.catalogue(cur);
      for (const s of cat.steps) {
        if (isLateralSwitch(s.id, s.kind)) continue;
        if (s.direction === "up") {
          assert.ok(s.cost >= 1, `${label} ${sample.name}: up step ${s.id} (${s.before}->${s.after}) costs >= 1 (got ${s.cost})`);
        } else {
          assert.ok(s.refund >= 1, `${label} ${sample.name}: down step ${s.id} (${s.before}->${s.after}) refunds >= 1 (got ${s.refund})`);
        }
      }
    }
  }
});

test("shop metadata: all 23 stats, 66 programs, 82 additions carry core description/counterplay/family, and enum switches emit kind 'mode'", () => {
  const validFamilies = new Set(["damage", "control", "protection", "mobility", "vision", "summons", "signature", "conditions"]);
  const stats = Object.entries(DEFAULT_CATALOGUE.stats);
  assert.equal(stats.length, 23);
  for (const [id, meta] of stats) {
    assert.ok(meta.description && meta.description.length >= 20, `stat ${id} has description`);
    assert.ok(meta.counterplay && meta.counterplay.length >= 15, `stat ${id} has counterplay`);
  }
  assert.ok(DEFAULT_CATALOGUE.stats.chassis.tradeOff && DEFAULT_CATALOGUE.stats.chassis.tradeOff.length >= 15, "chassis has tradeOff");

  assert.equal(DEFAULT_CATALOGUE.programs.length, 66);
  for (const prog of DEFAULT_CATALOGUE.programs) {
    assert.ok(prog.family && validFamilies.has(prog.family), `program ${prog.id} has valid family`);
    assert.ok(prog.description && prog.description.length >= 20, `program ${prog.id} has description`);
    assert.ok(prog.counterplay && prog.counterplay.length >= 15, `program ${prog.id} has counterplay`);
  }

  assert.equal(DEFAULT_CATALOGUE.additions.length, 82);
  for (const add of DEFAULT_CATALOGUE.additions) {
    assert.ok(add.family && validFamilies.has(add.family), `addition ${add.id} has valid family`);
    assert.ok(add.description && add.description.length >= 20, `addition ${add.id} has description`);
    assert.ok(add.counterplay && add.counterplay.length >= 15, `addition ${add.id} has counterplay`);
  }

  // Enum/mode switches emitted by modes.ts carry kind === "mode" consistently.
  const pv = createPreview(BAL, PRC, 3, 4);
  const needleAdd = pv.findStep({ augments: {}, programs: [] }, "add:needle")!;
  assert.ok(needleAdd.entryFamily === "damage" && needleAdd.entryDescription && needleAdd.entryCounterplay);
  const needleCat = pv.programCatalogue(needleAdd.build, needleAdd.program!.id)!;
  const setSteps = needleCat.steps.filter((s) => s.id.includes(":set:"));
  assert.ok(setSteps.length >= 4, "needle exposes damage-type and % Integrity mode switches");
  for (const s of setSteps) {
    assert.equal(s.kind, "mode", `enum switch ${s.id} must have kind === "mode"`);
  }
});
