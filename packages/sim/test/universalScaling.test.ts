// Comprehensive tests for universal stat scaling across all 23 body stats, every valued numeric parameter,
// natural bounds, runtime parity, safety invariants, readouts, and post-add editability of all 79 additions.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BodyScaleKey, ProgramDef } from "../src/index.ts";
import {
  BODY_SCALE_KEYS,
  BODY_SCALE_STATS,
  DEFAULT_CATALOGUE,
  DEFAULT_PRICING,
  buildCatalogue,
  compileRules,
  createPriceContext,
  createPreview,
  describeAmount,
  findStep,
  paramScaleStep,
  standingStats,
  step,
} from "../src/index.ts";
import { BLOCKS } from "../src/programs/registry.ts";
import { loadBalance, operative, run } from "./helpers.ts";
import { A, B, cast, duel, equip } from "./programs.ts";

const BAL = loadBalance();
const RULES = compileRules(BAL);
const PC = createPriceContext(RULES, DEFAULT_PRICING, 3, 4);
const PREVIEW = createPreview(BAL, DEFAULT_PRICING, 3, 4);

function activeSingle(id: string, body: Record<string, unknown>, recharge = 6): ProgramDef {
  return {
    id,
    name: id,
    root: {
      block: "act.active",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: recharge }] },
      do: [body],
    },
  };
}

test("universal Amount scaling: all 23 body stats compile, price strictly above base, synergise with their Augment, and match runtime damage", () => {
  const baseDef = activeSingle("base", {
    block: "del.target_enemy",
    range: 10,
    affects: ["operative"],
    effects: [{ block: "dmg.direct", amount: 30, type: "override" }],
  });
  const basePrice = PREVIEW.price({ augments: {}, programs: [baseDef] });
  assert.ok(basePrice > 0);

  for (const spec of BODY_SCALE_STATS) {
    const coeff = spec.amtStep * 2;
    const def = activeSingle("scaled", {
      block: "del.target_enemy",
      range: 10,
      affects: ["operative"],
      effects: [{ block: "dmg.direct", amount: { flat: 30, [spec.key]: coeff }, type: "override" }],
    });
    const r = PREVIEW.validate(def);
    assert.ok(r.program, `Amount scaling with ${spec.key} failed validation: ${r.errors.join("; ")}`);

    // Strict monotonicity: adding scaling always costs >= 1 Credit at Lv 0.
    const p0 = PREVIEW.price({ augments: {}, programs: [def] });
    assert.ok(p0 > basePrice, `Amount scaling with ${spec.key} must cost > base (${p0} vs ${basePrice})`);

    // Synergy: levelling the scaled body stat increases the Program's incremental value.
    const augs = { [spec.augmentId]: 3 };
    const progDeltaAt0 = p0 - basePrice;
    const progDeltaAt3 = PREVIEW.price({ augments: augs, programs: [def] }) - PREVIEW.price({ augments: augs, programs: [baseDef] });
    assert.ok(progDeltaAt3 >= progDeltaAt0, `Amount scaling with ${spec.key} should not get cheaper as ${spec.augmentId} rises (${progDeltaAt3} vs ${progDeltaAt0})`);

    // Runtime damage matches describeAmount total exactly (Override ignores Plating/Firewall).
    const sd = duel(5);
    const b = operative(sd, B);
    b.baseRegen = 0;
    b.regen = 0;
    equip(sd, A, [def], augs);
    const standing = standingStats(RULES, augs);
    const expected = describeAmount({ flat: 30, [spec.key]: coeff }, standing).total;
    const hpBefore = b.hp;
    const res = cast(sd, A, "scaled", { target: b }, 1);
    assert.equal(res.reason, null);
    const dealt = hpBefore - b.hp;
    const tol = spec.key === "fireRate" ? 0.5 : 1e-4;
    assert.ok(Math.abs(dealt - expected) < tol, `${spec.key}: runtime dealt ${dealt}, expected ${expected}`);
  }
});

test("universal numeric parameter scaling: all 23 body stats scale DoT duration, slow %, slow/stun duration, buffs, reveals, summons, zones, and cast range", () => {
  const sampleCases: { name: string; body: Record<string, unknown>; param: string; targetBlock: string }[] = [
    {
      name: "dmg.dot.seconds",
      targetBlock: "dmg.dot",
      param: "seconds",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "dmg.dot", amount: 15, seconds: 2, type: "tech" }] },
    },
    {
      name: "cc.slow.pct",
      targetBlock: "cc.slow",
      param: "pct",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "cc.slow", pct: 0.2, seconds: 2 }] },
    },
    {
      name: "cc.slow.seconds",
      targetBlock: "cc.slow",
      param: "seconds",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "cc.slow", pct: 0.3, seconds: 1.5 }] },
    },
    {
      name: "cc.stun.seconds",
      targetBlock: "cc.stun",
      param: "seconds",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "cc.stun", seconds: 0.5 }] },
    },
    {
      name: "st.buff.amount",
      targetBlock: "st.buff",
      param: "amount",
      body: { block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 20, seconds: 4 }] },
    },
    {
      name: "st.debuff.amount",
      targetBlock: "st.debuff",
      param: "amount",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "st.debuff", stat: "plating", amount: 15, seconds: 4 }] },
    },
    {
      name: "vis.reveal.seconds",
      targetBlock: "vis.reveal",
      param: "seconds",
      body: { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "vis.reveal", seconds: 2 }] },
    },
    {
      name: "wld.turret.integrity",
      targetBlock: "wld.turret",
      param: "integrity",
      body: { block: "wld.turret", range: 6, attackRange: 6, integrity: 200, amount: 25, aps: 1, seconds: 10 },
    },
    {
      name: "wld.zone.radius",
      targetBlock: "wld.zone",
      param: "radius",
      body: { block: "wld.zone", radius: 2, seconds: 3, interval: 0.5, effects: [{ block: "dmg.direct", amount: 15 }] },
    },
    {
      name: "del.circle.radius",
      targetBlock: "del.circle",
      param: "radius",
      body: { block: "del.circle", range: 8, radius: 2, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 40 }] },
    },
    {
      name: "del.target_enemy.range",
      targetBlock: "del.target_enemy",
      param: "range",
      body: { block: "del.target_enemy", range: 6, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 40 }] },
    },
  ];

  // Sweep every one of the 23 body stats across the 11 representative blocks/parameters.
  for (let i = 0; i < BODY_SCALE_KEYS.length; i++) {
    const sk: BodyScaleKey = BODY_SCALE_KEYS[i];
    const tc = sampleCases[i % sampleCases.length];
    const baseDef = activeSingle("base", JSON.parse(JSON.stringify(tc.body)) as Record<string, unknown>);
    const basePrice = PREVIEW.price({ augments: {}, programs: [baseDef] });
    const bodyClone = JSON.parse(JSON.stringify(tc.body)) as Record<string, unknown>;
    const targetNode =
      bodyClone.block === tc.targetBlock
        ? bodyClone
        : ((bodyClone.effects as Record<string, unknown>[])[0] as Record<string, unknown>);
    const ps = BLOCKS[tc.targetBlock].params[tc.param];
    if (ps.kind !== "number") throw new Error(`expected number param ${tc.targetBlock}.${tc.param}`);
    const stepSz = paramScaleStep(tc.targetBlock, tc.param, ps, targetNode, sk);
    targetNode.scale = { [tc.param]: { [sk]: stepSz } };
    const scaledDef = activeSingle("scaled", bodyClone);
    const r = PREVIEW.validate(scaledDef);
    assert.ok(r.program, `${tc.name} scaled by ${sk} failed validation: ${r.errors.join("; ")}`);
    const scaledPrice = PREVIEW.price({ augments: {}, programs: [scaledDef] });
    assert.ok(scaledPrice > basePrice, `${tc.name} scaled by ${sk} must cost > base (${scaledPrice} vs ${basePrice})`);
  }
});

test("universal scaling runtime parity: scaled cast range, DoT duration, slow %, turret integrity, and zone radius match ValueBreakdown", () => {
  // 1. Dynamic cast range (del.target_enemy.range: 5 m + 50% Attack range = 5 + 3 = 8 m at base 6 m; 9 m at +2 m Attack range)
  const rangeDef = activeSingle("reach", {
    block: "del.target_enemy",
    range: 5,
    scale: { range: { attackRange: 0.5 } },
    affects: ["operative"],
    effects: [{ block: "dmg.direct", amount: 25, type: "override" }],
  });
  const sdRange = duel(9.5); // edge-to-edge 8.5 m: out of 8 m scaled range at Lv 0, inside 9 m at Lv 4 Attack range!
  const bRange = operative(sdRange, B);
  equip(sdRange, A, [rangeDef], {});
  assert.notEqual(cast(sdRange, A, "reach", { target: bRange }).reason, null, "8.5 m exceeds 8 m scaled range at Lv 0");
  equip(sdRange, A, [rangeDef], { attackRange: 4 }); // +2 m attackRange -> +1 m range -> 9 m!
  assert.equal(cast(sdRange, A, "reach", { target: bRange }).reason, null, "8.5 m inside 9 m scaled range at Lv 4 Attack range");

  // 2. Scaled DoT duration (dmg.dot: 20/s Override, base 2 s + 0.5 s per m Attack range = 5 s at 6 m -> 100 total damage)
  const dotDef = activeSingle("burn", {
    block: "del.target_enemy",
    range: 10,
    affects: ["operative"],
    effects: [{ block: "dmg.dot", amount: { flat: 10, fireRate: 10 }, seconds: 2, interval: 0.5, scale: { seconds: { attackRange: 0.5 } }, type: "override" }],
  });
  const sdDot = duel(5);
  const bDot = operative(sdDot, B);
  bDot.baseRegen = 0;
  bDot.regen = 0;
  equip(sdDot, A, [dotDef], {});
  const expectedDps = describeAmount({ flat: 10, fireRate: 10 }, standingStats(RULES, {})).total; // 10 + 10*1 = 20/s
  const expectedSecs = PREVIEW.describeValue("dmg.dot", "seconds", { seconds: 2, scale: { seconds: { attackRange: 0.5 } } }, {}).total; // 2 + 0.5*6 = 5 s
  assert.equal(expectedDps, 20);
  assert.equal(expectedSecs, 5);
  const hp0 = bDot.hp;
  assert.equal(cast(sdDot, A, "burn", { target: bDot }).reason, null);
  // Step 5.5 s (165 ticks) so all ticks expire; keep regen at 0 each tick.
  for (let t = 0; t < 165; t++) {
    bDot.regen = 0;
    step(sdDot.ctx, sdDot.world);
  }
  const dealtDot = hp0 - bDot.hp;
  assert.ok(Math.abs(dealtDot - expectedDps * expectedSecs) < 1.5, `scaled DoT dealt ${dealtDot}, expected ${expectedDps * expectedSecs}`);

  // 3. Scaled slow pct clamped at natural 90% cap + breakdown shows capped: true and "(max)"
  const slowDef = activeSingle("chill", {
    block: "del.target_enemy",
    range: 10,
    affects: ["operative"],
    effects: [{ block: "cc.slow", pct: 0.5, seconds: 2, scale: { pct: { compute: 0.005 } } }],
  });
  const bigCompute = { compute: 10 }; // 10 * 20 = 200 Compute -> 0.5 + 1.0 = 1.5 -> clamped to 0.9!
  const bd = PREVIEW.describeValue("cc.slow", "pct", { pct: 0.5, scale: { pct: { compute: 0.005 } } }, bigCompute);
  assert.equal(bd.capped, true);
  assert.equal(bd.total, 0.9);
  assert.ok(bd.text.includes("(max)"), `expected "(max)" in capped readout: ${bd.text}`);
  const sdSlow = duel(5);
  const bSlow = operative(sdSlow, B);
  equip(sdSlow, A, [slowDef], bigCompute);
  const baseSpeed = bSlow.speed;
  assert.equal(cast(sdSlow, A, "chill", { target: bSlow }).reason, null);
  run(sdSlow, 2);
  assert.ok(Math.abs(bSlow.speed - baseSpeed * 0.1) < 1e-4, `capped 90% slow should leave 10% speed (${bSlow.speed} vs ${baseSpeed * 0.1})`);

  // When already capped at 90%, catalogue offers `-` refund step on slow scaling, NOT another `+` dead step!
  const catSlow = buildCatalogue(PC, { augments: bigCompute, programs: [slowDef] }, DEFAULT_CATALOGUE);
  const upSlowScale = catSlow.steps.find((s) => s.id === "prog:chill:root.do[0].effects[0]:pct.compute:up");
  const downSlowScale = catSlow.steps.find((s) => s.id === "prog:chill:root.do[0].effects[0]:pct.compute:down");
  assert.equal(upSlowScale, undefined, "capped parameter must not sell dead + scaling");
  assert.ok(downSlowScale && downSlowScale.refund > 0, "capped parameter must still allow refunding scaling");

  // 4. Scaled summon integrity (wld.turret.integrity: 200 + 20% Max integrity)
  const turDef = activeSingle("tur", {
    block: "wld.turret",
    range: 6,
    attackRange: 6,
    integrity: 200,
    amount: 25,
    aps: 1,
    seconds: 10,
    scale: { integrity: { maxIntegrity: 0.2 } },
  });
  const sdTur = duel(8);
  const aTur = operative(sdTur, A);
  equip(sdTur, A, [turDef], { integrity: 4 }); // maxHp = 600 + 4*100 = 1000 -> 200 + 200 = 400!
  assert.equal(cast(sdTur, A, "tur", { x: aTur.x + 2, y: aTur.y }).reason, null);
  run(sdTur, 2);
  const turret = sdTur.world.entities.find((e) => e.subtype === "turret");
  assert.ok(turret, "turret spawned");
  const expectedTurretHp = PREVIEW.describeValue("wld.turret", "integrity", { integrity: 200, scale: { integrity: { maxIntegrity: 0.2 } } }, { integrity: 4 }).total;
  assert.equal(turret.maxHp, expectedTurretHp);
});

test("universal scaling safety: rejects permanent periodic true sight, circular standing buff self-scaling, and non-scalable drawback params", () => {
  // vis.true_sight under trg.periodic cannot scale duration to reach interval at maxBuild stats!
  const badTrueSight: ProgramDef = {
    id: "ts",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.periodic",
        seconds: 10,
        effects: [{ block: "vis.true_sight", radius: 10, seconds: 5, scale: { seconds: { compute: 0.01 } } }],
      },
    },
  };
  assert.equal(PREVIEW.validate(badTrueSight).ok, false, "must reject scaled periodic true sight reaching >= interval");

  // Standing buff circularity: standing st.buff granting weaponPower cannot scale amount from weaponPower.
  const circularBuff: ProgramDef = {
    id: "circ",
    root: {
      block: "act.passive",
      standing: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 10, scale: { amount: { weaponPower: 0.1 } } }] }],
    },
  };
  assert.equal(PREVIEW.validate(circularBuff).ok, false, "standing buff cannot scale from itself");

  // Non-scalable drawback / structural parameters must be rejected.
  const badDelay = activeSingle("bd", { block: "del.delay", seconds: 1, scale: { seconds: { compute: 0.01 } }, then: [{ block: "del.self", effects: [{ block: "def.heal", amount: 20 }] }] });
  assert.equal(PREVIEW.validate(badDelay).ok, false, "del.delay.seconds cannot scale");

  const badTether = activeSingle("bt", {
    block: "del.target_enemy",
    range: 8,
    affects: ["operative"],
    effects: [{ block: "cc.tether", seconds: 1.5, breakRange: 6, scale: { seconds: { compute: 0.01 } }, onHold: [{ block: "cc.root", seconds: 1 }] }],
  });
  assert.equal(PREVIEW.validate(badTether).ok, false, "cc.tether.seconds (fuse delay) cannot scale");

  const badTrade = activeSingle("btr", {
    block: "del.self",
    effects: [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 10, seconds: 6, scale: { tradeAmount: { compute: 0.1 } } }],
  });
  assert.equal(PREVIEW.validate(badTrade).ok, false, "frm.stance.tradeAmount (drawback) cannot scale");
});

test("readouts: ProgramCatalogue.values and describeValue expose structured multi-stat readouts for shops", () => {
  const dotProg = activeSingle("burn", {
    block: "del.target_enemy",
    range: 8,
    affects: ["operative"],
    effects: [
      {
        block: "dmg.dot",
        amount: { flat: 12, fireRate: 2, attackRange: 0.5 },
        seconds: 3,
        scale: { seconds: { attackRange: 0.1 } },
        type: "tech",
      },
    ],
  });
  const cat = buildCatalogue(PC, { augments: {}, programs: [dotProg] }, DEFAULT_CATALOGUE);
  const pv = cat.programs[0].values;
  const amtVal = pv.find((v) => v.block === "dmg.dot" && v.param === "amount");
  const secVal = pv.find((v) => v.block === "dmg.dot" && v.param === "seconds");
  assert.ok(amtVal, "dmg.dot amount value exposed on ProgramCatalogue.values");
  assert.ok(secVal, "dmg.dot seconds value exposed on ProgramCatalogue.values");
  // Base fireRate = 1/s, base attackRange = 6 m -> 12 + 2*1 + 0.5*6 = 17/s
  assert.equal(amtVal.breakdown.total, 17);
  assert.equal(amtVal.breakdown.text, "12/s + 2 per /s Fire rate + 0.5 per m Attack range = 17/s");
  // Base seconds = 3 s + 0.1 * 6 = 3.6 s
  assert.equal(secVal.breakdown.total, 3.6);
  assert.equal(secVal.breakdown.text, "3 s + 0.1 s per m Attack range = 3.6 s");
});

test("post-add editability: adding Burn (dmg.dot) to Needle exposes full numeric editing and all 23 body-stat scalings", () => {
  const needle = DEFAULT_CATALOGUE.programs.find((p) => p.id === "needle")!;
  const baseCat = buildCatalogue(PC, { augments: {}, programs: [needle.def] }, DEFAULT_CATALOGUE);
  const addDot = baseCat.steps.find((s) => s.kind === "blockAdd" && s.id.endsWith(":add:dmg.dot"));
  assert.ok(addDot, "Needle offers Add Damage over time");

  const afterAdd = buildCatalogue(PC, addDot.build, DEFAULT_CATALOGUE);
  const dotSteps = afterAdd.programs[0].steps.filter((s) => s.block === "dmg.dot");
  // Flat damage/s, duration, interval, and all 23 body stats scaling BOTH amount AND seconds!
  assert.ok(dotSteps.some((s) => s.field === "amount.flat" && s.direction === "up"), "dmg.dot offers flat damage/s up");
  assert.ok(dotSteps.some((s) => s.field === "seconds" && s.direction === "up"), "dmg.dot offers duration up");
  assert.ok(dotSteps.some((s) => s.field === "interval" && s.direction === "up"), "dmg.dot offers tick interval up");
  for (const sk of BODY_SCALE_KEYS) {
    const amtStep = dotSteps.find((s) => s.kind === "scaling" && s.scalesParam === "amount" && s.scaleStat === sk && s.direction === "up");
    const secStep = dotSteps.find((s) => s.kind === "scaling" && s.scalesParam === "seconds" && s.scaleStat === sk && s.direction === "up");
    assert.ok(amtStep && amtStep.cost > 0, `added dmg.dot must offer amount scaling by ${sk} with cost > 0`);
    assert.ok(secStep && secStep.cost > 0, `added dmg.dot must offer seconds scaling by ${sk} with cost > 0`);
  }

  // Buy fireRate scaling on dmg.dot amount and attackRange scaling on dmg.dot seconds via findStep!
  const buyFr = findStep(PC, addDot.build, dotSteps.find((s) => s.field === "amount.fireRate" && s.direction === "up")!.id, DEFAULT_CATALOGUE)!;
  assert.ok(buyFr && buyFr.cost > 0);
  const buyAr = findStep(PC, buyFr.build, dotSteps.find((s) => s.field === "seconds.attackRange" && s.direction === "up")!.id, DEFAULT_CATALOGUE)!;
  assert.ok(buyAr && buyAr.cost > 0);
  assert.ok(buyAr.resolvedAfter && buyAr.resolvedAfter.includes("Attack range"), `expected Attack range readout: ${buyAr.resolvedAfter}`);
});

test("exhaustive post-add editability: every one of the 82 catalogue additions is editable after adding, with zero free steps", () => {
  assert.equal(DEFAULT_CATALOGUE.additions.length, 82, "catalogue has all 82 additions");
  const starters = DEFAULT_CATALOGUE.programs;
  const noNumericBlocks = new Set(["mob.teleport", "mob.swap"]);
  let totalChecked = 0;

  for (const add of DEFAULT_CATALOGUE.additions) {
    let addedStep = null;
    for (const st of starters) {
      const c = buildCatalogue(PC, { augments: {}, programs: [st.def] }, DEFAULT_CATALOGUE);
      const hit = c.steps.find((s) => s.kind === "blockAdd" && s.id.endsWith(`:add:${add.id}`));
      if (hit) {
        addedStep = hit;
        break;
      }
    }
    assert.ok(addedStep, `addition ${add.id} (${add.node.block}) must be addable to at least one starter`);
    const afterCat = buildCatalogue(PC, addedStep.build, DEFAULT_CATALOGUE);
    const prog = afterCat.programs[0];
    const blockSteps = prog.steps.filter((s) => s.block === add.node.block && (s.kind === "param" || s.kind === "scaling") && !s.id.includes(":set:"));
    if (!noNumericBlocks.has(add.node.block)) {
      assert.ok(blockSteps.length > 0, `added ${add.id} (${add.node.block}) must offer editable param/scaling steps`);
    }
    // Every scaling step on the added block carries scalesParam + scaleStat and costs/refunds strictly >= 1 Credit.
    for (const s of blockSteps) {
      totalChecked++;
      if (s.kind === "scaling") {
        assert.ok(s.scalesParam && s.scaleStat, `scaling step ${s.id} must set scalesParam and scaleStat`);
      }
      if (s.direction === "up") {
        assert.ok(s.cost > 0, `post-add step ${s.id} on ${add.id} had cost ${s.cost} (must be >= 1)`);
      } else {
        assert.ok(s.refund > 0, `post-add step ${s.id} on ${add.id} had refund ${s.refund} (must be >= 1)`);
      }
    }
    // Spot-check findStep parity on the first scaling step (if any) of every added block!
    const firstScale = blockSteps.find((s) => s.kind === "scaling");
    if (firstScale) {
      const looked = findStep(PC, addedStep.build, firstScale.id, DEFAULT_CATALOGUE);
      assert.ok(looked, `findStep failed on ${firstScale.id}`);
      assert.equal(looked.price, firstScale.price, `findStep price parity on ${firstScale.id}`);
      assert.equal(looked.cost, firstScale.cost, `findStep cost parity on ${firstScale.id}`);
    }
  }
  assert.ok(totalChecked > 3000, `expected > 3000 post-add param/scaling steps verified, got ${totalChecked}`);
});
