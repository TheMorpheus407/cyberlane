// Tests for del.chain: bouncing delivery across nearby unhit targets, falloff, and charged arc combo pricing.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../../src/index.ts";
import { createDrone } from "../../src/index.ts";
import { operative, orderAttack, place, run, send } from "../helpers.ts";
import { A, B, active, cast, duel, equip, programState, total } from "../programs.ts";

const chainCast = (jumps = 3, jumpRange = 5, falloff = 1, amount: unknown = 60): ProgramDef =>
  active("arc", [
    {
      block: "del.target_enemy",
      range: 8,
      effects: [
        {
          block: "del.chain",
          jumps,
          jumpRange,
          falloff,
          effects: [{ block: "dmg.direct", type: "override", amount }],
        },
      ],
    },
  ]);

const chargedArc = (jumps = 3, jumpRange = 5, metres = 50, hits = 6, damage = 50): ProgramDef => ({
  id: "chargedarc",
  root: {
    block: "act.passive",
    charges: {
      block: "act.charges",
      max: 1,
      sources: [
        { block: "rch.hit", count: hits, classes: ["enemyOperative", "enemyDrone", "neutral"], with: "attack" },
        { block: "rch.distance", metres },
      ],
    },
    trigger: {
      block: "trg.on_attack_hit",
      affects: ["operative", "drone", "neutral"],
      effects: [
        {
          block: "del.chain",
          jumps,
          jumpRange,
          falloff: 1,
          effects: [{ block: "dmg.direct", type: "tech", amount: { flat: damage, weaponPower: 0.25 } }],
        },
      ],
    },
  },
});

test("del.chain resolver: hits primary and jumps to nearest unhit targets within jumpRange with falloff", () => {
  const s = duel(6);
  const b = operative(s, B);
  const d1 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 3, b.y);
  const d2 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 6, b.y);
  const d3 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 15, b.y);
  for (const d of [d1, d2, d3]) d.speed = 0;
  place(s, d1, b.x + 3, b.y);
  place(s, d2, b.x + 6, b.y);
  place(s, d3, b.x + 15, b.y);
  equip(s, A, [chainCast(3, 4, 0.5, 80)]);
  b.baseRegen = 0;
  b.regen = 0;
  const b0 = b.hp;
  const h1 = d1.hp;
  const h2 = d2.hp;
  const h3 = d3.hp;
  assert.equal(cast(s, A, "arc", { target: b }).reason, null);
  run(s, 3);
  assert.ok(Math.abs(b0 - b.hp - 80) < 1e-6, "primary takes full 80");
  assert.ok(Math.abs(h1 - d1.hp - 40) < 1e-6, "first jump takes 80 * 0.5 = 40");
  assert.ok(Math.abs(h2 - d2.hp - 20) < 1e-6, "second jump from d1 reaches d2 at 80 * 0.25 = 20");
  assert.equal(d3.hp, h3, "target beyond jumpRange is untouched");

  // Charged arc builds charge from walking and attacks, then fires chain on the next basic attack.
  const s2 = duel(5);
  const a2 = operative(s2, A);
  const b2 = operative(s2, B);
  const w1 = createDrone(s2.ctx, s2.world, 1, 0, "melee", b2.x + 2.5, b2.y);
  w1.speed = 0;
  place(s2, w1, b2.x + 2.5, b2.y);
  equip(s2, A, [chargedArc(2, 4, 20, 4, 60)]);
  const ps = programState(s2, A, "chargedarc");
  ps.charges = 0;
  ps.fill = 0;
  // Walk > 20 m on its own feet to build a full charge.
  send(s2, A, { type: "move", x: a2.x - 12, y: a2.y });
  run(s2, 80);
  send(s2, A, { type: "move", x: b2.x - 4, y: b2.y });
  run(s2, 100);
  assert.equal(ps.charges, 1, "walking filled one charge");
  const w0 = w1.hp;
  orderAttack(s2, A, b2);
  run(s2, 15);
  assert.equal(ps.charges, 0, "basic attack spent the charge");
  assert.ok(w0 - w1.hp > 50, `charged arc jumped to adjacent Drone: dealt ${w0 - w1.hp}`);
});

test("del.chain price: grows with jumps, jumpRange, falloff and charge rate", () => {
  const base = total([chainCast(2, 4, 0.6, 60)]);
  assert.ok(total([chainCast(4, 4, 0.6, 60)]) > base, "more jumps costs more");
  assert.ok(total([chainCast(2, 8, 0.6, 60)]) > base, "wider jumpRange costs more");
  assert.ok(total([chainCast(2, 4, 1.0, 60)]) > base, "higher falloff costs more");
  assert.ok(total([chainCast(3, 5, 1.0, 60)], {}, { teamSize: 4 }) > total([chainCast(3, 5, 1.0, 60)], {}, { teamSize: 1 }), "worth more in 4v4");
  const slowArc = total([chargedArc(3, 5, 80, 8, 50)]);
  const fastArc = total([chargedArc(3, 5, 40, 4, 50)]);
  assert.ok(fastArc > slowArc + 30, `faster charge rate costs more: ${fastArc} > ${slowArc}`);
});
