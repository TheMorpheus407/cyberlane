// Searching property, perturbation, soak, and fuzz tests for the engine, pricing, transaction, and runtime safety
// invariants specified in docs/rules/invariants.md (invariants a through l).
import assert from "node:assert/strict";
import { test } from "node:test";
import type { BuildRequest, ProgramDef } from "../src/index.ts";
import {
  BLOCKS,
  DEFAULT_CATALOGUE,
  buildCatalogue,
  buildPlayerView,
  buildPrice,
  commitBuild,
  compileProgram,
  createContext,
  createDrone,
  createWorld,
  currentPrice,
  findStep,
  hashWorld,
  isNav,
  normaliseBuild,
  priceBuild,
  quoteBuild,
  reservedAugments,
  retainedPrograms,
  step,
  submitCommand,
} from "../src/index.ts";
import { MAX_DELAYED_PER_SEAT } from "../src/programs/api.ts";
import { MAX_PROJECTILES_PER_SEAT, MAX_SUMMONS_PER_SEAT, MAX_ZONES_PER_SEAT } from "../src/programs/objects.ts";
import { aliasFor, loadBalance, loadMap, loadModes, operative, orderAttack, place, privateEvents, run, scene } from "./helpers.ts";
import { A, B, active, cast, duel, equip, programState, recharge } from "./programs.ts";

/** Deterministic PRNG (mulberry32) so property tests are reproducible across runs. */
function mulberry32(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function pick<T>(rng: () => number, items: readonly T[]): T {
  return items[Math.floor(rng() * items.length)];
}

function randInt(rng: () => number, lo: number, hi: number): number {
  return lo + Math.floor(rng() * (hi - lo + 1));
}

const rchTime = (seconds: number, max = 1): Record<string, unknown> => ({
  block: "act.charges",
  max,
  sources: [{ block: "rch.time", seconds }],
});

// ---- Invariants (a) & (d): Credit conservation and complete descendant reservation ----

test("invariant (a, d): Credit conservation across random buy/cast/wait/sell/rebuy sequences (sellRefund 1.0 and 0.7)", () => {
  const pool: ProgramDef[] = [
    {
      id: "delay_shield",
      root: {
        block: "act.active",
        charges: rchTime(2),
        do: [{ block: "del.delay", seconds: 0.6, then: [{ block: "del.self", effects: [{ block: "def.shield", amount: { flat: 80, compute: 0.8 }, seconds: 3 }] }] }],
      },
    },
    {
      id: "stick_shield",
      root: {
        block: "act.active",
        charges: rchTime(2),
        do: [
          {
            block: "del.line",
            range: 14,
            width: 1,
            speed: 14,
            hit: { block: "hit.stick", delay: 0.8 },
            onHit: [{ block: "dmg.direct", amount: 30 }],
            onEnd: [{ block: "del.self", effects: [{ block: "def.shield", amount: 120, seconds: 2.5 }] }],
          },
        ],
      },
    },
    {
      id: "homing_dot",
      root: {
        block: "act.active",
        charges: rchTime(3),
        do: [{ block: "del.target_enemy", range: 14, speed: 10, effects: [{ block: "dmg.dot", amount: 100, seconds: 3 }] }],
      },
    },
    {
      id: "pet_snap",
      root: {
        block: "act.active",
        charges: rchTime(4),
        do: [{ block: "wld.pet", integrity: 200, amount: { flat: 20, compute: 0.8 }, attackRange: 4, moveSpeed: 4, aps: 1, seconds: 5 }],
      },
    },
    {
      id: "zone_buff",
      root: {
        block: "act.active",
        charges: rchTime(3),
        do: [{ block: "wld.zone", radius: 4, seconds: 2.5, interval: 0.5, side: "ally", effects: [{ block: "st.buff", stat: "weaponPower", amount: 40, seconds: 3 }] }],
      },
    },
    {
      id: "standing_zone",
      root: {
        block: "act.passive",
        standing: [{ block: "wld.zone", radius: 4, seconds: 1, interval: 0.5, side: "ally", follow: true, effects: [{ block: "def.shield", amount: 100, seconds: 3 }] }],
      },
    },
    {
      id: "emp_atk",
      root: {
        block: "act.active",
        charges: rchTime(3),
        do: [{ block: "del.attack", count: 2, window: 4, onHit: [{ block: "dmg.direct", amount: 60 }] }],
      },
    },
    {
      id: "ward_eye",
      root: {
        block: "act.active",
        charges: rchTime(4),
        do: [{ block: "vis.remote_view", range: 10, vision: 8, seconds: 4, integrity: 100 }],
      },
    },
  ];

  for (const sellRefund of [1.0, 0.7]) {
    for (const seed of [101, 202, 303]) {
      const rng = mulberry32(seed + Math.round(sellRefund * 100));
      const s = scene({ balance: { credits: { sellRefund } }, waves: false, armedStructures: false });
      const p = s.world.players[0];
      const opA = operative(s, 0);
      const opB = operative(s, 1);
      // Place enemy within range of base edge so spells/homing/skillshots can fire while A stays in base.
      place(s, opA, 14, 20);
      place(s, opB, 22, 20);
      const startCredits = 4000;
      p.credits = startCredits;
      let totalIncome = 0;

      const stepTracked = (ticks: number): void => {
        for (let i = 0; i < ticks; i++) {
          const before = p.credits;
          step(s.ctx, s.world);
          if (p.credits > before) totalIncome += p.credits - before;
          opB.hp = opB.maxHp;
          opA.hp = opA.maxHp;
        }
      };

      const checkConservation = (tag: string): void => {
        const curP = currentPrice(s.ctx, s.world, 0).total;
        const refundable = Math.floor(sellRefund * curP);
        assert.ok(
          p.credits + refundable <= startCredits + totalIncome,
          `Credit conservation violated (${tag}, sellRefund=${sellRefund}, seed=${seed}): wallet=${p.credits} + refundable=${refundable} > start=${startCredits} + income=${totalIncome}`,
        );
      };

      for (let round = 0; round < 35; round++) {
        const action = rng();
        if (action < 0.35) {
          // Buy / reshape random subset of Programs + random Compute/Weapon augments.
          const count = randInt(rng, 1, 3);
          const chosen: ProgramDef[] = [];
          const seen = new Set<string>();
          for (let j = 0; j < count; j++) {
            const prog = pick(rng, pool);
            if (!seen.has(prog.id)) {
              seen.add(prog.id);
              chosen.push(prog);
            }
          }
          const req: BuildRequest = {
            augments: { compute: randInt(rng, 0, 3), weapon: randInt(rng, 0, 2) },
            programs: chosen,
          };
          const q = quoteBuild(s.ctx, s.world, 0, req);
          if (q.ok && q.cost <= p.credits) {
            const res = commitBuild(s.ctx, s.world, 0, req, { revision: q.revision, cost: q.cost, refund: q.refund });
            assert.equal(res.ok, true);
          }
          checkConservation(`buy#${round}`);
        } else if (action < 0.65 && p.programs.length > 0) {
          // Refill one active Program (simulating time passing) and cast it, then optionally sell immediately.
          const ps = pick(rng, p.programs);
          if (ps.prog.kind !== "passive") {
            ps.charges = Math.max(1, ps.charges);
            submitCommand(s.ctx, s.world, 0, {
              type: "cast",
              program: ps.prog.id,
              target: aliasFor(s, 0, opB),
              x: opB.x,
              y: opB.y,
            });
          }
          stepTracked(randInt(rng, 1, 6));
          checkConservation(`cast#${round}`);
        } else if (action < 0.85) {
          // Attempt full sell to empty build.
          const empty: BuildRequest = { augments: {}, programs: [] };
          const q = quoteBuild(s.ctx, s.world, 0, empty);
          if (q.ok && q.cost <= p.credits) {
            commitBuild(s.ctx, s.world, 0, empty);
          }
          checkConservation(`sell#${round}`);
        } else {
          // Wait random ticks (allowing delays, shots, zones, pets, statuses to land and expire).
          stepTracked(randInt(rng, 5, 45));
          checkConservation(`wait#${round}`);
        }
      }
      // Wait long enough for everything to expire, sell everything, and verify final wallet <= start + income.
      stepTracked(30 * 8);
      commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [] });
      assert.equal(retainedPrograms(s.world, 0, []).length, 0, "all reservations should clear after expiry");
      assert.equal(Object.keys(reservedAugments(s.world, 0, {})).length, 0, "all snapshotted Augment reservations should clear");
      checkConservation("final");
    }
  }
});

// ---- Invariant (b): No free power, additive non-subsidy, monotonicity, condition floors ----

test("invariant (b): randomized AST sweep — no Program lowers build price, monotonicity holds, no zero-rate source", () => {
  const s = scene();
  const pc = s.ctx.pricing;
  const programFloor = pc.coefficients.programFloor;
  const floor = pc.coefficients.conditionFloor;
  const rng = mulberry32(424242);

  const randomPayload = (depth: number): Record<string, unknown> => {
    const kind = pick(rng, ["dmg", "shield", "buff", "debuff", "slow", "stun", "dr", "echo", "stance", "heal"]);
    if (kind === "dmg") {
      return {
        block: "dmg.direct",
        amount: rng() < 0.35 ? { flat: randInt(rng, 20, 120), [pick(rng, ["fireRate", "attackRange", "lifesteal", "critChance", "moveSpeed", "rechargeHaste"])]: 1 } : randInt(rng, 20, 200),
        type: pick(rng, ["kinetic", "tech", "override"]),
      };
    }
    if (kind === "shield") return { block: "def.shield", amount: randInt(rng, 30, 250), seconds: randInt(rng, 1, 8) };
    if (kind === "buff") {
      return {
        block: "st.buff",
        stat: pick(rng, ["weaponPower", "plating", "firewall", "regen"]),
        amount: randInt(rng, 10, 90),
        seconds: randInt(rng, 2, 15),
      };
    }
    if (kind === "debuff") {
      return { block: "st.debuff", stat: pick(rng, ["plating", "firewall", "weaponPower"]), amount: randInt(rng, 5, 60), seconds: randInt(rng, 1, 8) };
    }
    if (kind === "slow") {
      const n: Record<string, unknown> = { block: "cc.slow", pct: randInt(rng, 1, 6) / 10, seconds: randInt(rng, 1, 5) };
      if (rng() < 0.35) n.scale = { pct: { [pick(rng, ["compute", "attackRange", "lifesteal"])]: 0.001 } };
      return n;
    }
    if (kind === "stun") return { block: "cc.stun", seconds: 0.25 * randInt(rng, 1, 8) };
    if (kind === "dr") return { block: "def.damage_reduction", pct: randInt(rng, 1, 6) / 10, flat: randInt(rng, 0, 80), seconds: randInt(rng, 1, 10) };
    if (kind === "echo") return { block: "dmg.echo", pct: randInt(rng, 1, 6) / 10, flat: randInt(rng, 0, 50), seconds: randInt(rng, 1, 4) };
    if (kind === "stance") {
      return {
        block: "frm.stance",
        gainStat: "weaponPower",
        gainAmount: randInt(rng, 10, 100),
        tradeStat: "firewall",
        tradeAmount: randInt(rng, 5, 100),
        seconds: randInt(rng, 2, 12),
      };
    }
    return { block: "def.heal", amount: randInt(rng, 30, 200), seconds: depth === 0 ? 0 : randInt(rng, 1, 6) };
  };

  const randomProgram = (id: string): ProgramDef => {
    const mode = pick(rng, ["active", "toggle_neg", "toggle_pos", "passive_standing", "periodic", "channel"]);
    if (mode === "toggle_neg") {
      return {
        id,
        root: {
          block: "act.toggle",
          charges: rchTime(randInt(rng, 1, 10)),
          upkeep: { block: "res.cost", energy: randInt(rng, 2, 20) },
          while: [
            {
              block: "del.self",
              effects: [
                { block: "st.debuff", stat: pick(rng, ["weaponPower", "plating", "firewall"]), amount: randInt(rng, 50, 200), seconds: 2 },
                { block: "cc.slow", pct: randInt(rng, 1, 8) / 10, seconds: 2 },
              ],
            },
          ],
        },
      };
    }
    if (mode === "toggle_pos") {
      return {
        id,
        root: {
          block: "act.toggle",
          charges: rchTime(randInt(rng, 1, 10)),
          upkeep: { block: "res.cost", energy: randInt(rng, 2, 15) },
          while: [{ block: "del.self", effects: [pick(rng, [{ block: "st.buff", stat: "weaponPower", amount: randInt(rng, 10, 80), seconds: 2 }, { block: "frm.stance", gainStat: "weaponPower", gainAmount: randInt(rng, 20, 80), tradeStat: "plating", tradeAmount: randInt(rng, 10, 80), seconds: 2 }])] }],
        },
      };
    }
    if (mode === "passive_standing") {
      const choice = pick(rng, ["buff", "debuff", "zone_clone", "zone_banish"]);
      if (choice === "buff") {
        return { id, root: { block: "act.passive", standing: [{ block: "st.buff", stat: pick(rng, ["weaponPower", "plating", "firewall"]), amount: randInt(rng, 10, 100), seconds: 2 }] } };
      }
      if (choice === "debuff") {
        return { id, root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.debuff", stat: "plating", amount: randInt(rng, 20, 100), seconds: 2 }] }] } };
      }
      if (choice === "zone_clone") {
        return { id, root: { block: "act.passive", standing: [{ block: "wld.zone", radius: 4, seconds: 2, interval: 1, follow: true, effects: [{ block: "wld.clone", integrity: 300, damageShare: 0.4, seconds: 5 }] }] } };
      }
      return { id, root: { block: "act.passive", standing: [{ block: "wld.zone", radius: 4, seconds: 2, interval: 1, follow: true, effects: [{ block: "cc.banish", seconds: 1.5 }] }] } };
    }
    if (mode === "periodic") {
      return {
        id,
        root: {
          block: "act.passive",
          trigger: {
            block: "trg.periodic",
            seconds: randInt(rng, 2, 15),
            effects: [{ block: "del.self", effects: [randomPayload(1)] }],
          },
        },
      };
    }
    if (mode === "channel") {
      return {
        id,
        root: {
          block: "act.channel",
          seconds: randInt(rng, 1, 5),
          interval: 0.5,
          breaksOnDamage: rng() < 0.5,
          charges: rchTime(randInt(rng, 4, 20)),
          onStart: [{ block: "del.target_enemy", range: 10, effects: [randomPayload(0)] }],
          onTick: [{ block: "del.self", effects: [{ block: "def.shield", amount: 30, seconds: 1 }] }],
        },
      };
    }
    const effect = randomPayload(0);
    const hostile = BLOCKS[effect.block as string]?.helpful !== true;
    const del = hostile
      ? { block: "del.target_enemy", range: randInt(rng, 5, 14), effects: [effect] }
      : { block: "del.self", effects: [effect] };
    return { id, root: { block: "act.active", charges: rchTime(randInt(rng, 2, 20), randInt(rng, 1, 3)), do: [del] } };
  };

  for (let i = 0; i < 100; i++) {
    const baseAugs: Record<string, number> = {
      weapon: randInt(rng, 0, 12),
      fireRate: randInt(rng, 0, 10),
      compute: randInt(rng, 0, 12),
      integrity: randInt(rng, 0, 8),
      plating: randInt(rng, 0, 10),
      firewall: randInt(rng, 0, 10),
      chassis: randInt(rng, 0, 6),
    };
    const p1 = randomProgram(`p1_${i}`);
    const p2 = randomProgram(`p2_${i}`);
    const c1 = compileProgram(p1, BLOCKS, s.ctx.rules.programs);
    const c2 = compileProgram(p2, BLOCKS, s.ctx.rules.programs);
    assert.ok(c1.program, `generated p1_${i} failed: ${c1.errors.join("; ")}`);
    assert.ok(c2.program, `generated p2_${i} failed: ${c2.errors.join("; ")}`);

    const basePrice = priceBuild(pc, baseAugs, []).total;
    const withOne = priceBuild(pc, baseAugs, [c1.program]).total;
    const withTwo = priceBuild(pc, baseAugs, [c1.program, c2.program]).total;

    assert.ok(
      withOne >= basePrice + programFloor,
      `adding Program ${p1.id} must add at least programFloor (${withOne} < ${basePrice} + ${programFloor})`,
    );
    assert.ok(
      withTwo >= withOne,
      `adding second Program ${p2.id} must never reduce build price (${withTwo} < ${withOne})`,
    );

    // Augment monotonicity: bumping any of the 23 Augments by +1 must strictly raise or maintain price.
    const bumpStat = pick(rng, [
      "weapon", "fireRate", "attackRange", "projectileSpeed", "critChance", "lifesteal", "kineticPen", "techPen",
      "integrity", "integrityRegen", "plating", "firewall", "chassis", "resilience", "healPower",
      "mobility", "vision", "compute", "bandwidth", "bandwidthRegen", "energy", "energyRegen", "rechargeHaste",
    ]);
    const bumpedAugs = { ...baseAugs, [bumpStat]: (baseAugs[bumpStat] ?? 0) + 1 };
    const bumpedPrice = priceBuild(pc, bumpedAugs, [c1.program]).total;
    assert.ok(bumpedPrice >= withOne, `raising augment ${bumpStat} lowered price (${bumpedPrice} < ${withOne})`);
  }

  // Condition nesting floor & anti-tautology sweep.
  const baseNuke: ProgramDef = active("nuke", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: 200, type: "override" }] }]);
  const baseNukePrice = buildPrice(s.ctx, { augments: {}, programs: [baseNuke] });

  // Deeply nested conditions must never collapse below conditionFloor of the variable portion.
  let nested: Record<string, unknown> = { block: "dmg.direct", amount: 200, type: "override" };
  for (let d = 0; d < 5; d++) {
    nested = { block: "cnd.hp", who: d % 2 === 0 ? "target" : "self", below: 0.05, then: [nested] };
  }
  const nestedDef: ProgramDef = active("nested", [{ block: "del.target_enemy", range: 8, effects: [nested] }]);
  const nestedPrice = buildPrice(s.ctx, { augments: {}, programs: [nestedDef] });
  const minExpected = programFloor + Math.floor((baseNukePrice - programFloor) * floor * 0.9);
  assert.ok(nestedPrice >= minExpected, `nested condition collapsed price: ${nestedPrice} < ${minExpected}`);

  // Tautological cnd.distance (below >= delivery range) must give zero discount.
  const tautDef: ProgramDef = active("taut", [
    { block: "del.target_enemy", range: 8, effects: [{ block: "cnd.distance", from: "caster", below: 8, then: [{ block: "dmg.direct", amount: 200, type: "override" }] }] },
  ]);
  assert.equal(buildPrice(s.ctx, { augments: {}, programs: [tautDef] }), baseNukePrice, "tautological cnd.distance gave a discount");

  // Duplicate ancestor condition must give zero additional discount.
  const onceDef: ProgramDef = active("once", [
    { block: "del.target_enemy", range: 8, effects: [{ block: "cnd.facing", relation: "behind", then: [{ block: "dmg.direct", amount: 200, type: "override" }] }] },
  ]);
  const twiceDef: ProgramDef = active("twice", [
    {
      block: "del.target_enemy",
      range: 8,
      effects: [{ block: "cnd.facing", relation: "behind", then: [{ block: "cnd.facing", relation: "behind", then: [{ block: "dmg.direct", amount: 200, type: "override" }] }] }],
    },
  ]);
  assert.equal(
    buildPrice(s.ctx, { augments: {}, programs: [twiceDef] }),
    buildPrice(s.ctx, { augments: {}, programs: [onceDef] }),
    "duplicate ancestor condition double-discounted price",
  );

  // Every valid rch.* source with a real payload must produce strictly positive charge rate (price > programFloor).
  const rechargeSources: Record<string, unknown>[] = [
    { block: "rch.time", seconds: 30 },
    { block: "rch.hit", with: "attack", classes: ["enemyOperative"] },
    { block: "rch.hit", with: "program", classes: ["summon"] },
    { block: "rch.last_hit", classes: ["summon"] },
    { block: "rch.takedown" },
    { block: "rch.damage_taken", amount: 200, classes: ["enemyOperative"] },
    { block: "rch.distance", metres: 20 },
    { block: "rch.still", seconds: 5 },
    { block: "rch.cover", seconds: 5 },
  ];
  for (let idx = 0; idx < rechargeSources.length; idx++) {
    const src = rechargeSources[idx];
    const def: ProgramDef = {
      id: `rch_${idx}`,
      root: {
        block: "act.active",
        charges: { block: "act.charges", max: 1, sources: [src] },
        do: [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }],
      },
    };
    const norm = normaliseBuild(s.ctx.rules, { augments: {}, programs: [def] });
    assert.equal("reason" in norm, false, `source ${JSON.stringify(src)} failed validation: ${"reason" in norm ? norm.errors.join("; ") : ""}`);
    const p = buildPrice(s.ctx, { augments: {}, programs: [def] });
    assert.ok(p > 200, `source ${JSON.stringify(src)} collapsed 500-Override global nuke to ${p} Cr`);
  }
});

// ---- Invariant (c): State-independence of purchase price ----

test("invariant (c): purchase price is completely independent of transient combat state", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  const req: BuildRequest = {
    augments: { weapon: 4, compute: 3, plating: 2 },
    programs: [
      {
        id: "tog",
        root: {
          block: "act.toggle",
          charges: rchTime(4),
          upkeep: { block: "res.cost", energy: 6 },
          while: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 40, seconds: 2 }] }],
        },
      },
      active("bolt", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cnd.hp", who: "target", below: 0.5, then: [{ block: "dmg.direct", amount: { flat: 80, compute: 0.5 } }] }] }]),
    ],
  };

  place(s, a, 10, 20);
  s.world.players[A].credits = 50000;
  const q0 = quoteBuild(s.ctx, s.world, A, req);
  assert.ok(q0.ok, `q0 failed: ${q0.reason} ${q0.errors.join("; ")}`);
  const baseline = q0.price;

  // Mutate transient combat states: low HP, enemy HP, charges, tick, toggle ON vs OFF, position.
  commitBuild(s.ctx, s.world, A, req);
  recharge(s, A);
  cast(s, A, "tog", {}, 2); // toggle ON
  a.hp = Math.max(1, a.maxHp * 0.15);
  b.hp = Math.max(1, b.maxHp * 0.1);
  s.world.tick += 900;
  place(s, a, 10, 20);
  const qToggleOn = quoteBuild(s.ctx, s.world, A, req);
  assert.equal(qToggleOn.price, baseline, "toggle ON and low HP must not change quoted price");

  cast(s, A, "tog", {}, 2); // toggle OFF
  a.hp = a.maxHp;
  programState(s, A, "bolt").charges = 0;
  place(s, a, 10, 20);
  const qToggleOff = quoteBuild(s.ctx, s.world, A, req);
  assert.equal(qToggleOff.price, baseline, "toggle OFF and 0 charges must not change quoted price");
});

// ---- Invariant (e): Per-player tick budget isolation and entity caps ----

test("invariant (e): Seat 0 flood never drops Seat 1 spells and respects hard entity caps", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 43, 20);

  // Seat 0 equips heavy periodic/zone/summon/enclosure spammers (all legal ASTs).
  const floodProgs: ProgramDef[] = [
    {
      id: "flood_zone",
      root: {
        block: "act.passive",
        trigger: {
          block: "trg.periodic",
          seconds: 0.5,
          effects: [{ block: "wld.zone", radius: 6, seconds: 4, interval: 0.25, effects: [{ block: "dmg.direct", amount: 5 }] }],
        },
      },
    },
    {
      id: "flood_pet",
      root: {
        block: "act.passive",
        trigger: {
          block: "trg.periodic",
          seconds: 0.5,
          effects: [{ block: "wld.pet", integrity: 100, amount: 5, attackRange: 4, moveSpeed: 4, aps: 1, seconds: 8, maxActive: 2 }],
        },
      },
    },
    {
      id: "flood_enc",
      root: {
        block: "act.active",
        charges: rchTime(0.5, 5),
        do: [{ block: "wld.enclosure", range: 8, radius: 4, seconds: 4, integrity: 200 }],
      },
    },
  ];
  const oppStrike: ProgramDef = active("opp_strike", [
    { block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] },
    { block: "del.self", effects: [{ block: "def.shield", amount: 100, seconds: 3 }] },
  ]);

  const flood = { augments: {}, programs: floodProgs };
  assert.ok(buildPrice(s.ctx, flood) > 0, "the full flood build has a valid price");
  equip(s, A, floodProgs, {}, true, buildPrice(s.ctx, flood));
  equip(s, B, [oppStrike]);

  // Run several casts of flood_enc while periodic zones & turrets accumulate, then fire Seat 1's spell repeatedly.
  for (let round = 0; round < 5; round++) {
    recharge(s, A);
    submitCommand(s.ctx, s.world, A, { type: "cast", program: "flood_enc", x: b.x, y: b.y });
    run(s, 15);
    const beforeHp = a.hp;
    recharge(s, B);
    cast(s, B, "opp_strike", { target: a }, 1);
    assert.ok(a.hp < beforeHp, `round ${round}: Seat 1's spell was dropped by Seat 0's flood`);
    assert.ok(b.shield > 0, `round ${round}: Seat 1's shield was dropped by Seat 0's flood`);
    a.hp = a.maxHp;
    b.hp = b.maxHp;
  }

  // Verify live summon and zone caps for Seat 0 stayed strictly bounded.
  const seat0Summons = s.world.entities.filter((e) => e.alive && e.isSummon && e.seat === A).length;
  const seat0Zones = s.world.entities.filter((e) => e.alive && e.kind === "zone" && e.seat === A).length;
  assert.ok(seat0Summons <= 12, `Seat 0 summons exceeded per-seat cap: ${seat0Summons}`);
  assert.ok(seat0Zones <= 48, `Seat 0 zones exceeded hard cap: ${seat0Zones}`);
});

// ---- Invariant (f): Validator fuzz — illegal & adversarial ASTs rejected cleanly ----

test("invariant (f): adversarial AST fuzz rejected cleanly without throwing", () => {
  const s = scene();
  // Build an over-deep condition chain (> MAX_TREE_DEPTH = 12).
  let deep: Record<string, unknown> = { block: "dmg.direct", amount: 50 };
  for (let i = 0; i < 16; i++) deep = { block: "cnd.hp", who: "self", below: 0.9, then: [deep] };

  const illegal: [string, ProgramDef][] = [
    ["depth > 12", active("deep", [deep])],
    ["homing speed 1e-6", active("slow_homing", [{ block: "del.target_enemy", range: 10, speed: 1e-6, effects: [{ block: "dmg.direct", amount: 50 }] }])],
    ["homing speed 4.9", active("sub5_homing", [{ block: "del.target_enemy", range: 10, speed: 4.9, effects: [{ block: "dmg.direct", amount: 50 }] }])],
    ["tiny HoT 0.05s", active("tiny_hot", [{ block: "del.self", effects: [{ block: "def.heal", amount: 100, seconds: 0.05 }] }])],
    [
      "summon inside onDeath",
      active("repro", [
        {
          block: "wld.clone",
          integrity: 200,
          damageShare: 0.3,
          seconds: 5,
          onDeath: [{ block: "wld.clone", integrity: 200, damageShare: 0.3, seconds: 5 }],
        },
      ]),
    ],
    ["rch.hit program ownDrone", { id: "bad_rch1", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.hit", with: "program", classes: ["ownDrone"] }] }, do: [{ block: "del.self", effects: [{ block: "def.shield", amount: 50, seconds: 2 }] }] } }],
    ["rch.damage_taken ownDrone", { id: "bad_rch2", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.damage_taken", amount: 200, classes: ["ownDrone"] }] }, do: [{ block: "del.self", effects: [{ block: "def.shield", amount: 50, seconds: 2 }] }] } }],
    ["passive def.revive without act.charges", { id: "bad_rev", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 10, effects: [{ block: "del.self", effects: [{ block: "def.revive", seconds: 10, delay: 1.5, hpPct: 0.7 }] }] } } }],
    [
      "nested aimless del.circle inside trg.periodic",
      {
        id: "aimless",
        root: {
          block: "act.passive",
          trigger: {
            block: "trg.periodic",
            seconds: 4,
            effects: [{ block: "cnd.hp", who: "self", below: 0.9, then: [{ block: "del.circle", range: 8, radius: 2, effects: [{ block: "dmg.direct", amount: 50 }] }] }],
          },
        },
      },
    ],
    ["scale non-object", active("bad_sc1", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.slow", pct: 0.3, seconds: 2, scale: 123 }] }])],
    ["scale unknown stat", active("bad_sc2", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.slow", pct: 0.3, seconds: 2, scale: { pct: { madeUpStat: 0.1 } } }] }])],
    ["scale negative coeff", active("bad_sc3", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.slow", pct: 0.3, seconds: 2, scale: { pct: { compute: -0.01 } } }] }])],
    ["scale over max coeff", active("bad_sc4", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.slow", pct: 0.3, seconds: 2, scale: { pct: { compute: 999 } } }] }])],
    ["scale non-scalable drawback", active("bad_sc5", [{ block: "del.self", effects: [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 10, seconds: 6, scale: { tradeAmount: { compute: 0.1 } } }] }])],
    ["scale circular standing buff", { id: "bad_sc6", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 20, scale: { amount: { weaponPower: 0.1 } } }] }] } }],
    ["buff compute rejected", active("bad_comp", [{ block: "del.self", effects: [{ block: "st.buff", stat: "compute", amount: 50, seconds: 4 }] }])],
  ];

  for (const [label, def] of illegal) {
    const res = normaliseBuild(s.ctx.rules, { augments: {}, programs: [def] });
    assert.ok("reason" in res, `expected illegal AST "${label}" to be rejected`);
    assert.ok(res.errors.length > 0, `expected diagnostic problem for "${label}"`);
  }
});

// ---- Invariant (g): View / fog non-leakage & vis.disguise sweep across all Drone archetypes ----

test("invariant (g): vis.disguise hides real handle, matches Drone archetype stats, and blocks real-alias probes", () => {
  for (const asType of ["melee", "ranged", "siege"] as const) {
    const s = duel();
    const a = operative(s, A);
    const b = operative(s, B);
    place(s, a, 38, 20);
    place(s, b, 44, 20);
    const realAliasA = aliasFor(s, B, a);

    const disguiseProg = active("disg", [{ block: "del.self", effects: [{ block: "vis.disguise", as: asType, seconds: 6 }] }]);
    equip(s, A, [disguiseProg]);
    cast(s, A, "disg", {}, 1);

    const viewB = buildPlayerView(s.ctx, s.world, B);
    assert.equal(viewB.entities.some((e) => e.id === realAliasA), false, `disguise(${asType}) leaked real Operative alias`);

    const fake = viewB.entities.find((e) => e.team === "A" && e.kind === "drone");
    assert.ok(fake, `disguise(${asType}) should appear as a team A drone`);
    const spec = s.ctx.rules.drones.types[asType];
    assert.equal(fake.maxIntegrity, spec.maxHp, `disguise(${asType}) maxIntegrity mismatch`);
    assert.equal(fake.radius, spec.radius, `disguise(${asType}) radius mismatch`);
    assert.equal(fake.moveSpeed, spec.speed * s.ctx.rules.tickRate, `disguise(${asType}) moveSpeed mismatch`);
    assert.equal(fake.attackCharge, 0, `disguise(${asType}) must hide attackCharge as 0`);

    // Probing with the real Operative alias must be rejected with notVisible.
    const attackCmd = submitCommand(s.ctx, s.world, B, { type: "attack", target: realAliasA });
    assert.ok(attackCmd !== null);
    run(s, 3);
    const rej = privateEvents(s, B, "rejected");
    assert.ok(rej.some((ev) => ev.reason === "notVisible"), `disguise(${asType}) allowed target probe via real Operative alias`);
  }

  // Fog / stealth indistinguishability: two worlds where hidden enemy stands at different coordinates (both outside tower true-sight) produce identical enemy views.
  const s1 = duel();
  const s2 = duel();
  for (const sc of [s1, s2]) {
    place(sc, operative(sc, B), 40, 20);
    equip(sc, A, [active("st", [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 4 }] }])]);
  }
  place(s1, operative(s1, A), 33, 20);
  place(s2, operative(s2, A), 36, 20);
  cast(s1, A, "st", {}, 1);
  cast(s2, A, "st", {}, 1);
  const v1 = buildPlayerView(s1.ctx, s1.world, B);
  const v2 = buildPlayerView(s2.ctx, s2.world, B);
  assert.deepEqual(v1.entities, v2.entities, "stealthed enemy position leaked into opponent view");
});

// ---- Invariant (h) & (i): Charge transmutation guard & hashWorld completeness ----

test("invariant (h, i): charge scaling prevents transmutation and hashWorld covers Wave 5-8 fields", () => {
  const s = scene();
  const p = s.world.players[0];
  p.credits = 1000000;

  // Same skeleton upgrade: 50 dmg -> 500 dmg must scale banked charges down so charge value never inflates.
  const small: ProgramDef = active("beam", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }], { charges: rchTime(15, 2) });
  const big: ProgramDef = active("beam", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }], { charges: rchTime(15, 2) });
  const pSmall = buildPrice(s.ctx, { augments: {}, programs: [small] });
  const pBig = buildPrice(s.ctx, { augments: {}, programs: [big] });

  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [small] }).ok, true);
  const ps1 = programState(s, 0, "beam");
  ps1.charges = 2;
  ps1.fill = 0;

  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [big] }).ok, true);
  const ps2 = programState(s, 0, "beam");
  const afterProgress = ps2.charges + ps2.fill;
  assert.ok(afterProgress * pBig <= 2 * pSmall + 1e-6, `charge transmutation amplified value: ${afterProgress} * ${pBig} > 2 * ${pSmall}`);

  // Structural swap under the same id must reset charges and fill to 0.
  const swapped: ProgramDef = active("beam", [{ block: "del.global", side: "enemy", effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }], { charges: rchTime(15, 2) });
  ps2.charges = 2;
  ps2.fill = 0;
  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [swapped] }).ok, true);
  const ps3 = programState(s, 0, "beam");
  assert.equal(ps3.charges, 0, "structural swap must reset charges to 0");
  assert.equal(ps3.fill, 0, "structural swap must reset fill to 0");

  // hashWorld completeness sweep across Wave 5-8 fields.
  const h0 = hashWorld(s.world);
  const op = operative(s, 0);

  const checkHashChange = (label: string, mutate: () => void, revert: () => void): void => {
    mutate();
    const h1 = hashWorld(s.world);
    revert();
    assert.notEqual(h1, h0, `hashWorld failed to detect mutation of ${label}`);
  };

  checkHashChange("entity.stealth", () => { op.stealth = 1; }, () => { op.stealth = 0; });
  checkHashChange("entity.stealthRadius", () => { op.stealthRadius = 5; }, () => { op.stealthRadius = 0; });
  checkHashChange("entity.trueSight", () => { op.trueSight = 8; }, () => { op.trueSight = 0; });
  checkHashChange("entity.disguise", () => { op.disguise = "melee"; }, () => { op.disguise = ""; });
  checkHashChange("entity.disguiseAlias", () => { op.disguiseAlias[1] = 999; }, () => { op.disguiseAlias[1] = 0; });
  checkHashChange("entity.prot", () => { op.prot = 1; }, () => { op.prot = 0; });
  checkHashChange("entity.cc", () => { op.cc = 1; }, () => { op.cc = 0; });
  checkHashChange("entity.dmgRedPct", () => { op.dmgRedPct = 0.4; }, () => { op.dmgRedPct = 0; });
  checkHashChange("entity.dmgRedFlat", () => { op.dmgRedFlat = 30; }, () => { op.dmgRedFlat = 0; });
  checkHashChange("entity.hpFloor", () => { op.hpFloor = 0.1; }, () => { op.hpFloor = 0; });
  checkHashChange("entity.healCut", () => { op.healCut = 0.5; }, () => { op.healCut = 0; });
  checkHashChange("entity.isSummon", () => { op.isSummon = true; }, () => { op.isSummon = false; });
  checkHashChange("entity.terrainPass", () => { op.terrainPass = true; }, () => { op.terrainPass = false; });
});

// ---- Sharpened Invariant (g): Fog-of-war, automatic targeting, bound objects, illusions, attackCharge, intra-tick vision ----

test("invariant (g): automatic targeting (split/chain/bounce), bound objects, illusions, attackCharge, and intra-tick relocations never leak private state", () => {
  // 1. Auto-targeting (del.split, del.chain, hit.bounce) never acquires a stealthed enemy next to a visible target.
  const mkAutoWorld = (withStealthedEnemy: boolean) => {
    const s = duel(5);
    const a = operative(s, A);
    const b = operative(s, B);
    const b2 = operative(s, 3);
    place(s, a, 43, 20);
    place(s, b, 46, 20);
    place(s, b2, 70, 20); // start in fog so casting stealth is unseen
    const split: ProgramDef = {
      id: "split",
      root: {
        block: "act.passive",
        trigger: { block: "trg.on_attack_hit", affects: ["operative", "drone"], effects: [{ block: "del.split", count: 2, spread: 8, share: 0.6, speed: 0, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }] },
      },
    };
    const chain = active("chain", [{ block: "del.target_enemy", range: 10, effects: [{ block: "del.chain", jumps: 2, jumpRange: 8, falloff: 1, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }] }]);
    const bounce = active("bounce", [{ block: "del.line", range: 12, width: 1, speed: 30, hit: { block: "hit.bounce", bounces: 2, bounceRange: 8, falloff: 1 }, onHit: [{ block: "dmg.direct", amount: 80, type: "override" }] }]);
    equip(s, A, [split, chain, bounce]);
    equip(s, 3, [active("st", [{ block: "vis.stealth", seconds: 6 }])]);
    if (withStealthedEnemy) {
      cast(s, 3, "st", {}, 1);
      place(s, b2, 47.5, 20);
    } else {
      run(s, 4);
    }
    orderAttack(s, A, b);
    run(s, 2);
    cast(s, A, "chain", { target: b }, 2);
    cast(s, A, "bounce", { x: 50, y: 20 }, 6);
    return { s, b2 };
  };
  const noStealth = mkAutoWorld(false);
  const withStealth = mkAutoWorld(true);
  assert.equal(withStealth.b2.hp, withStealth.b2.maxHp, "stealthed enemy took zero damage from split/chain/bounce");
  assert.equal(
    JSON.stringify(buildPlayerView(noStealth.s.ctx, noStealth.s.world, A)),
    JSON.stringify(buildPlayerView(withStealth.s.ctx, withStealth.s.world, A)),
    "stealthed enemy nearby produced byte-identical attacker PlayerView",
  );

  // 2. Following wld.zone + orbiting wld.sensor stay hidden with stealthed owner and never advance enemy alias counter.
  const mkBoundWorld = (withAuraOwner: boolean) => {
    const s = duel(5);
    const a = operative(s, A);
    const b = operative(s, B);
    place(s, a, 43, 20);
    place(s, b, 68, 20);
    const aura: ProgramDef = {
      id: "aura",
      root: {
        block: "act.passive",
        standing: [
          { block: "wld.zone", radius: 4, seconds: 1, interval: 1, follow: true, side: "enemy", effects: [{ block: "cc.slow", pct: 0.1, seconds: 1 }] },
          { block: "wld.sensor", count: 2, vision: 6, distance: 2, integrity: 100, speed: 8, orbitSeconds: 6 },
        ],
      },
    };
    equip(s, B, [aura, active("st", [{ block: "vis.stealth", seconds: 6 }])]);
    cast(s, B, "st", {}, 1);
    if (withAuraOwner) place(s, b, 46, 20);
    run(s, 2);
    // Spawn a visible Drone afterwards — its alias for team A must NOT shift due to hidden enemy zones/sensors!
    createDrone(s.ctx, s.world, 1, 0, "melee", 45, 20);
    run(s, 2);
    return s;
  };
  const boundA = mkBoundWorld(false);
  const boundB = mkBoundWorld(true);
  assert.equal(
    JSON.stringify(buildPlayerView(boundA.ctx, boundA.world, A)),
    JSON.stringify(buildPlayerView(boundB.ctx, boundB.world, A)),
    "stealthed enemy following zones/sensors must not appear or perturb alias counter",
  );

  // 3. attackCharge exposes partial fill only to own team and strictly binary 0|1 to enemies.
  const sc = duel(6);
  const oa = operative(sc, A);
  const ob = operative(sc, B);
  place(sc, oa, 38, 20);
  place(sc, ob, 44, 20);
  const arc: ProgramDef = {
    id: "arc",
    root: {
      block: "act.passive",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.distance", metres: 10 }] },
      trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 50, type: "override" }] },
    },
  };
  equip(sc, A, [arc], {}, false);
  const ps = programState(sc, A, "arc");
  ps.charges = 0;
  ps.fill = 0.6;
  const ownView = buildPlayerView(sc.ctx, sc.world, A).entities.find((e) => e.seat === A);
  const foeView = buildPlayerView(sc.ctx, sc.world, B).entities.find((e) => e.seat === A);
  assert.ok(ownView && Math.abs(ownView.attackCharge - 0.6) < 0.01, "own team sees partial fill");
  assert.equal(foeView?.attackCharge, 0, "enemy sees 0 while attack passive is unprimed");
  ps.charges = 1;
  ps.fill = 0;
  assert.equal(buildPlayerView(sc.ctx, sc.world, B).entities.find((e) => e.seat === A)?.attackCharge, 1, "enemy sees 1 once primed");

  // 4. Intra-tick def.rewind into fog emits zero heal events to the enemy team.
  const sr = duel(6);
  const ra = operative(sr, A);
  const rb = operative(sr, B);
  place(sr, ra, 15, 20); // in fog from rb at x=50
  place(sr, rb, 50, 20);
  equip(sr, A, [active("rew", [{ block: "def.rewind", seconds: 2, keepHigherHp: true }])]);
  run(sr, 65);
  place(sr, ra, 45, 20); // step into B's vision
  ra.hp = 150;
  run(sr, 2);
  cast(sr, A, "rew", {}, 1);
  const foeEvents = buildPlayerView(sr.ctx, sr.world, B).events;
  assert.equal(foeEvents.some((ev) => ev.type === "heal"), false, "def.rewind into fog leaked heal event to enemy");
});

// ---- Invariant (h): Exhaustive field-by-field perturbation sweep of hashWorld ----

test("invariant (h): hashWorld detects single-field perturbations across entities, history, objects, statuses, queues, and player state", () => {
  const s = duel(6);
  const a = operative(s, A);
  const b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  const progs: ProgramDef[] = [
    active("shot", [{ block: "del.line", range: 20, width: 1, speed: 12, hit: { block: "hit.bounce", bounces: 2, bounceRange: 6, falloff: 0.8 }, onHit: [{ block: "dmg.direct", amount: 20 }] }]),
    active("homing", [{ block: "del.target_enemy", range: 15, speed: 8, effects: [{ block: "dmg.direct", amount: 20 }] }]),
    active("gate", [{ block: "mob.portal", range: 10, radius: 1.5, seconds: 10, twoWay: true, bothTeams: false }]),
    active("orb", [{ block: "wld.pickup", range: 8, radius: 1.2, seconds: 10, who: "ally", onPickup: [{ block: "def.heal", amount: 20 }] }]),
    active("eye", [{ block: "vis.remote_view", range: 10, vision: 8, seconds: 15, integrity: 100, maxActive: 1 }]),
    active("cln", [{ block: "wld.clone", damageShare: 0.4, damageTakenMul: 2, integrity: 300, seconds: 10 }]),
    active("delay", [{ block: "del.delay", seconds: 2, then: [{ block: "def.shield", amount: 50, seconds: 2 }] }]),
    active("wind", [{ block: "def.shield", amount: 40, seconds: 2 }], { castTime: 1 }),
    { id: "sens", root: { block: "act.passive", standing: [{ block: "wld.sensor", count: 1, vision: 8, distance: 3, integrity: 100, speed: 8, orbitSeconds: 6 }] } },
    active("hex", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cc.slow", pct: 0.3, seconds: 5 }, { block: "stk.stack", key: "m", on: "target", op: "add", add: 1, max: 5, seconds: 5 }] }]),
  ];
  equip(s, A, progs);
  run(s, 65); // populate multiple 0.5 s history snapshots (4+ entries = 16+ floats)
  cast(s, A, "gate", { x: 35, y: 20 }, 1);
  cast(s, A, "orb", { x: 41, y: 20 }, 1);
  cast(s, A, "eye", { x: 42, y: 16 }, 1);
  cast(s, A, "cln", {}, 1);
  cast(s, A, "delay", {}, 1);
  cast(s, A, "hex", { target: b }, 1);
  cast(s, A, "shot", { x: 15, y: 20 }, 1);
  cast(s, A, "homing", { target: b }, 0);
  run(s, 1);
  cast(s, A, "wind", {}, 0); // leaves player.casting non-null while homing & shot are in flight
  run(s, 1);

  const w = s.world;
  const base = hashWorld(w);
  const check = (label: string, mutate: () => void, revert: () => void): void => {
    mutate();
    const after = hashWorld(w);
    revert();
    assert.notEqual(after, base, `hashWorld missed perturbation of ${label}`);
  };

  // Multi-entry history perturbation (not only the latest entry).
  assert.ok(a.history.length >= 16, "history populated");
  const oldHist0 = a.history[0];
  check("entity.history[0]", () => { a.history[0] += 1; }, () => { a.history[0] = oldHist0; });
  const oldHistMid = a.history[5];
  check("entity.history[mid]", () => { a.history[5] += 0.5; }, () => { a.history[5] = oldHistMid; });

  // Disguise string distinction ("melee" vs "siege").
  a.disguise = "melee";
  const hMelee = hashWorld(w);
  a.disguise = "siege";
  const hSiege = hashWorld(w);
  a.disguise = "";
  assert.notEqual(hMelee, hSiege, 'hashWorld must distinguish disguise "melee" vs "siege"');

  // Objects: shot, homing, portal zone, pickup zone, ward, summon, sensor.
  const shotE = w.entities.find((e) => e.obj?.type === "shot");
  assert.ok(shotE && shotE.obj?.type === "shot", "live shot present");
  check("shot.bouncesLeft", () => { if (shotE.obj?.type === "shot") shotE.obj.bouncesLeft = 9; }, () => { if (shotE.obj?.type === "shot") shotE.obj.bouncesLeft = 2; });

  const homingE = w.entities.find((e) => e.obj?.type === "homing");
  assert.ok(homingE && homingE.obj?.type === "homing", "live homing present");
  const hUntil = homingE.obj.until;
  check("homing.until", () => { if (homingE.obj?.type === "homing") homingE.obj.until = hUntil + 5; }, () => { if (homingE.obj?.type === "homing") homingE.obj.until = hUntil; });

  const portalE = w.entities.find((e) => e.obj?.type === "zone" && e.obj.mode === "portal");
  assert.ok(portalE && portalE.obj?.type === "zone", "live portal present");
  const oldDestX = portalE.obj.destX!;
  check("portal.destX", () => { if (portalE.obj?.type === "zone") portalE.obj.destX = oldDestX + 3; }, () => { if (portalE.obj?.type === "zone") portalE.obj.destX = oldDestX; });
  const oldBoth = portalE.obj.bothTeams;
  check("portal.bothTeams", () => { if (portalE.obj?.type === "zone") portalE.obj.bothTeams = !oldBoth; }, () => { if (portalE.obj?.type === "zone") portalE.obj.bothTeams = oldBoth; });

  const pickupE = w.entities.find((e) => e.obj?.type === "zone" && e.obj.mode === "pickup");
  assert.ok(pickupE && pickupE.obj?.type === "zone", "live pickup present");
  check("pickup.pickupWho", () => { if (pickupE.obj?.type === "zone") pickupE.obj.pickupWho = "any"; }, () => { if (pickupE.obj?.type === "zone") pickupE.obj.pickupWho = "ally"; });

  const wardE = w.entities.find((e) => e.obj?.type === "ward");
  assert.ok(wardE && wardE.obj?.type === "ward", "live ward present");
  const wUntil = wardE.obj.until;
  check("ward.until", () => { if (wardE.obj?.type === "ward") wardE.obj.until = wUntil + 10; }, () => { if (wardE.obj?.type === "ward") wardE.obj.until = wUntil; });

  const cloneE = w.entities.find((e) => e.obj?.type === "summon" && e.obj.role === "clone");
  assert.ok(cloneE && cloneE.obj?.type === "summon", "live clone present");
  check("summon.damageTakenMul", () => { if (cloneE.obj?.type === "summon") cloneE.obj.damageTakenMul = 3; }, () => { if (cloneE.obj?.type === "summon") cloneE.obj.damageTakenMul = 2; });

  const sensE = w.entities.find((e) => e.obj?.type === "sensor");
  assert.ok(sensE && sensE.obj?.type === "sensor", "live sensor present");
  const oldPhase = sensE.obj.phase;
  check("sensor.phase", () => { if (sensE.obj?.type === "sensor") sensE.obj.phase = oldPhase + 15; }, () => { if (sensE.obj?.type === "sensor") sensE.obj.phase = oldPhase; });

  // Status kind collision pairs ("stun" vs "slow", "sleep" vs "stack" vs "stick", "blind" vs "break") and anchors.
  const slowSt = w.statuses.find((st) => st.kind === "slow");
  assert.ok(slowSt, "slow status present");
  check('status.kind ("slow" vs "stun")', () => { slowSt.kind = "stun"; }, () => { slowSt.kind = "slow"; });
  check('status.kind ("slow" vs "sleep")', () => { slowSt.kind = "sleep"; }, () => { slowSt.kind = "slow"; });
  const hSleep = (() => { slowSt.kind = "sleep"; const h = hashWorld(w); slowSt.kind = "slow"; return h; })();
  const hStick = (() => { slowSt.kind = "stick"; const h = hashWorld(w); slowSt.kind = "slow"; return h; })();
  assert.notEqual(hSleep, hStick, 'hashWorld must distinguish "sleep" vs "stick"');
  check("status.ax", () => { slowSt.ax = 12.5; }, () => { slowSt.ax = undefined; });
  check("status.anchorId", () => { slowSt.anchorId = 77; }, () => { slowSt.anchorId = undefined; });
  const oldKey = slowSt.key;
  check("status.key", () => { slowSt.key = oldKey + "_x"; }, () => { slowSt.key = oldKey; });

  // fxDelayed & fxQueue separation and FxCtx fields.
  assert.ok(w.fxDelayed.length > 0, "delayed event present");
  const ev = w.fxDelayed[0];
  const oldEvX = ev.c.x;
  check("fxDelayed[0].c.x", () => { ev.c.x = oldEvX + 4; }, () => { ev.c.x = oldEvX; });
  check("fxDelayed vs fxQueue", () => { w.fxQueue.push(w.fxDelayed.pop()!); }, () => { w.fxDelayed.push(w.fxQueue.pop()!); });

  // Player casting & Program runtime state.
  const p0 = w.players[A];
  assert.ok(p0.casting !== null, "casting present");
  const oldEnd = p0.casting.endTick;
  check("player.casting.endTick", () => { p0.casting!.endTick = oldEnd + 3; }, () => { p0.casting!.endTick = oldEnd; });
  const ps0 = p0.programs[0];
  const oldFill = ps0.fill;
  check("player.programs[0].fill", () => { ps0.fill = 0.77; }, () => { ps0.fill = oldFill; });
  const oldPrice = p0.price;
  check("player.price", () => { p0.price = oldPrice + 100; }, () => { p0.price = oldPrice; });

  // Six Turn 6 body stats + deterministic crit accumulator on Entity.
  const oldCrit = a.critChance;
  check("entity.critChance", () => { a.critChance = 0.25; }, () => { a.critChance = oldCrit; });
  const oldCritAcc = a.critAcc;
  check("entity.critAcc", () => { a.critAcc = 0.5; }, () => { a.critAcc = oldCritAcc; });
  const oldBaseLs = a.baseLifesteal;
  check("entity.baseLifesteal", () => { a.baseLifesteal = 0.1; }, () => { a.baseLifesteal = oldBaseLs; });
  const oldKPen = a.kineticPen;
  check("entity.kineticPen", () => { a.kineticPen = 0.15; }, () => { a.kineticPen = oldKPen; });
  const oldTPen = a.techPen;
  check("entity.techPen", () => { a.techPen = 0.15; }, () => { a.techPen = oldTPen; });
  const oldHpPow = a.healPower;
  check("entity.healPower", () => { a.healPower = 0.2; }, () => { a.healPower = oldHpPow; });
  const oldRH = a.baseRechargeHaste;
  check("entity.baseRechargeHaste", () => { a.baseRechargeHaste = 0.2; }, () => { a.baseRechargeHaste = oldRH; });

  // Signal Copy (lastSeenCast, copy) & post-use sell locks (usedLocks) on Player.
  const sampleProg = p0.programs[0].prog;
  check("player.lastSeenCast[1]", () => { p0.lastSeenCast[1] = sampleProg; }, () => { p0.lastSeenCast[1] = undefined; });
  check("player.usedLocks", () => { p0.usedLocks.push({ prog: sampleProg, until: w.tick + 100, augments: {} }); }, () => { p0.usedLocks.length = 0; });
  check("player.copy", () => {
    p0.copy = {
      source: sampleProg,
      rawProg: sampleProg,
      budget: 450,
      state: { prog: sampleProg, charges: 1, fill: 0, stage: 0, recastUntil: 0, live: null, procAcc: 0, nth: 0, nextPeriodic: 0, granted: true },
      until: w.tick + 120,
    };
  }, () => { p0.copy = undefined; });
});

// ---- Invariant (i): Spec exclusion enforcement across registry and full catalogue ----

test("invariant (i): spec-excluded mechanics are unreachable from registry and catalogue", () => {
  const s = scene();
  const rules = s.ctx.rules.programs;

  // 1. No permanent cover-piercing body sight (vis.true_sight in standing, toggle, or self-overlapping periodic).
  const badTrueSights: ProgramDef[] = [
    { id: "ts1", root: { block: "act.passive", standing: [{ block: "vis.true_sight", radius: 10, seconds: 5 }] } },
    { id: "ts2", root: { block: "act.toggle", while: [{ block: "vis.true_sight", radius: 10, seconds: 5 }] } },
    { id: "ts3", root: { block: "act.passive", standing: [{ block: "wld.zone", radius: 4, follow: true, side: "ally", seconds: 1, interval: 1, effects: [{ block: "vis.true_sight", radius: 10, seconds: 5 }] }] } },
    { id: "ts4", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 4, effects: [{ block: "vis.true_sight", radius: 10, seconds: 4 }] } } },
    { id: "ts5", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 10, effects: [{ block: "vis.true_sight", radius: 10, seconds: 4, scale: { seconds: { compute: 0.01 } } }] } } },
  ];
  for (const def of badTrueSights) {
    assert.equal(compileProgram(def, BLOCKS, rules).program, null, `${def.id} must be rejected`);
  }
  // Walk scanner starter in catalogue: cannot switch to standing or toggle.
  const pc = s.ctx.pricing;
  const empty: BuildRequest = { augments: {}, programs: [] };
  const addScan = findStep(pc, empty, "add:scanner", DEFAULT_CATALOGUE);
  assert.ok(addScan);
  assert.equal(findStep(pc, addScan.build, "prog:scanner:root:act:act.passive.standing", DEFAULT_CATALOGUE), null, "scanner cannot switch to standing");
  assert.equal(findStep(pc, addScan.build, "prog:scanner:root:act:act.toggle", DEFAULT_CATALOGUE), null, "scanner cannot switch to toggle");

  // 2. Pit boss Wrecker and Relay remain immune to camp command, charm, fear, taunt, and swap (while camp monsters are bounded-controllable).
  const ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const world = createWorld(ctx, 42);
  const wrecker = world.entities.find((e) => e.id === world.wrecker.entityId);
  assert.ok(wrecker, "pit Wrecker exists on District");
  wrecker.alive = true;
  wrecker.hp = wrecker.maxHp;
  const op0 = world.entities.find((e) => e.id === world.players[0].entityId)!;
  world.players[0].credits = 1000000;
  const bossTests: ProgramDef[] = [
    active("ch", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.charm", seconds: 3 }] }]),
    active("fe", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.fear", seconds: 3 }] }]),
    active("ta", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.taunt", seconds: 3 }] }]),
    active("sw", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "mob.swap" }] }]),
    active("cm", [{ block: "del.target_enemy", range: 12, affects: ["neutral"], effects: [{ block: "msc.neutral_interaction", seconds: 6 }] }]),
  ];
  assert.equal(commitBuild(ctx, world, 0, { augments: {}, programs: bossTests }).ok, true);
  for (const ps of world.players[0].programs) ps.charges = 1;
  op0.x = wrecker.x - 4;
  op0.y = wrecker.y;
  step(ctx, world);
  const wx0 = wrecker.x;
  const wy0 = wrecker.y;
  for (const id of ["ch", "fe", "ta", "sw", "cm"]) {
    submitCommand(ctx, world, 0, { type: "cast", program: id, target: wrecker.alias[0] });
    for (let i = 0; i < 6; i++) step(ctx, world);
  }
  assert.equal(wrecker.cc, 0, "pit boss Wrecker immune to charm/fear/taunt");
  assert.equal(wrecker.team, 2, "pit boss Wrecker immune to commandeer");
  assert.ok(Math.abs(wrecker.x - wx0) < 0.01 && Math.abs(wrecker.y - wy0) < 0.01, "pit boss Wrecker unmoved by swap/charm/fear/taunt");

  // 3. No Credit-creating blocks in the registry; chassis never shrinks below 0.5 m.
  assert.equal(BLOCKS["msc.credits"], undefined, "credit generation excluded");
  assert.ok(s.ctx.rules.augments.chassis.perLevel > 0, "chassis only grows");
  assert.ok(s.ctx.rules.operative.radius >= 0.5, "base body radius >= 0.5 m");
});

// ---- Invariant (j): 8-player bounded entity growth soak across all entity-spawning blocks ----

test("invariant (j): 8-player spam across all entity-spawning blocks stays bounded and spatial index retains zero removed entities", () => {
  const ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const world = createWorld(ctx, 2026);
  const spawners: ProgramDef[] = [
    active("line", [{ block: "del.line", range: 30, width: 1, speed: 6, onHit: [{ block: "dmg.direct", amount: 5 }] }], { charges: rchTime(0.5) }),
    active("hom", [{ block: "del.target_enemy", range: 20, speed: 5, effects: [{ block: "dmg.direct", amount: 5 }] }], { charges: rchTime(0.5) }),
    active("wall", [{ block: "wld.wall", range: 10, width: 6, seconds: 6, integrity: 0 }], { charges: rchTime(0.5) }),
    active("cage", [{ block: "wld.enclosure", range: 10, radius: 3, seconds: 6, integrity: 0 }], { charges: rchTime(0.5) }),
    active("dec", [{ block: "wld.decoy", distance: 6, seconds: 6, integrity: 100 }], { charges: rchTime(0.5) }),
    active("tur", [{ block: "wld.turret", range: 6, attackRange: 6, integrity: 100, amount: 10, aps: 1, seconds: 10, maxActive: 3 }], { charges: rchTime(0.5) }),
    active("smk", [{ block: "wld.smoke", range: 10, radius: 3, seconds: 6 }], { charges: rchTime(0.5) }),
    active("br", [{ block: "ter.brush", range: 10, radius: 2, seconds: 10, maxActive: 3 }], { charges: rchTime(0.5) }),
    active("eye", [{ block: "vis.remote_view", range: 10, vision: 8, seconds: 10, integrity: 100, maxActive: 4 }], { charges: rchTime(0.5) }),
    active("bar", [{ block: "def.projectile_block", range: 6, radius: 2, seconds: 5, integrity: 0 }], { charges: rchTime(0.5) }),
    active("dly", [{ block: "del.delay", seconds: 3, repeat: 4, interval: 0.5, then: [{ block: "def.shield", amount: 20, seconds: 1 }] }], { charges: rchTime(0.5) }),
    { id: "sns", root: { block: "act.passive", standing: [{ block: "wld.sensor", count: 4, vision: 6, distance: 2, integrity: 100, speed: 8, orbitSeconds: 6 }] } },
  ];
  for (let seat = 0; seat < world.players.length; seat++) {
    const build = { augments: {}, programs: spawners };
    world.players[seat].credits = buildPrice(ctx, build);
    const commit = commitBuild(ctx, world, seat, build);
    assert.ok(commit.ok, `seat ${seat} spawners refused (${commit.reason}): ${commit.errors.join(" | ")}`);
    const op = world.entities.find((e) => e.id === world.players[seat].entityId)!;
    op.x = seat < 4 ? 75 + seat * 2 : 90 + (seat - 4) * 2;
    op.y = 41;
  }
  let peakEntities = 0;
  for (let t = 0; t < 180; t++) {
    if (t % 3 === 0) {
      const idx = (t / 3) % (spawners.length - 1);
      const id = spawners[idx].id;
      for (let seat = 0; seat < world.players.length; seat++) {
        const foe = world.entities.find((e) => e.id === world.players[seat < 4 ? 4 : 0].entityId)!;
        const cmd = id === "hom"
          ? { type: "cast" as const, program: id, target: foe.alias[seat < 4 ? 0 : 1] }
          : { type: "cast" as const, program: id, x: foe.x, y: foe.y };
        submitCommand(ctx, world, seat, cmd);
      }
    }
    step(ctx, world);
    if (world.entities.length > peakEntities) peakEntities = world.entities.length;
    // Per-seat hard caps hold at every tick.
    const projCount = world.entities.filter((e) => e.kind === "projectile" && !e.removed && e.obj !== null).length;
    const summonCount = world.entities.filter((e) => e.isSummon && e.alive && !e.removed).length;
    const nonStandingZones = world.entities.filter((e) => e.kind === "zone" && !e.removed && e.obj?.type === "zone" && !e.obj.exec.standing).length;
    assert.ok(projCount <= world.players.length * MAX_PROJECTILES_PER_SEAT, `projectiles capped: ${projCount}`);
    assert.ok(summonCount <= world.players.length * MAX_SUMMONS_PER_SEAT, `summons capped: ${summonCount}`);
    assert.ok(nonStandingZones <= world.players.length * (MAX_ZONES_PER_SEAT + 12), `zones bounded: ${nonStandingZones}`);
    assert.ok(world.fxDelayed.length <= world.players.length * MAX_DELAYED_PER_SEAT, `delayed queue bounded: ${world.fxDelayed.length}`);
  }
  assert.ok(peakEntities < 600, `8-player spam peak entities strictly bounded: ${peakEntities}`);
  // Let all finite spawns expire and verify zero removed entities remain pinned in spatial buckets.
  for (let t = 0; t < 480; t++) step(ctx, world);
  let stalePinned = 0;
  for (const bucket of world.spatial.buckets) {
    for (const e of bucket) if (e && e.removed) stalePinned++;
  }
  assert.equal(stalePinned, 0, "spatial index must not retain references to removed entities");
});

// ---- Invariant (k): 24-Program buildCatalogue, findStep, and quoteBuild latency + parity ----

test("invariant (k): 24-Program buildCatalogue, findStep, and quoteBuild stay fast and price-identical", () => {
  const s = scene();
  s.world.players[0].credits = 10_000_000;
  const pc = s.ctx.pricing;
  const deep: BuildRequest = {
    augments: { weapon: 5, compute: 5, integrity: 5 },
    programs: DEFAULT_CATALOGUE.programs.slice(0, 24).map((p) => p.def),
  };
  // Warm up JIT twice so cold-compile variance does not skew parallel test runs.
  buildCatalogue(pc, deep, DEFAULT_CATALOGUE);
  buildCatalogue(pc, deep, DEFAULT_CATALOGUE);
  const t0 = Date.now();
  const cat = buildCatalogue(pc, deep, DEFAULT_CATALOGUE);
  const catMs = Date.now() - t0;

  const t1 = Date.now();
  const stepHit = findStep(pc, deep, "stat:weapon:up", DEFAULT_CATALOGUE);
  const findMs = Date.now() - t1;

  const t2 = Date.now();
  const q = quoteBuild(s.ctx, s.world, 0, deep);
  const quoteMs = Date.now() - t2;

  assert.ok(stepHit !== null, "findStep locates stat:weapon:up");
  assert.equal(q.ok, true, "24-Program build quotes cleanly");
  assert.ok(catMs < 600, `24-Program buildCatalogue within budget: ${catMs.toFixed(1)} ms`);
  assert.ok(findMs < 50, `24-Program findStep within budget: ${findMs.toFixed(1)} ms`);
  assert.ok(quoteMs < 50, `24-Program quoteBuild within budget: ${quoteMs.toFixed(1)} ms`);

  // Verify exact price parity between incremental buildCatalogue (including fast-path universal scaling steps) and standalone buildPrice.
  const sampled = [
    cat.stats[0].up!,
    ...cat.programs.slice(0, 6).flatMap((p) => p.steps.slice(0, 2)),
    ...cat.programs.slice(0, 6).flatMap((p) => p.steps.filter((st) => st.kind === "scaling").slice(0, 2)),
  ];
  for (const st of sampled) {
    assert.equal(st.price, buildPrice(s.ctx, st.build), `incremental price parity for ${st.id}`);
  }
});

// ---- Compound displacement & signature interaction fuzz ----

test("simultaneous carry_ally, swap, banish, enclosure, rewind, revive, portal, and terrain_pass near walls stay finite, bounded, and deterministic", () => {
  const runTrial = (seed: number): string => {
    const rng = mulberry32(seed);
    const s = scene();
    const ops = [0, 1, 2, 3].map((seat) => operative(s, seat));
    const kit: ProgramDef[] = [
      active("carry", [{ block: "del.target_ally", range: 14, includeSelf: false, effects: [{ block: "mob.carry_ally", speed: 40 }] }]),
      active("swap", [{ block: "del.target_enemy", range: 14, effects: [{ block: "mob.swap" }] }]),
      active("banish", [{ block: "del.target_enemy", range: 14, effects: [{ block: "cc.banish", seconds: 1 }] }]),
      active("cage", [{ block: "wld.enclosure", range: 12, radius: 2.5, seconds: 2, integrity: 0 }]),
      active("rewind", [{ block: "def.rewind", seconds: 1.5, keepHigherHp: true }]),
      active("revive", [{ block: "def.revive", seconds: 3, delay: 1.5, hpPct: 0.5 }]),
      active("portal", [{ block: "mob.portal", range: 12, radius: 1.5, seconds: 4, twoWay: true, bothTeams: true }]),
      active("phase", [{ block: "mob.terrain_pass", seconds: 1.5 }]),
      active("push", [{ block: "del.nova", radius: 6, effects: [{ block: "cc.knockback", distance: 6, speed: 40 }, { block: "dmg.direct", amount: 900, type: "override" }] }]),
    ];
    for (let seat = 0; seat < 4; seat++) {
      equip(s, seat, kit);
      // Place near the top lane wall (y ~ 14.5) so wall/boundary collisions happen on every trial.
      place(s, ops[seat], 36 + seat * 2.5, 15.2 + (seat % 2) * 1.2);
    }
    run(s, 35); // build rewind history
    const ids = kit.map((k) => k.id);
    for (let burst = 0; burst < 4; burst++) {
      for (let seat = 0; seat < 4; seat++) {
        recharge(s, seat);
        const progId = pick(rng, ids);
        const ally = ops[seat < 2 ? 1 - seat : 5 - seat];
        const foe = ops[seat < 2 ? 2 + (seat % 2) : seat % 2];
        const team = seat < 2 ? 0 : 1;
        const aimX = 35 + rng() * 14;
        const aimY = 12 + rng() * 10;
        if (progId === "carry") submitCommand(s.ctx, s.world, seat, { type: "cast", program: progId, target: ally.alias[team] });
        else if (progId === "swap" || progId === "banish") submitCommand(s.ctx, s.world, seat, { type: "cast", program: progId, target: foe.alias[team] });
        else submitCommand(s.ctx, s.world, seat, { type: "cast", program: progId, x: aimX, y: aimY });
      }
      run(s, 15);
      for (const op of ops) {
        assert.ok(Number.isFinite(op.x) && Number.isFinite(op.y) && Number.isFinite(op.hp), `finite state for seat ${op.seat}`);
        assert.ok(op.x >= 0 && op.x <= s.ctx.grid.width && op.y >= 0 && op.y <= s.ctx.grid.height, `in map bounds for seat ${op.seat}`);
      }
    }
    // After all terrain_pass & displacements settle, every alive Operative must stand on legal nav ground.
    run(s, 75);
    for (const op of ops) {
      if (op.alive) assert.equal(isNav(s.ctx.grid, op.x, op.y, op.radius), true, `seat ${op.seat} settled on valid nav ground`);
    }
    return hashWorld(s.world);
  };

  for (let seed = 101; seed <= 120; seed++) {
    const h1 = runTrial(seed);
    const h2 = runTrial(seed);
    assert.equal(h1, h2, `compound displacement fuzz seed ${seed} must be 100% deterministic`);
  }
});
