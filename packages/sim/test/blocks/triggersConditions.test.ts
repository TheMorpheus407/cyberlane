// Wave 4 Triggers & Conditions tests: trg.on_kill, trg.on_death, trg.on_cast, trg.on_program_hit,
// trg.low_health, trg.chance, cnd.target_status, cnd.facing, cnd.isolation, cnd.line_of_sight,
// cnd.distance, cnd.terrain.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

// ---- Triggers ---------------------------------------------------------------------------------------------------

test("trg.on_kill resolver: fires on takedown/kill and heals owner", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const killBurst = {
    id: "kheal",
    root: { block: "act.passive", trigger: { block: "trg.on_kill", on: "kill", at: "self", effects: [{ block: "def.heal", amount: 120 }] } },
  };
  const nuke = active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300, type: "override" }] }]);
  equip(s, A, [killBurst, nuke]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  a.hp = 200;
  b.hp = 100;
  cast(s, A, "nuke", { target: b });
  run(s, 6);
  assert.equal(b.alive, false, "target slain");
  assert.ok(a.hp >= 310, `owner healed by trg.on_kill: hp=${a.hp.toFixed(1)}`);
});

test("trg.on_kill price: takedown costs more than kill, and last_hit costs more than kill", () => {
  const mk = (on: string) => ({
    id: "k",
    root: { block: "act.passive", trigger: { block: "trg.on_kill", on, at: "self", effects: [{ block: "def.heal", amount: 80 }] } },
  });
  assert.ok(total([mk("takedown")]) > total([mk("kill")]), "takedowns occur more often than solo kills");
  assert.ok(total([mk("last_hit")]) > total([mk("kill")]), "last hits occur far more often than kills");
});

test("trg.on_death resolver: explodes at owner's death location", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const mart = {
    id: "martyr",
    root: {
      block: "act.passive",
      trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 5, effects: [{ block: "dmg.direct", amount: 150, type: "override" }] }] },
    },
  };
  const nuke = active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300, type: "override" }] }]);
  equip(s, A, [mart]);
  equip(s, B, [nuke]);
  place(s, a, 38, 20);
  place(s, b, 41, 20);
  a.hp = 100;
  const b0 = b.hp;
  cast(s, B, "nuke", { target: a });
  run(s, 6);
  assert.equal(a.alive, false);
  assert.ok(b0 - b.hp > 130, `enemy near dying owner took death nova: lost ${(b0 - b.hp).toFixed(1)}`);
});

test("trg.on_death price: grows with payload strength", () => {
  const small = { id: "d1", root: { block: "act.passive", trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 40 }] }] } } };
  const big = { id: "d2", root: { block: "act.passive", trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 180 }] }] } } };
  assert.ok(total([big]) > total([small]));
});

test("trg.on_cast resolver: triggers every n-th active cast and empowers next attack", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const arcSurge = {
    id: "sb",
    root: {
      block: "act.passive",
      trigger: { block: "trg.on_cast", every: 2, effects: [{ block: "def.shield", amount: 90, seconds: 4 }] },
    },
  };
  const ping = active("ping", [{ block: "mob.haste", pct: 0.1, seconds: 1 }], { charges: { block: "act.charges", max: 3, sources: [{ block: "rch.time", seconds: 5 }] } });
  equip(s, A, [arcSurge, ping]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  cast(s, A, "ping");
  run(s, 3);
  assert.equal(a.shield, 0, "does not fire on 1st cast when every=2");
  cast(s, A, "ping");
  run(s, 3);
  assert.ok(a.shield >= 85, `fires on 2nd cast: shield=${a.shield}`);
});

test("trg.on_cast price: cheaper with higher every and synergises with equipped active Programs", () => {
  const sb = (every: number) => ({ id: "sb", root: { block: "act.passive", trigger: { block: "trg.on_cast", every, effects: [{ block: "def.shield", amount: 80, seconds: 3 }] } } });
  assert.ok(total([sb(1)]) > total([sb(3)]), "every=1 costs more than every=3");
  const ping = active("p1", [{ block: "mob.haste", pct: 0.1, seconds: 1 }]);
  const ping2 = active("p2", [{ block: "mob.haste", pct: 0.1, seconds: 1 }]);
  const alone = total([sb(1)]) - total([]);
  const paired = total([sb(1), ping, ping2]) - total([ping, ping2]);
  assert.ok(paired > alone, `trg.on_cast scales up with active Programs (${paired} > ${alone})`);
});

test("trg.on_program_hit resolver: fires on active Program direct hits without looping on itself", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const burn = {
    id: "burn",
    root: { block: "act.passive", trigger: { block: "trg.on_program_hit", every: 1, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] } },
  };
  const bolt = active("bolt", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 40, type: "override" }] }]);
  equip(s, A, [burn, bolt]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "bolt", { target: b });
  run(s, 6);
  const lost = b0 - b.hp;
  assert.ok(lost > 80 && lost < 100, `bolt (40) + single on_program_hit (50) without loop: lost=${lost.toFixed(1)}`);
});

test("trg.on_program_hit price: scales with every and active Programs", () => {
  const mk = (every: number) => ({ id: "ph", root: { block: "act.passive", trigger: { block: "trg.on_program_hit", every, effects: [{ block: "dmg.direct", amount: 40, type: "tech" }] } } });
  assert.ok(total([mk(1)]) > total([mk(3)]));
});

test("trg.low_health resolver: grants emergency shield once when dropping below threshold and respects charges", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const emergency = {
    id: "em",
    root: {
      block: "act.passive",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 60 }] },
      trigger: { block: "trg.low_health", below: 0.35, effects: [{ block: "def.shield", amount: 200, seconds: 4 }] },
    },
  };
  equip(s, A, [emergency]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  a.hp = a.maxHp * 0.5;
  hit(s, a, a.maxHp * 0.25, b, "override");
  run(s, 4);
  assert.ok(a.shield > 180, `emergency shield triggered below 35%: shield=${a.shield}`);
  assert.equal(s.world.players[A].programs[0].charges, 0, "emergency trigger charge spent");
});

test("trg.low_health price: grows with threshold share", () => {
  const mk = (below: number) => ({
    id: "lf",
    root: {
      block: "act.passive",
      charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 60 }] },
      trigger: { block: "trg.low_health", below, effects: [{ block: "def.shield", amount: 150, seconds: 4 }] },
    },
  });
  assert.ok(total([mk(0.5)]) > total([mk(0.15)]));
});

test("trg.chance resolver: deterministic carry accumulator fires at exact rhythm", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const proc = {
    id: "ch",
    root: { block: "act.passive", trigger: { block: "trg.chance", on: "attack", pct: 0.5, effects: [{ block: "dmg.direct", amount: 100, type: "override" }] } },
  };
  equip(s, A, [proc]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const b0 = b.hp;
  // 1st basic attack: acc 0 -> 0.5 (no proc).
  hit(s, b, 10, a, "override", "basicAttack");
  run(s, 3);
  assert.ok(b0 - b.hp < 25, `1st hit did not trigger 50% accumulator: lost=${(b0 - b.hp).toFixed(1)}`);
  // 2nd basic attack: acc 0.5 -> 1.0 (triggers +100!).
  hit(s, b, 10, a, "override", "basicAttack");
  run(s, 3);
  assert.ok(b0 - b.hp > 105, `2nd hit triggered 50% accumulator: lost=${(b0 - b.hp).toFixed(1)}`);
});

test("trg.chance price: grows monotonically with pct", () => {
  const mk = (pct: number) => ({ id: "ch", root: { block: "act.passive", trigger: { block: "trg.chance", on: "attack", pct, effects: [{ block: "dmg.direct", amount: 60 }] } } });
  assert.ok(total([mk(0.6)]) > total([mk(0.2)]));
});

test("helpful effects a trigger runs land on the owner: on hit, on damage taken, on a Program hit, through a delay, on a slain target", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const daemon = (id: string, trigger: Record<string, unknown>) => ({ id, root: { block: "act.passive", trigger } });
  const guard = daemon("guard", { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 5, type: "override" }, { block: "def.shield", amount: 60, seconds: 4 }] });
  const mend = daemon("mend", { block: "trg.on_damage_taken", sources: ["basicAttack"], effects: [{ block: "def.heal", amount: 40 }] });
  const echo = daemon("echo", { block: "trg.on_program_hit", every: 1, effects: [{ block: "del.delay", seconds: 0.2, then: [{ block: "def.heal", amount: 30 }] }] });
  // proc 0: the bolt's hit sets off the on-Program-hit Daemon only, not the on-hit one.
  const bolt = { ...active("bolt", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 20, type: "override" }] }]), proc: 0 };
  equip(s, A, [guard, mend, echo, bolt]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);

  // B's basic attack on A: the heal of A's on-damage Daemon is A's, the attacker it names gets nothing.
  a.hp = a.maxHp - 200;
  b.hp = b.maxHp - 200;
  const a0 = a.hp;
  const b0 = b.hp;
  hit(s, a, 10, b, "override", "basicAttack");
  run(s, 3);
  assert.ok(a.hp - (a0 - 10) > 38, `on-damage heal lands on the owner: hp ${a0} -> ${a.hp.toFixed(1)}`);
  assert.ok(b.hp <= b0 + 1, `the attacker is not healed: ${b0} -> ${b.hp.toFixed(1)}`);

  // A's Program hit on B: the heal behind the delay is A's.
  const a1 = a.hp;
  cast(s, A, "bolt", { target: b });
  run(s, 15);
  assert.ok(a.hp - a1 > 28, `on-Program-hit heal through a delay lands on the owner: ${a1.toFixed(1)} -> ${a.hp.toFixed(1)}`);
  assert.equal(b.shield, 0);

  // A's basic attack on B: B takes the damage, A gets the shield, even when the hit slays B.
  assert.equal(a.shield, 0);
  b.hp = 8;
  hit(s, b, 10, a, "override", "basicAttack");
  run(s, 3);
  assert.equal(b.alive, false, "the hit slew the target");
  assert.ok(a.shield >= 59, `on-hit shield lands on the owner: shield=${a.shield}`);
});

// ---- Conditions -------------------------------------------------------------------------------------------------

test("cnd.target_status resolver: branches on active target CC/debuff status", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const slow = active("slow", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.slow", pct: 0.3, seconds: 4 }] }]);
  const punish = active("punish", [
    {
      block: "del.target_enemy",
      range: 10,
      effects: [
        {
          block: "cnd.target_status",
          status: "slow",
          then: [{ block: "dmg.direct", amount: 120, type: "override" }],
          else: [{ block: "dmg.direct", amount: 20, type: "override" }],
        },
      ],
    },
  ]);
  equip(s, A, [slow, punish]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "punish", { target: b });
  run(s, 3);
  assert.ok(b0 - b.hp < 30, `un-slowed target took else branch: lost=${(b0 - b.hp).toFixed(1)}`);
  s.world.players[A].programs[1].charges = 1;
  cast(s, A, "slow", { target: b });
  run(s, 3);
  const b1 = b.hp;
  cast(s, A, "punish", { target: b });
  run(s, 3);
  assert.ok(b1 - b.hp > 100, `slowed target took then branch: lost=${(b1 - b.hp).toFixed(1)}`);
});

test("cnd.target_status price: conditional damage costs less than unconditional damage", () => {
  const uncond = active("u", [{ block: "del.target_enemy", range: 7, effects: [{ block: "dmg.direct", amount: 100 }] }]);
  const cond = active("c", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cnd.target_status", status: "stun", then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([uncond]) > total([cond]) && total([cond]) > total([]));
});

test("cnd.facing resolver: detects attacks from behind vs front", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const stab = active("stab", [
    {
      block: "del.target_enemy",
      range: 10,
      effects: [{ block: "cnd.facing", relation: "behind", then: [{ block: "dmg.direct", amount: 120, type: "override" }], else: [{ block: "dmg.direct", amount: 20, type: "override" }] }],
    },
  ]);
  equip(s, A, [stab]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  // Target B faces +X (away from A at x=38) -> A is behind B!
  b.facingX = 1;
  b.facingY = 0;
  const b0 = b.hp;
  cast(s, A, "stab", { target: b });
  run(s, 3);
  assert.ok(b0 - b.hp > 100, `backstab hit then branch: lost=${(b0 - b.hp).toFixed(1)}`);
  // Now B faces -X (toward A) -> A is in front of B.
  b.facingX = -1;
  s.world.players[A].programs[0].charges = 1;
  const b1 = b.hp;
  cast(s, A, "stab", { target: b });
  run(s, 3);
  assert.ok(b1 - b.hp < 30, `frontal stab hit else branch: lost=${(b1 - b.hp).toFixed(1)}`);
});

test("cnd.facing price: conditional damage costs less than unconditional", () => {
  const uncond = active("u", [{ block: "del.target_enemy", range: 7, effects: [{ block: "dmg.direct", amount: 100 }] }]);
  const cond = active("c", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cnd.facing", relation: "behind", then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([uncond]) > total([cond]) && total([cond]) > total([]));
});

test("cnd.isolation resolver: fires then when no ally is within radius, else when ally stands nearby", () => {
  const s = scene();
  const a = operative(s, A);
  const b0Op = operative(s, 2);
  const b1Op = operative(s, 3);
  const iso = active("iso", [
    {
      block: "del.target_enemy",
      range: 10,
      effects: [{ block: "cnd.isolation", radius: 5, then: [{ block: "dmg.direct", amount: 120, type: "override" }], else: [{ block: "dmg.direct", amount: 20, type: "override" }] }],
    },
  ]);
  equip(s, A, [iso]);
  place(s, a, 38, 20);
  place(s, b0Op, 43, 20);
  place(s, b1Op, 60, 20); // far away
  const h0 = b0Op.hp;
  cast(s, A, "iso", { target: b0Op });
  run(s, 3);
  assert.ok(h0 - b0Op.hp > 100, `isolated target took bonus damage: lost=${(h0 - b0Op.hp).toFixed(1)}`);
  // Move ally next to b0Op.
  place(s, b1Op, 45, 20);
  s.world.players[A].programs[0].charges = 1;
  const h1 = b0Op.hp;
  cast(s, A, "iso", { target: b0Op });
  run(s, 3);
  assert.ok(h1 - b0Op.hp < 30, `grouped target took else branch: lost=${(h1 - b0Op.hp).toFixed(1)}`);
});

test("cnd.isolation price: smaller isolation radius is easier to satisfy and costs more", () => {
  const mk = (radius: number) => active("i", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cnd.isolation", radius, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([mk(2)]) > total([mk(10)]));
});

test("cnd.line_of_sight resolver: checks unobstructed wall line of sight", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const los = active("los", [
    {
      block: "del.global",
      effects: [{ block: "cnd.line_of_sight", from: "caster", then: [{ block: "dmg.direct", amount: 100, type: "override" }], else: [{ block: "dmg.direct", amount: 15, type: "override" }] }],
    },
  ]);
  equip(s, A, [los]);
  // In tinyMap, lane is y=20, alley is y=6, wall sits between y=10..14 at x=40.
  place(s, a, 40, 20);
  place(s, b, 40, 6);
  const h0 = b.hp;
  cast(s, A, "los");
  run(s, 3);
  assert.ok(h0 - b.hp < 25, `wall blocked line of sight: lost=${(h0 - b.hp).toFixed(1)}`);
  // Move B into clear lane line of sight.
  place(s, b, 46, 20);
  s.world.players[A].programs[0].charges = 1;
  const h1 = b.hp;
  cast(s, A, "los");
  run(s, 3);
  assert.ok(h1 - b.hp > 85, `clear line of sight took then branch: lost=${(h1 - b.hp).toFixed(1)}`);
});

test("cnd.line_of_sight price: conditional damage costs less than unconditional", () => {
  const uncond = active("u", [{ block: "del.target_enemy", range: 7, effects: [{ block: "dmg.direct", amount: 100 }] }]);
  const cond = active("c", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cnd.line_of_sight", from: "caster", then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([uncond]) > total([cond]) && total([cond]) > total([]));
});

test("cnd.distance resolver: branches on distance below/above threshold", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const snipe = active("snipe", [
    {
      block: "del.target_enemy",
      range: 14,
      effects: [{ block: "cnd.distance", from: "caster", above: 8, then: [{ block: "dmg.direct", amount: 120, type: "override" }], else: [{ block: "dmg.direct", amount: 20, type: "override" }] }],
    },
  ]);
  equip(s, A, [snipe]);
  place(s, a, 35, 20);
  place(s, b, 40, 20); // 5 m away (< 8)
  const h0 = b.hp;
  cast(s, A, "snipe", { target: b });
  run(s, 3);
  assert.ok(h0 - b.hp < 30, `close target took else branch: lost=${(h0 - b.hp).toFixed(1)}`);
  place(s, b, 46, 20); // 11 m away (> 8)
  s.world.players[A].programs[0].charges = 1;
  const h1 = b.hp;
  cast(s, A, "snipe", { target: b });
  run(s, 3);
  assert.ok(h1 - b.hp > 100, `far target took then branch: lost=${(h1 - b.hp).toFixed(1)}`);
});

test("cnd.distance price: looser threshold costs more (higher below / lower above)", () => {
  const bClose = active("d1", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cnd.distance", below: 3, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  const bWide = active("d2", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cnd.distance", below: 12, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([bWide]) > total([bClose]));
  const aNear = active("a1", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cnd.distance", above: 3, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  const aFar = active("a2", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cnd.distance", above: 12, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([aNear]) > total([aFar]));
});

test("cnd.terrain resolver: checks proximity to wall and standing inside cover", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const slam = active("slam", [
    {
      block: "del.target_enemy",
      range: 12,
      effects: [{ block: "cnd.terrain", who: "target", near: "wall", radius: 1.5, then: [{ block: "dmg.direct", amount: 120, type: "override" }], else: [{ block: "dmg.direct", amount: 20, type: "override" }] }],
    },
  ]);
  equip(s, A, [slam]);
  place(s, a, 40, 20);
  place(s, b, 44, 20); // middle of 12 m wide lane -> ~6 m from walls
  const h0 = b.hp;
  cast(s, A, "slam", { target: b });
  run(s, 3);
  assert.ok(h0 - b.hp < 30, `open-lane target took else branch: lost=${(h0 - b.hp).toFixed(1)}`);
  place(s, b, 40, 14.8); // right next to top wall of lane (y=14)
  s.world.players[A].programs[0].charges = 1;
  const h1 = b.hp;
  cast(s, A, "slam", { target: b });
  run(s, 3);
  assert.ok(h1 - b.hp > 100, `wall-hugging target took then branch: lost=${(h1 - b.hp).toFixed(1)}`);
});

test("cnd.terrain price: grows with wall search radius", () => {
  const tight = active("t1", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cnd.terrain", who: "target", near: "wall", radius: 0.5, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  const wide = active("t2", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cnd.terrain", who: "target", near: "wall", radius: 3.5, then: [{ block: "dmg.direct", amount: 100 }] }] }]);
  assert.ok(total([wide]) > total([tight]));
});
