// Tests for del.split: extra homing bolts around the primary hit target, proc coefficient rule and pricing.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../../src/index.ts";
import { createDrone } from "../../src/index.ts";
import { operative, orderAttack, place, run } from "../helpers.ts";
import { A, B, duel, equip, total } from "../programs.ts";

const splitFire = (count = 2, spread = 4, share = 0.5, proc = 0, extra: Record<string, unknown> = {}): ProgramDef => ({
  id: "split",
  proc,
  root: {
    block: "act.passive",
    trigger: {
      block: "trg.on_attack_hit",
      chain: 0,
      affects: ["operative", "drone", "neutral"],
      effects: [
        {
          block: "del.split",
          count,
          spread,
          share,
          speed: 0,
          affects: ["operative", "drone", "neutral"],
          effects: [{ block: "dmg.direct", type: "kinetic", amount: { weaponPower: 1 } }],
          ...extra,
        },
      ],
    },
  },
});

test("del.split resolver: sends bolts to up to count nearest enemies within spread at share damage and respects proc", () => {
  const s = duel(5);
  const b = operative(s, B);
  const near1 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 2, b.y);
  const near2 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 3.5, b.y);
  const far = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 8, b.y);
  for (const d of [near1, near2, far]) d.speed = 0;
  place(s, near1, b.x + 2, b.y);
  place(s, near2, b.x + 3.5, b.y);
  place(s, far, b.x + 8, b.y);
  const bonus = {
    id: "onhit",
    root: {
      block: "act.passive",
      trigger: {
        block: "trg.on_attack_hit",
        affects: ["operative", "drone", "neutral"],
        effects: [{ block: "dmg.direct", type: "override", amount: 10 }],
      },
    },
  };
  // proc = 0.5 means every second split bolt triggers the other on-hit Daemon once; chain = 0 prevents self-reentry.
  equip(s, A, [splitFire(2, 4, 0.5, 0.5), bonus]);
  const hp1 = near1.hp;
  const hp2 = near2.hp;
  const hpFar = far.hp;
  orderAttack(s, A, b);
  run(s, 15);
  // Primary took basic attack + 10 Override from bonus. Near1 and Near2 each took 50% of 50 = 25 Kinetic (0 plating on Drones).
  // One of the two split bolts reached procAcc = 1.0 (0.5 + 0.5) and added +10 Override from bonus.
  const dmg1 = hp1 - near1.hp;
  const dmg2 = hp2 - near2.hp;
  assert.ok(dmg1 > 20 && dmg2 > 20, `both nearby targets hit: ${dmg1}, ${dmg2}`);
  assert.ok(Math.abs(dmg1 + dmg2 - 60) < 1e-6, `25 + 25 + 10 proc damage = 60, got ${dmg1 + dmg2}`);
  assert.equal(far.hp, hpFar, "enemy outside spread is untouched");

  // Count = 1 hits only the nearest secondary target.
  const s2 = duel(5);
  const b2 = operative(s2, B);
  const close = createDrone(s2.ctx, s2.world, 1, 0, "melee", b2.x + 1.5, b2.y);
  const further = createDrone(s2.ctx, s2.world, 1, 0, "melee", b2.x + 3, b2.y);
  close.speed = 0;
  further.speed = 0;
  place(s2, close, b2.x + 1.5, b2.y);
  place(s2, further, b2.x + 3, b2.y);
  equip(s2, A, [splitFire(1, 4, 0.4, 0, { speed: 25 })]);
  const c0 = close.hp;
  const f0 = further.hp;
  orderAttack(s2, A, b2);
  run(s2, 25);
  assert.ok(c0 - close.hp > 15, "homing split bolt reaches nearest enemy");
  assert.equal(further.hp, f0, "second enemy untouched when count is 1");
});

test("del.split price: grows with count, spread, share, team size, weapon power and on-hit proc synergy", () => {
  const base = total([splitFire(1, 3, 0.3, 0)]);
  assert.ok(total([splitFire(2, 3, 0.3, 0)]) > base, "more targets costs more");
  assert.ok(total([splitFire(1, 6, 0.3, 0)]) > base, "wider spread costs more");
  assert.ok(total([splitFire(1, 3, 0.6, 0)]) > base, "larger damage share costs more");
  assert.ok(total([splitFire(2, 4, 0.4, 0)], { weapon: 5 }) - total([], { weapon: 5 }) > total([splitFire(2, 4, 0.4, 0)]), "scales with Weapon Power");
  assert.ok(total([splitFire(2, 4, 0.4, 0)], {}, { teamSize: 4 }) > total([splitFire(2, 4, 0.4, 0)], {}, { teamSize: 1 }), "worth more in 4v4 than 1v1");
  // Proc synergy with another on-hit Daemon costs extra in team fights.
  const other = {
    id: "burn",
    root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 30 }] } },
  };
  const noProc = total([splitFire(2, 4, 0.4, 0), other], {}, { teamSize: 4 });
  const withProc = total([splitFire(2, 4, 0.4, 0.5), other], {}, { teamSize: 4 });
  assert.ok(withProc > noProc, `proc synergy raises price: ${withProc} > ${noProc}`);
});
