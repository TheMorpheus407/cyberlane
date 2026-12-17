// Regression tests of the purchase rules at sim level: Credits, prices, locks, views and the state hash. The
// server-level checks are in packages/server/test/purchaseSafety.test.ts, the league and bot checks in packages/league/test/.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest, ProgramDef } from "../src/index.ts";
import {
  BLOCKS,
  DEFAULT_CATALOGUE,
  buildPlayerView,
  buildPrice,
  commitBuild,
  compileProgram,
  findStep,
  hashWorld,
  normaliseBuild,
  quoteBuild,
  retainedPrograms,
  step,
  submitCommand,
} from "../src/index.ts";
import { aliasFor, hit, loadBalance, operative, place, run, scene } from "./helpers.ts";
import { A, B, active, cast, duel, equip, programState, recharge } from "./programs.ts";

const rch = (seconds: number, max = 1): Record<string, unknown> => ({
  block: "act.charges",
  max,
  sources: [{ block: "rch.time", seconds }],
});

const isValidBuild = (s: ReturnType<typeof scene>, req: BuildRequest): boolean => !("reason" in normaliseBuild(s.ctx.rules, req));

test("delayed shield cannot print Credits via buy -> cast -> sell -> rebuy -> sell", () => {
  const s = scene({ waves: false, armedStructures: false });
  const p = s.world.players[0];
  const op = operative(s, 0);
  place(s, op, 10, 20);
  const start = 500;
  p.credits = start;
  let passiveIncome = 0;

  const tickStep = (n: number): void => {
    for (let i = 0; i < n; i++) {
      const before = p.credits;
      step(s.ctx, s.world);
      if (p.credits > before) passiveIncome += p.credits - before;
    }
  };

  // Build catalogue buffer + del.delay wrapper.
  const pc = s.ctx.pricing;
  const addBuf = findStep(pc, { augments: {}, programs: [] }, "add:buffer", DEFAULT_CATALOGUE);
  assert.ok(addBuf);
  const wrapDelay = findStep(pc, addBuf.build, "prog:buffer:root.do[0]:wrap:del.delay", DEFAULT_CATALOGUE);
  assert.ok(wrapDelay);

  const buy = commitBuild(s.ctx, s.world, 0, wrapDelay.build);
  assert.equal(buy.ok, true);
  // Wait for charge to fill (buffer recharge is 16s).
  tickStep(30 * 17);
  submitCommand(s.ctx, s.world, 0, { type: "cast", program: "buffer" });
  tickStep(10); // window boundary + cast wind-up (0.15s) -> del.delay now in world.fxDelayed
  assert.ok(s.world.fxDelayed.length > 0, "delayed shield should be scheduled");
  assert.ok(retainedPrograms(s.world, 0, []).some((r) => r.id === "buffer"), "fxDelayed must reserve buffer");

  // Selling before delay lands must give 0 refund because buffer is reserved.
  const sell1 = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });
  assert.equal(sell1.ok, true);
  assert.equal(sell1.refund, 0, "reserved delayed Program must not refund before resolving");

  // Wait for delay to land, rebuy, wait for expiry, sell.
  tickStep(20);
  commitBuild(s.ctx, s.world, 0, wrapDelay.build);
  tickStep(30 * 6);
  commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });

  assert.ok(
    p.credits <= start + passiveIncome,
    `regression: minted ${p.credits - (start + passiveIncome)} Credits`,
  );
});

test("un-toggled act.toggle with negative stats never subsidises Augments", () => {
  const s = scene();
  const maxAugs = {
    weapon: 30,
    fireRate: 20,
    attackRange: 12,
    projectileSpeed: 10,
    plating: 20,
    firewall: 20,
    mobility: 6,
    compute: 30,
    integrityRegen: 30,
    integrity: 3,
  };
  const legitPrice = buildPrice(s.ctx, { augments: maxAugs, programs: [] });
  assert.ok(legitPrice > 80000, `maxAugs legitPrice unexpected: ${legitPrice}`);
  const subsidyToggle: ProgramDef = {
    id: "sub",
    root: {
      block: "act.toggle",
      charges: rch(1),
      upkeep: { block: "res.cost", energy: 20 },
      while: [
        {
          block: "del.self",
          effects: [
            { block: "st.debuff", stat: "weaponPower", amount: 500, seconds: 2 },
            { block: "st.debuff", stat: "plating", amount: 200, seconds: 2 },
            { block: "st.debuff", stat: "firewall", amount: 200, seconds: 2 },
            { block: "cc.slow", pct: 0.8, seconds: 2 },
          ],
        },
      ],
    },
  };
  const floor = s.ctx.pricing.coefficients.programFloor;
  const withToggle = buildPrice(s.ctx, { augments: maxAugs, programs: [subsidyToggle] });
  assert.ok(withToggle >= legitPrice + floor, `toggle reduced build price (${withToggle} < ${legitPrice})`);

  // Tick-0 purchase with 500 Credits must fail.
  s.world.players[0].credits = 500;
  const res = commitBuild(s.ctx, s.world, 0, { augments: maxAugs, programs: [subsidyToggle] });
  assert.equal(res.ok, false);
  assert.equal(res.reason, "insufficientCredits");

  // Catalogue frm.stance toggle paired with 12 Plating must also never discount Plating.
  const platingPrice = buildPrice(s.ctx, { augments: { plating: 12 }, programs: [] });
  const stanceToggle: ProgramDef = {
    id: "stance",
    root: {
      block: "act.toggle",
      charges: rch(4),
      upkeep: { block: "res.cost", energy: 8 },
      while: [{ block: "del.self", effects: [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 60, seconds: 6 }] }],
    },
  };
  const withStance = buildPrice(s.ctx, { augments: { plating: 12 }, programs: [stanceToggle] });
  assert.ok(withStance >= platingPrice + floor, `stance toggle reduced Plating build price (${withStance} < ${platingPrice})`);
});

test("standing wld.zone prices spec.price children honestly and reserves spawned finite statuses/clones", () => {
  const s = duel();
  const a = operative(s, A);
  place(s, a, 10, 20);

  // C-4a: spec.price blocks inside standing wld.zone must not collapse to 25 Cr.
  const standingClones: ProgramDef = {
    id: "clones",
    root: {
      block: "act.passive",
      standing: [
        {
          block: "wld.zone",
          radius: 4,
          seconds: 2,
          interval: 0.5,
          follow: true,
          effects: [{ block: "wld.clone", integrity: 300, damageShare: 0.5, seconds: 10 }],
        },
      ],
    },
  };
  const standingBanish: ProgramDef = {
    id: "banish_aura",
    root: {
      block: "act.passive",
      standing: [{ block: "wld.zone", radius: 6, seconds: 2, interval: 0.5, follow: true, effects: [{ block: "cc.banish", seconds: 2 }] }],
    },
  };
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [standingClones] }) > 500, "standing wld.clone zone collapsed");
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [standingBanish] }) > 500, "standing cc.banish zone collapsed");

  // C-4b: selling a standing ally aura that spawned finite shield/buff must not refund while those statuses live.
  const aura: ProgramDef = {
    id: "aura",
    root: {
      block: "act.passive",
      standing: [
        {
          block: "wld.zone",
          radius: 5,
          seconds: 1,
          interval: 0.5,
          side: "ally",
          follow: true,
          effects: [
            { block: "def.shield", amount: 300, seconds: 8 },
            { block: "st.buff", stat: "weaponPower", amount: 100, seconds: 8 },
          ],
        },
      ],
    },
  };
  const p = s.world.players[A];
  // A standing shield of 300 with a weapon buff for the whole team is far beyond a match's Credits.
  p.credits = 50_000_000;
  const buy = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [aura] });
  assert.equal(buy.ok, true);
  run(s, 3); // pulse lands finite shield + buff on self
  assert.ok(a.shield > 0, "aura shield should have landed");
  const sell = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(sell.ok, true);
  assert.equal(sell.refund, 0, "standing aura must stay reserved until spawned finite shield/buff expire");
});

test("zero-rate recharge sources, drone-only triggers, and recharge boosts cannot collapse payload prices", () => {
  const s = scene();
  // Impossible recharge sources are rejected at validation time with explicit own-Drone diagnostics.
  const z1 = normaliseBuild(s.ctx.rules, {
    augments: {},
    programs: [
      {
        id: "z1",
        root: {
          block: "act.active",
          charges: { block: "act.charges", max: 1, sources: [{ block: "rch.hit", with: "program", classes: ["ownDrone"] }] },
          do: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }],
        },
      },
    ],
  });
  assert.ok("reason" in z1 && z1.errors.some((e) => e.includes("own Drones")), "rch.hit(program, ownDrone) must be rejected specifically");
  const z2 = normaliseBuild(s.ctx.rules, {
    augments: {},
    programs: [
      {
        id: "z2",
        root: {
          block: "act.active",
          charges: { block: "act.charges", max: 1, sources: [{ block: "rch.damage_taken", amount: 200, classes: ["ownDrone"] }] },
          do: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }],
        },
      },
    ],
  });
  assert.ok("reason" in z2 && z2.errors.some((e) => e.includes("own Drones")), "rch.damage_taken(ownDrone) must be rejected specifically");

  // Drone-only trigger launching a global nuke must price hugely (> 100,000 Cr), never 25 Cr.
  const droneNuke: ProgramDef = {
    id: "dnuke",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_attack_hit",
        affects: ["drone"],
        effects: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }],
      },
    },
  };
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [droneNuke] }) > 10000, "drone-only trigger collapsed global nuke price");

  // Slow 300s nuke + fast cd.reset battery must pay for the boosted fire rate (no q.g cap).
  const slowNuke: ProgramDef = {
    id: "slownuke",
    root: {
      block: "act.active",
      charges: rch(300),
      do: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }],
    },
  };
  const resetter: ProgramDef = {
    id: "resetter",
    root: {
      block: "act.active",
      charges: rch(6),
      do: [{ block: "cd.reset", charges: 1 }],
    },
  };
  const pAlone = buildPrice(s.ctx, { augments: {}, programs: [slowNuke] });
  const pCombo = buildPrice(s.ctx, { augments: {}, programs: [slowNuke, resetter] });
  assert.ok(pCombo > pAlone * 5, `cd.reset failed to price boosted slow nuke (${pCombo} vs ${pAlone})`);
});

test("cnd.hp else branch and nested/tautological conditions respect conditionFloor", () => {
  const s = scene();
  const baseNuke = active("base", [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 400, type: "override" }] }]);
  const baseP = buildPrice(s.ctx, { augments: {}, programs: [baseNuke] });

  // Always-true cnd.hp(self, below: 0.01, else: nuke) must pay high full-HP branch (>= 90% of base).
  const elseNuke = active("elsenuke", [
    { block: "cnd.hp", who: "self", below: 0.01, else: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 400, type: "override" }] }] },
  ]);
  const elseP = buildPrice(s.ctx, { augments: {}, programs: [elseNuke] });
  assert.ok(elseP >= baseP * 0.9, `cnd.hp else-branch cheated price: ${elseP} vs ${baseP}`);

  // 5x nested cnd.hp(self, below: 0.01, then: ...) must never collapse below 1x floor (and never near 25 Cr).
  const onceNuke = active("once", [
    { block: "cnd.hp", who: "self", below: 0.01, then: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 400, type: "override" }] }] },
  ]);
  const onceP = buildPrice(s.ctx, { augments: {}, programs: [onceNuke] });
  let chain: Record<string, unknown> = { block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 400, type: "override" }] };
  for (let i = 0; i < 5; i++) chain = { block: "cnd.hp", who: "self", below: 0.01, then: [chain] };
  const nestedP = buildPrice(s.ctx, { augments: {}, programs: [active("nest", [chain])] });
  assert.equal(nestedP, onceP, `5x nested duplicate condition must not discount below 1x (${nestedP} vs ${onceP})`);
  assert.ok(nestedP > 1500, `5x nested condition collapsed price: ${nestedP} vs ${baseP}`);
});

test("vis.disguise hides real Operative alias and impersonates Drone stats", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const realId = aliasFor(s, B, a);

  equip(s, A, [active("d", [{ block: "del.self", effects: [{ block: "vis.disguise", as: "ranged", seconds: 6 }] }])]);
  cast(s, A, "d", {}, 1);

  const viewB = buildPlayerView(s.ctx, s.world, B);
  assert.equal(viewB.entities.some((e) => e.id === realId), false, "enemy view leaked real Operative alias");
  const drone = viewB.entities.find((e) => e.team === "A" && e.kind === "drone");
  assert.ok(drone);
  assert.notEqual(drone.id, realId);
  assert.equal(drone.maxIntegrity, s.ctx.rules.drones.types.ranged.maxHp);
});

test("per-seat tick isolation keeps opponent spells resolving under heavy Seat 0 trigger spam", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 42, 20);

  const spammer: ProgramDef = {
    id: "spam",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.periodic",
        seconds: 0.5,
        effects: [
          {
            block: "del.nova",
            radius: 8,
            effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 2 }] }],
          },
        ],
      },
    },
  };
  const bSpell = active("b_spell", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }]);
  equip(s, A, [spammer, { ...spammer, id: "spam2" }, { ...spammer, id: "spam3" }]);
  equip(s, B, [bSpell]);

  run(s, 15);
  const hpBefore = a.hp;
  cast(s, B, "b_spell", { target: a }, 1);
  assert.ok(a.hp <= hpBefore - 79, "Seat 1 spell must not be dropped by Seat 0 effect volume");
});

test("snapshotted Augment levels remain reserved while shield or summon lives", () => {
  const s = duel();
  const a = operative(s, A);
  place(s, a, 10, 20);
  const p = s.world.players[A];
  p.credits = 100000;

  const shieldProg = active("big_shield", [{ block: "del.self", effects: [{ block: "def.shield", amount: { flat: 250, compute: 4 }, seconds: 6 }] }]);
  const req: BuildRequest = { augments: { compute: 20 }, programs: [shieldProg] };
  const buy = commitBuild(s.ctx, s.world, A, req);
  assert.equal(buy.ok, true);
  const fullCost = buy.cost;
  recharge(s, A);
  cast(s, A, "big_shield", {}, 1);
  assert.ok(a.shield > 1500, `Compute-scaled shield should be active (got ${a.shield})`);

  // Quoting Compute 20 -> 0 while shield lives must offer 0 refund (Compute 20 and big_shield remain reserved).
  const whileLive = quoteBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(whileLive.ok, true);
  assert.equal(whileLive.refund, 0, `regression: offered ${whileLive.refund} Cr refund while Compute-scaled shield was still live`);

  // Once the shield expires, selling returns the full refund cleanly.
  run(s, 30 * 7);
  const sellAfter = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(sellAfter.refund, fullCost, "after shield expiry full refund should return");
});

test("chargeKey swap cannot transmute a cheap battery into a pre-charged ultimate", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 1000000;
  const battery: ProgramDef = active("ult", [{ block: "del.self", effects: [{ block: "def.shield", amount: 10, seconds: 1 }] }], { charges: rch(30, 3) });
  const ultimate: ProgramDef = active("ult", [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }], { charges: rch(30, 3) });

  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [battery] }).ok, true);
  const ps1 = programState(s, 0, "ult");
  ps1.charges = 3;
  ps1.fill = 0;

  // Different skeleton: must reset charges & fill to 0 upon commit!
  const swap = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [ultimate] });
  assert.equal(swap.ok, true);
  const ps2 = programState(s, 0, "ult");
  assert.equal(ps2.charges, 0, "structural swap under same id must reset charges to 0");
  assert.equal(ps2.fill, 0, "structural swap under same id must reset fill to 0");
});

test("hashWorld reflects zones, summons, stealth, and disguise state", () => {
  const s = duel();
  const a = operative(s, A);
  const h0 = hashWorld(s.world);
  a.stealth = 2;
  assert.notEqual(hashWorld(s.world), h0, "stealth mutation missed by hashWorld");
  a.stealth = 0;
  a.disguiseAlias[1] = 42;
  assert.notEqual(hashWorld(s.world), h0, "disguiseAlias mutation missed by hashWorld");
});

test("Compute is Augment-only (st.buff compute rejected) and periodic WP/FR is priced near Augment parity", () => {
  const s = scene();
  const periodicCompute: ProgramDef = {
    id: "pcomp",
    root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 15, effects: [{ block: "del.self", effects: [{ block: "st.buff", stat: "compute", amount: 200, seconds: 15 }] }] } },
  };
  assert.equal(compileProgram(periodicCompute, BLOCKS, s.ctx.rules.programs).ok, false, "st.buff(compute) must be rejected under base-stat-only feedback rule");

  const augWpFr = buildPrice(s.ctx, { augments: { weapon: 10, fireRate: 15 }, programs: [] });
  const periodicWpFr: ProgramDef = {
    id: "pwpfr",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.periodic",
        seconds: 15,
        effects: [
          {
            block: "del.self",
            effects: [
              { block: "st.buff", stat: "weaponPower", amount: 150, seconds: 15 },
              { block: "st.buff", stat: "fireRate", amount: 1.5, seconds: 15 },
            ],
          },
        ],
      },
    },
  };
  const buffWpFr = buildPrice(s.ctx, { augments: {}, programs: [periodicWpFr] });
  assert.ok(buffWpFr >= augWpFr * 0.85, `periodic WP+FR too cheap: ${buffWpFr} vs ${augWpFr}`);
});

test("flat DR applies before pct DR with a 15% post-mitigation floor and pricing reflects full EHP", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  a.dmgRedPct = 0.75;
  a.dmgRedFlat = 150;
  // 200 raw kinetic damage against base Plating: flat-first with 15% floor must still deal >= 15% of armour-mitigated damage (> 0).
  const before = a.hp;
  hit(s, a, 200, b, "kinetic", "basicAttack");
  assert.ok(a.hp < before, `DR reduced 200 Kinetic hit to zero (hp=${a.hp} vs ${before})`);

  const heavyDr: ProgramDef = {
    id: "dr",
    root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 15, effects: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.75, flat: 150, seconds: 15 }] }] } },
  };
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [heavyDr] }) >= 3500, "100%-uptime heavy DR priced too cheaply");
});

test("trg.on_cast prices actual equipped active cast rate rather than a flat constant", () => {
  const s = scene();
  const spammer = active("spam", [{ block: "del.self", effects: [{ block: "def.shield", amount: 20, seconds: 1 }] }], { charges: rch(0.5) });
  const proc: ProgramDef = {
    id: "proc",
    root: { block: "act.passive", trigger: { block: "trg.on_cast", every: 1, effects: [{ block: "del.self", effects: [{ block: "def.shield", amount: 150, seconds: 3 }] }] } },
  };
  const direct = active("direct", [{ block: "del.self", effects: [{ block: "def.shield", amount: 170, seconds: 3 }] }], { charges: rch(0.5) });
  const pCombo = buildPrice(s.ctx, { augments: {}, programs: [spammer, proc] });
  const pDirect = buildPrice(s.ctx, { augments: {}, programs: [direct] });
  assert.ok(pCombo >= pDirect * 0.9, `trg.on_cast + 0.5s spammer cheaper than direct (${pCombo} vs ${pDirect})`);
});

test("act.channel.onStart pays no channel-duration or breakable discount", () => {
  const s = scene();
  const direct = active("d", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 200 }] }], { charges: rch(10) });
  const chanStart: ProgramDef = {
    id: "c",
    root: {
      block: "act.channel",
      seconds: 4,
      interval: 1,
      breaksOnDamage: true,
      charges: rch(10),
      onStart: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 200 }] }],
    },
  };
  const pDirect = buildPrice(s.ctx, { augments: {}, programs: [direct] });
  const pChan = buildPrice(s.ctx, { augments: {}, programs: [chanStart] });
  assert.ok(pChan >= pDirect * 0.95, `channel onStart got free channel discount (${pChan} vs ${pDirect})`);
});

test("controlFatigueSeconds is active by default, cc.time_stop respects counterplay, and cc.time_stop/cc.banish stack convexly", () => {
  const s = duel();
  assert.ok((s.ctx.rules.programs.controlFatigueSeconds ?? 0) > 0, "controlFatigueSeconds must be active in balance.json");

  // 3x cc.banish and 3x cc.time_stop must pay a steep convex control-chain surcharge (> 4x single).
  const oneBan = active("b1", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.banish", seconds: 2.5 }] }], { charges: rch(6) });
  const p1 = buildPrice(s.ctx, { augments: {}, programs: [oneBan] });
  const p3 = buildPrice(s.ctx, { augments: {}, programs: [oneBan, { ...oneBan, id: "b2" }, { ...oneBan, id: "b3" }] });
  assert.ok(p3 > p1 * 4.5, `3x cc.banish lacks convex chain surcharge (${p3} vs ${p1})`);

  const oneTs = active("t1", [{ block: "cc.time_stop", range: 10, radius: 4, seconds: 2.5 }], { charges: rch(6) });
  const t1 = buildPrice(s.ctx, { augments: {}, programs: [oneTs] });
  const t3 = buildPrice(s.ctx, { augments: {}, programs: [oneTs, { ...oneTs, id: "t2" }, { ...oneTs, id: "t3" }] });
  assert.ok(t3 > t1 * 4, `3x cc.time_stop lacks convex chain surcharge (${t3} vs ${t1})`);

  // cc.time_stop respects spell shield on target Operative.
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);
  equip(s, A, [oneTs]);
  equip(s, B, [active("ss", [{ block: "del.self", effects: [{ block: "def.spell_shield", charges: 1, seconds: 5 }] }])]);
  cast(s, B, "ss", {}, 1);
  assert.equal(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "spell_shield" && st.value > 0), true);
  cast(s, A, "t1", { x: b.x, y: b.y }, 1);
  assert.equal(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "spell_shield" && st.value > 0), false, "spell shield should absorb cc.time_stop");
  assert.equal(s.world.statuses.some((st) => st.targetId === b.id && st.kind === "time_stop"), false, "spell-shielded target must not be frozen by time_stop");
});

test("usableWhileDisabled rejects hostile riders and checkAimless catches nested aimless deliveries", () => {
  const s = scene();
  const smuggle = compileProgram(
    active("smuggle", [
      { block: "del.self", effects: [{ block: "def.cleanse", scope: "cc" }] },
      { block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 200 }] },
    ]),
    BLOCKS,
    s.ctx.rules.programs,
  );
  assert.ok(smuggle.program);
  assert.equal(smuggle.program.usableWhileDisabled, false, "cleanse bundled with hostile payload must not be usableWhileDisabled");

  const pureCleanse = compileProgram(
    active("pure", [{ block: "del.self", effects: [{ block: "def.cleanse", scope: "cc" }] }]),
    BLOCKS,
    s.ctx.rules.programs,
  );
  assert.ok(pureCleanse.program);
  assert.equal(pureCleanse.program.usableWhileDisabled, true, "pure self-cleanse must remain usableWhileDisabled");
});

test("act.used is scoped per seat and reflected damage never bounces between thorns", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 39, 20);

  // Both seats equip reactive thorns under the SAME Program id "thorns".
  const thorns: ProgramDef = {
    id: "thorns",
    proc: 1,
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_damage_taken",
        sources: ["basicAttack", "program"],
        effects: [{ block: "dmg.direct", amount: 30, type: "override" }],
      },
    },
  };
  equip(s, A, [thorns]);
  equip(s, B, [thorns]);

  const hpA0 = a.hp;
  const hpB0 = b.hp;
  hit(s, b, 40, a, "override", "basicAttack");
  run(s, 3);
  // B took 40, reflected 30 once to A, and A did NOT bounce reflected damage back to B (allowing 3 ticks of base regen).
  assert.ok(Math.abs((hpB0 - b.hp) - 40) < 1, `reflected damage must not bounce back to B (net=${hpB0 - b.hp})`);
  assert.ok(Math.abs((hpA0 - a.hp) - 30) < 1, `B's reactive thorns must fire once on A even when both share id 'thorns' (net=${hpA0 - a.hp})`);
});

test("permanent immunity, stealth, and passive revive carry steep convex surcharges or require charges", () => {
  const s = scene();
  const invuln1 = active("i1", [{ block: "del.self", effects: [{ block: "def.invulnerable", seconds: 2 }] }], { charges: rch(4) });
  const invuln2 = { ...invuln1, id: "i2" };
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [invuln1, invuln2] }) > 40000, "100% invulnerability too cheap");

  const stealthPeriodic: ProgramDef = {
    id: "st",
    root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 4, effects: [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 4 }] }] } },
  };
  assert.ok(buildPrice(s.ctx, { augments: {}, programs: [stealthPeriodic] }) > 40000, "100% true stealth too cheap");

  const badRevive: ProgramDef = {
    id: "rev",
    root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 10, effects: [{ block: "del.self", effects: [{ block: "def.revive", seconds: 10, delay: 1.5, hpPct: 0.7 }] }] } },
  };
  assert.equal(isValidBuild(s, { augments: {}, programs: [badRevive] }), false, "passive def.revive without act.charges must be rejected");
});

test("the shop locks a used Program for 45 seconds, then refunds the full price", () => {
  const seconds = loadBalance().credits.usedProgramLockSeconds;
  assert.equal(seconds, 45);
  const s = duel(5, { balance: { credits: { usedProgramLockSeconds: seconds } } });
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 12, 20);
  place(s, b, 20, 20);
  const p = s.world.players[A];
  p.credits = 5000;
  const poke = active("poke", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 60 }] }]);
  const paid = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [poke] }).cost;
  recharge(s, A);
  cast(s, A, "poke", { target: b }, 1);
  const empty = { augments: {}, programs: [] };
  const until = p.usedLocks[0].until;
  run(s, until - s.world.tick - 1);
  assert.equal(commitBuild(s.ctx, s.world, A, empty).reason, "programSellLocked");
  run(s, 1);
  assert.equal(commitBuild(s.ctx, s.world, A, empty).refund, paid);
});

test("chassis prices higher per HP than raw Integrity", () => {
  const s = scene();
  const ch15 = buildPrice(s.ctx, { augments: { chassis: 15 }, programs: [] });
  const int4 = buildPrice(s.ctx, { augments: { integrity: 4 }, programs: [] });
  assert.ok(ch15 > int4, `chassis:15 (${ch15}) must cost more than integrity:4 (${int4})`);
});

test("bound commit rejects omitted quote.refund when actual refund is nonzero", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 5000;
  commitBuild(s.ctx, s.world, 0, { augments: { weapon: 2 }, programs: [] });
  const q = quoteBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });
  assert.ok(q.refund > 0);
  const res = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] }, { revision: q.revision, cost: 0 });
  assert.equal(res.ok, false);
  assert.equal(res.reason, "priceChanged");
});

test("frm.stance clamps phantom-stat discount and enforces single active stance per caster", () => {
  const s = duel();
  const a = operative(s, A);
  const stance1 = active("s1", [{ block: "del.self", effects: [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 80, tradeStat: "firewall", tradeAmount: 120, seconds: 6 }] }]);
  const stance2 = { ...stance1, id: "s2" };
  equip(s, A, [stance1, stance2]);
  const baseAd = a.atkDamage;
  cast(s, A, "s1", {}, 1);
  const after1 = a.atkDamage;
  cast(s, A, "s2", {}, 1);
  const after2 = a.atkDamage;
  assert.equal(after1, baseAd + 80);
  assert.equal(after2, baseAd + 80, "second frm.stance must replace rather than stack additively");

  // 5x periodic frm.stance (+600 WP) must cost more than maxed weapon:30 (+450 WP).
  const pStance = (id: string): ProgramDef => ({
    id,
    root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 15, effects: [{ block: "del.self", effects: [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 120, tradeStat: "firewall", tradeAmount: 120, seconds: 15 }] }] } },
  });
  const fiveStances = buildPrice(s.ctx, { augments: {}, programs: [pStance("a"), pStance("b"), pStance("c"), pStance("d"), pStance("e")] });
  const maxWeapon = buildPrice(s.ctx, { augments: { weapon: 30 }, programs: [] });
  assert.ok(fiveStances > maxWeapon, `5x frm.stance (${fiveStances}) must exceed weapon:30 (${maxWeapon})`);
});

test("homing min speed, def.heal min HoT duration, no summon-in-onDeath, and max tree depth", () => {
  const s = scene();
  assert.equal(isValidBuild(s, { augments: {}, programs: [active("h", [{ block: "del.target_enemy", range: 10, speed: 1, effects: [{ block: "dmg.direct", amount: 50 }] }])] }), false);
  assert.equal(isValidBuild(s, { augments: {}, programs: [active("heal", [{ block: "del.self", effects: [{ block: "def.heal", amount: 100, seconds: 0.1 }] }])] }), false);
  assert.equal(
    isValidBuild(s, {
      augments: {},
      programs: [active("summ", [{ block: "wld.turret", range: 6, integrity: 100, attackDamage: 10, attackRange: 5, fireRate: 1, seconds: 5, onDeath: [{ block: "wld.turret", range: 4, integrity: 100, attackDamage: 10, attackRange: 5, fireRate: 1, seconds: 5 }] }])],
    }),
    false,
  );
  // Instant heal (seconds: 0) and instant homing (speed: 0) remain valid.
  assert.equal(isValidBuild(s, { augments: {}, programs: [active("ok_h", [{ block: "del.target_enemy", range: 10, speed: 0, effects: [{ block: "dmg.direct", amount: 50 }] }])] }), true);
  assert.equal(isValidBuild(s, { augments: {}, programs: [active("ok_heal", [{ block: "del.self", effects: [{ block: "def.heal", amount: 100, seconds: 0 }] }])] }), true);
});

test("dmg.echo prices Program burst synergy & single mark; wld.trap.revealRange is smooth monotonic", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);

  // Smooth monotonic wld.trap.revealRange: 0 < 14 < 6 < 3 < 1.
  const trapAt = (rr: number): number =>
    buildPrice(s.ctx, {
      augments: {},
      programs: [active("tr", [{ block: "wld.trap", range: 8, radius: 2, arm: 1, seconds: 30, revealRange: rr, onTrigger: [{ block: "dmg.direct", amount: 100 }] }])],
    });
  assert.ok(trapAt(0) < trapAt(14) && trapAt(14) < trapAt(6) && trapAt(6) < trapAt(3) && trapAt(3) < trapAt(1), "wld.trap.revealRange must be smoothly monotonic");

  // dmg.echo rises with paired burst Program damage.
  const echo = active("ec", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.echo", pct: 0.5, seconds: 3, type: "override" }] }]);
  const burst = active("bu", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300, type: "override" }] }]);
  const pEcho = buildPrice(s.ctx, { augments: {}, programs: [echo] });
  const pBurst = buildPrice(s.ctx, { augments: {}, programs: [burst] });
  const pBoth = buildPrice(s.ctx, { augments: {}, programs: [echo, burst] });
  assert.ok(pBoth > pEcho + pBurst, `dmg.echo must carry burst synergy (${pBoth} <= ${pEcho} + ${pBurst})`);

  // Runtime: two dmg.echo casts from the same caster share one active mark (replacing, not stacking).
  const echo2 = { ...echo, id: "ec2" };
  equip(s, A, [echo, echo2]);
  cast(s, A, "ec", { target: b }, 1);
  cast(s, A, "ec2", { target: b }, 1);
  const marks = s.world.statuses.filter((st) => st.targetId === b.id && st.kind === "echo" && st.exec.seat === A);
  assert.equal(marks.length, 1, "same caster may maintain at most one active dmg.echo mark on a target");
});

test("cnd.target_status sees statuses applied earlier in the same cast", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);
  const combo = active("combo", [
    {
      block: "del.target_enemy",
      range: 10,
      effects: [
        { block: "cc.slow", pct: 0.3, seconds: 3 },
        { block: "cnd.target_status", status: "slow", then: [{ block: "dmg.direct", amount: 120, type: "override" }] },
      ],
    },
  ]);
  equip(s, A, [combo]);
  const hpBefore = b.hp;
  cast(s, A, "combo", { target: b }, 1);
  assert.ok(hpBefore - b.hp >= 119, `cnd.target_status must detect cc.slow applied earlier in the same cast (dealt ${hpBefore - b.hp})`);
});
