// Tests for protocol v5 attack visual signals: attack.extraTargets (split volley), EntityView.attackCharge
// (charged passives / empowered attacks), and attackArc (ordered del.chain release), including strict fog filtering.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Entity, PlayerView, ProgramDef, ViewEvent } from "../../src/index.ts";
import { createDrone } from "../../src/index.ts";
import { aliasFor, operative, place, run, scene, send, view } from "../helpers.ts";
import { A, B, active, cast, duel, equip, programState } from "../programs.ts";

const SPLIT_FIRE: ProgramDef = {
  id: "splitfire",
  proc: 0.25,
  root: {
    block: "act.passive",
    trigger: {
      block: "trg.on_attack_hit",
      chain: 0,
      affects: ["operative", "drone", "neutral"],
      effects: [
        {
          block: "del.split",
          count: 2,
          spread: 5,
          share: 0.4,
          speed: 25,
          affects: ["operative", "drone", "neutral"],
          effects: [{ block: "dmg.direct", type: "kinetic", amount: { weaponPower: 1 } }],
        },
      ],
    },
  },
};

const CHARGED_ARC: ProgramDef = {
  id: "chargedarc",
  root: {
    block: "act.passive",
    charges: {
      block: "act.charges",
      max: 1,
      sources: [
        { block: "rch.hit", count: 4, classes: ["enemyOperative", "enemyDrone", "neutral"], with: "attack" },
        { block: "rch.distance", metres: 20 },
      ],
    },
    trigger: {
      block: "trg.on_attack_hit",
      affects: ["operative", "drone", "neutral"],
      effects: [
        {
          block: "del.chain",
          jumps: 3,
          jumpRange: 5,
          falloff: 1,
          delay: 0.2,
          effects: [{ block: "dmg.direct", type: "tech", amount: 45 }],
        },
      ],
    },
  },
};

const SHARPSHOT: ProgramDef = {
  id: "sharpshot",
  root: {
    block: "act.passive",
    trigger: {
      block: "trg.on_attack_hit",
      every: 4,
      affects: ["operative", "drone", "neutral"],
      effects: [{ block: "dmg.direct", type: "kinetic", amount: 40 }],
    },
  },
};

const CHANCE_STRIKE: ProgramDef = {
  id: "chancestrike",
  root: {
    block: "act.passive",
    trigger: {
      block: "trg.chance",
      on: "attack",
      pct: 0.25,
      affects: ["operative", "drone", "neutral"],
      effects: [{ block: "dmg.direct", type: "kinetic", amount: 30 }],
    },
  },
};

/** Sends an attack order and collects every window's events for `seats` across `windows` command windows. */
function attackAndCollect(s: ReturnType<typeof scene>, attackerSeat: number, target: Entity, watchSeats: number[], windows = 2, allowOwn = false): Map<number, ViewEvent[]> {
  const out = new Map<number, ViewEvent[]>(watchSeats.map((seat) => [seat, []]));
  const cmd = allowOwn
    ? { type: "attack" as const, target: aliasFor(s, attackerSeat, target), allowOwn: true }
    : { type: "attack" as const, target: aliasFor(s, attackerSeat, target) };
  assert.equal(send(s, attackerSeat, cmd), true, "attack command accepted");
  for (let w = 0; w < windows; w++) {
    run(s, s.ctx.windowTicks);
    for (const seat of watchSeats) out.get(seat)!.push(...view(s, seat).events);
  }
  return out;
}

function entityOf(v: PlayerView, seat: number): PlayerView["entities"][number] | undefined {
  return v.entities.find((e) => e.seat === seat);
}

test("attack.extraTargets: emits nearest secondary split targets on launch and omits when inactive, denied, or broken", () => {
  const s = duel(5);
  const b = operative(s, B);
  const d1 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 1.5, b.y);
  const d2 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 3.2, b.y);
  const d3 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 4.4, b.y);
  const ally = createDrone(s.ctx, s.world, 0, 0, "melee", b.x - 1.5, b.y);
  for (const d of [d1, d2, d3, ally]) {
    d.speed = 0;
    d.atkDamage = 0;
  }
  ally.hp = 10;
  place(s, d1, b.x + 1.5, b.y);
  place(s, d2, b.x + 3.2, b.y);
  place(s, d3, b.x + 4.4, b.y);
  place(s, ally, b.x - 1.5, b.y);

  // Without Split Fire, attack events carry no extraTargets.
  const plainEvs = attackAndCollect(s, A, b, [A], 2).get(A)!;
  const plainAtk = plainEvs.find((e) => e.type === "attack");
  assert.ok(plainAtk && plainAtk.type === "attack");
  assert.equal(plainAtk.extraTargets, undefined, "no extraTargets without del.split");

  // With Split Fire, attack event reports the 2 nearest secondary enemies in distance order.
  equip(s, A, [SPLIT_FIRE]);
  operative(s, A).atkReadyTick = s.world.tick;
  const splitEvs = attackAndCollect(s, A, b, [A], 2).get(A)!;
  const splitAtk = splitEvs.find((e) => e.type === "attack");
  assert.ok(splitAtk && splitAtk.type === "attack");
  assert.deepEqual(splitAtk.extraTargets, [aliasFor(s, A, d1), aliasFor(s, A, d2)]);

  // Copy immutability: mutating extraTargets on a view does not alter the next view of the same window.
  const snap = view(s, A);
  const ev = snap.events.find((e) => e.type === "attack" && e.extraTargets !== undefined);
  if (ev && ev.type === "attack" && ev.extraTargets) {
    ev.extraTargets.push(99999);
    const again = view(s, A).events.find((e) => e.type === "attack" && e.extraTargets !== undefined);
    assert.ok(again && again.type === "attack");
    assert.ok(!again.extraTargets?.includes(99999));
  }

  // Denying an ally Drone does not trigger Split Fire extraTargets.
  send(s, A, { type: "stop" });
  run(s, s.ctx.windowTicks);
  operative(s, A).atkReadyTick = s.world.tick;
  const denyAtk = attackAndCollect(s, A, ally, [A], 2, true)
    .get(A)!
    .find((e) => e.type === "attack" && e.target === aliasFor(s, A, ally));
  assert.ok(denyAtk && denyAtk.type === "attack");
  assert.equal(denyAtk.extraTargets, undefined, "deny does not emit split targets");

  // While passive is suppressed by cc.break, extraTargets is omitted.
  equip(s, B, [active("brk", [{ block: "del.target_enemy", range: 10, effects: [{ block: "cc.break", seconds: 3 }] }])]);
  assert.equal(cast(s, B, "brk", { target: operative(s, A) }).reason, null);
  run(s, 1);
  operative(s, A).atkReadyTick = s.world.tick;
  const brokenAtk = attackAndCollect(s, A, b, [A], 2).get(A)!.find((e) => e.type === "attack");
  assert.ok(brokenAtk && brokenAtk.type === "attack");
  assert.equal(brokenAtk.extraTargets, undefined, "cc.break suppresses split volley");

  // Empowered attack (del.attack) carrying del.split also reports extraTargets and primes attackCharge.
  const s2 = duel(5);
  const b2 = operative(s2, B);
  const e1 = createDrone(s2.ctx, s2.world, 1, 0, "melee", b2.x + 1.5, b2.y);
  e1.speed = 0;
  e1.atkDamage = 0;
  place(s2, e1, b2.x + 1.5, b2.y);
  equip(s2, A, [
    active("empsplit", [
      {
        block: "del.attack",
        count: 1,
        window: 5,
        onHit: [
          {
            block: "del.split",
            count: 2,
            spread: 4,
            share: 0.5,
            speed: 0,
            affects: ["operative", "drone", "neutral"],
            effects: [{ block: "dmg.direct", type: "kinetic", amount: 20 }],
          },
        ],
      },
    ]),
  ]);
  assert.equal(cast(s2, A, "empsplit").reason, null);
  run(s2, 1);
  assert.equal(entityOf(view(s2, A), A)?.attackCharge, 1, "del.attack primes attackCharge to 1");
  const empAtk = attackAndCollect(s2, A, b2, [A], 2).get(A)!.find((e) => e.type === "attack");
  assert.ok(empAtk && empAtk.type === "attack");
  assert.deepEqual(empAtk.extraTargets, [aliasFor(s2, A, e1)]);
  assert.equal(entityOf(view(s2, A), A)?.attackCharge, 0, "attackCharge clears once empower is consumed");
});

test("attack.extraTargets fog: unseen secondary targets are filtered out and hidden attackers emit no attack event", () => {
  const s = scene();
  const a = operative(s, 0);
  const b = operative(s, 2);
  place(s, a, 35, 22);
  place(s, operative(s, 1), 20, 18);
  place(s, operative(s, 3), 72, 22);
  // Primary target stands outside cover; secondary enemy stands inside cover at (40, 24) (coverId = 0, within 4 m).
  place(s, b, 39, 21.5);
  const hidden = createDrone(s.ctx, s.world, 1, 0, "melee", 40, 24);
  const visible = createDrone(s.ctx, s.world, 1, 0, "melee", 41, 21.5);
  for (const d of [hidden, visible]) {
    d.speed = 0;
    d.atkDamage = 0;
  }
  place(s, hidden, 40, 24);
  place(s, visible, 41, 21.5);
  assert.equal(hidden.coverId, 0, "hidden drone sits in cover");
  assert.equal(view(s, 0).entities.some((e) => e.id === aliasFor(s, 0, hidden)), false, "team A does not see hidden drone");

  equip(s, 0, [SPLIT_FIRE]);
  const evMap = attackAndCollect(s, 0, b, [0, 2], 2);
  const evA = evMap.get(0)!.find((e) => e.type === "attack");
  const evB = evMap.get(2)!.find((e) => e.type === "attack");
  assert.ok(evA && evA.type === "attack");
  assert.ok(evB && evB.type === "attack");
  // Automatic split targeting only selects visible units (invariant g): hidden drone is untouched by either side.
  assert.deepEqual(evA.extraTargets, [aliasFor(s, 0, visible)], "team A never targets or learns the hidden drone alias");
  assert.deepEqual(evB.extraTargets, [aliasFor(s, 2, visible)], "split volley never launches at unseen cover-hidden drone");
  assert.equal(hidden.hp, hidden.maxHp, "cover-hidden drone takes zero split damage");
});

test("EntityView.attackCharge: tracks Charged Arc, Sharp Shot, trg.chance, disguise hiding, and fog indistinguishability", () => {
  // 1. Charged Arc builds from 0 -> (0,1) -> 1 -> 0 upon release.
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [CHARGED_ARC]);
  const ps = programState(s, A, "chargedarc");
  ps.charges = 0;
  ps.fill = 0;
  assert.equal(entityOf(view(s, A), A)?.attackCharge, 0);
  // Walk ~6 m (staying inside enemy vision, partial fill) -> own team sees partial charge, visible enemy sees 0.
  send(s, A, { type: "move", x: a.x - 6, y: a.y });
  run(s, 45);
  const mid = entityOf(view(s, A), A)?.attackCharge ?? 0;
  assert.ok(mid > 0.15 && mid < 0.95, `partial charge while walking: ${mid}`);
  assert.equal(entityOf(view(s, B), A)?.attackCharge, 0, "enemy never sees private partial recharge fill");
  // Walk further and back to finish charge -> primed at 1.
  send(s, A, { type: "move", x: a.x - 10, y: a.y });
  run(s, 60);
  send(s, A, { type: "move", x: b.x - 4, y: b.y });
  run(s, 120);
  assert.equal(entityOf(view(s, A), A)?.attackCharge, 1, "primed charge reads 1");
  assert.equal(entityOf(view(s, B), A)?.attackCharge, 1, "visible enemy sees primed weapon glow");
  // Fire basic attack -> discharges Charged Arc and clears charge.
  attackAndCollect(s, A, b, [A], 6);
  assert.ok((entityOf(view(s, A), A)?.attackCharge ?? 1) < 0.5, "attackCharge resets after discharge");

  // 2. Sharp Shot (every: 4): 0 -> 1/3 -> 2/3 -> 1 -> 0 across 4 melee hits.
  const s2 = duel(4);
  const a2 = operative(s2, A);
  const b2 = operative(s2, B);
  equip(s2, A, [SHARPSHOT]);
  b2.maxHp = 5000;
  b2.hp = 5000;
  a2.projSpeed = 0;
  const seenSharp: number[] = [entityOf(view(s2, A), A)?.attackCharge ?? -1];
  for (let i = 0; i < 4; i++) {
    a2.atkReadyTick = s2.world.tick;
    attackAndCollect(s2, A, b2, [A], 2);
    send(s2, A, { type: "stop" });
    run(s2, s2.ctx.windowTicks);
    seenSharp.push(entityOf(view(s2, A), A)?.attackCharge ?? -1);
  }
  assert.equal(seenSharp[0], 0);
  assert.ok(Math.abs(seenSharp[1] - 1 / 3) < 0.02, `1/3: ${seenSharp[1]}`);
  assert.ok(Math.abs(seenSharp[2] - 2 / 3) < 0.02, `2/3: ${seenSharp[2]}`);
  assert.equal(seenSharp[3], 1, "3rd hit primes 4th");
  assert.equal(seenSharp[4], 0, "4th hit resets");

  // 3. trg.chance (on: "attack", pct: 0.25): 0 -> 1/3 -> 2/3 -> 1 -> 0 across 4 melee hits.
  const s3 = duel(4);
  const a3 = operative(s3, A);
  const b3 = operative(s3, B);
  equip(s3, A, [CHANCE_STRIKE]);
  b3.maxHp = 5000;
  b3.hp = 5000;
  a3.projSpeed = 0;
  const seenChance: number[] = [entityOf(view(s3, A), A)?.attackCharge ?? -1];
  for (let i = 0; i < 4; i++) {
    a3.atkReadyTick = s3.world.tick;
    attackAndCollect(s3, A, b3, [A], 2);
    send(s3, A, { type: "stop" });
    run(s3, s3.ctx.windowTicks);
    seenChance.push(entityOf(view(s3, A), A)?.attackCharge ?? -1);
  }
  assert.equal(seenChance[0], 0);
  assert.ok(Math.abs(seenChance[1] - 1 / 3) < 0.02);
  assert.ok(Math.abs(seenChance[2] - 2 / 3) < 0.02);
  assert.equal(seenChance[3], 1);
  assert.equal(seenChance[4], 0);

  // 4. Disguised enemy hides attackCharge as 0.
  const s4 = duel(6);
  equip(s4, A, [CHARGED_ARC, active("mask", [{ block: "vis.disguise", as: "melee", seconds: 4 }])]);
  programState(s4, A, "chargedarc").charges = 1;
  assert.equal(cast(s4, A, "mask").reason, null);
  run(s4, 1);
  assert.equal(entityOf(view(s4, A), A)?.attackCharge, 1, "own team still sees primed charge");
  const maskedForB = view(s4, B).entities.find((e) => e.team === "A" && e.kind === "drone");
  assert.ok(maskedForB && maskedForB.kind === "drone");
  assert.notEqual(maskedForB.id, aliasFor(s4, B, operative(s4, A)), "disguised enemy uses a fresh Drone alias");
  assert.equal(maskedForB.attackCharge, 0, "disguised enemy does not expose attackCharge");

  // 5. Fog indistinguishability: unseen enemy's attackCharge does not alter opposing team's view.
  const makeFog = (charged: boolean): ReturnType<typeof scene> => {
    const sc = scene();
    place(sc, operative(sc, 0), 30, 22);
    place(sc, operative(sc, 1), 26, 18);
    place(sc, operative(sc, 2), 62, 22);
    place(sc, operative(sc, 3), 72, 22);
    equip(sc, 2, [CHARGED_ARC]);
    programState(sc, 2, "chargedarc").charges = charged ? 1 : 0;
    programState(sc, 2, "chargedarc").fill = charged ? 0 : 0.4;
    return sc;
  };
  assert.equal(JSON.stringify(view(makeFog(false), 0)), JSON.stringify(view(makeFog(true), 0)));
});

test("attackArc: emits ordered chain targets even with jump delay, and enforces strict fog filtering", () => {
  // Ordered jump chain with delay: 0.2 s across primary -> d1 -> d2.
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const d1 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 2.5, b.y);
  const d2 = createDrone(s.ctx, s.world, 1, 0, "melee", b.x + 5.2, b.y);
  for (const d of [d1, d2]) {
    d.speed = 0;
    d.atkDamage = 0;
  }
  place(s, d1, b.x + 2.5, b.y);
  place(s, d2, b.x + 5.2, b.y);
  equip(s, A, [CHARGED_ARC]);
  programState(s, A, "chargedarc").charges = 1;
  a.projSpeed = 0;
  const evs = attackAndCollect(s, A, b, [A], 2).get(A)!;
  const arc = evs.find((e) => e.type === "attackArc");
  assert.ok(arc && arc.type === "attackArc", "attackArc emitted on release");
  assert.equal(arc.attacker, aliasFor(s, A, a));
  assert.equal(arc.program, "chargedarc");
  assert.deepEqual(arc.targets, [aliasFor(s, A, b), aliasFor(s, A, d1), aliasFor(s, A, d2)]);

  // Fog filtering: an attacker in the fog (out of the victims' sight, inside its bought reach) fires Charged Arc onto
  // a visible enemy cluster; victims see jump targets in exact order, with attacker: null and program: null. Cover
  // would not do since 2026-11-23: an attack from cover shows the attacker (concealment.test.ts).
  const sf = scene();
  const shooter = operative(sf, 2);
  const v1 = operative(sf, 0);
  const v2 = operative(sf, 1);
  place(sf, shooter, 54, 20.5); // 15 m from v1: out of its 14 m sight
  place(sf, v1, 39, 20.5);
  place(sf, v2, 36.5, 20.5);
  place(sf, operative(sf, 3), 72, 22);
  // Its own team sees both victims (20 m of bought vision); the victims' 14 m do not reach it.
  equip(sf, 2, [CHARGED_ARC], { attackRange: 18, vision: 6 });
  place(sf, shooter, 54, 20.5);
  assert.equal(view(sf, 0).entities.some((e) => e.seat === 2), false, "shooter hidden in the fog");
  programState(sf, 2, "chargedarc").charges = 1;
  shooter.projSpeed = 0;
  const fogMap = attackAndCollect(sf, 2, v1, [0, 2], 2);
  const arcA = fogMap.get(0)!.find((e) => e.type === "attackArc");
  const arcB = fogMap.get(2)!.find((e) => e.type === "attackArc");
  assert.ok(arcA && arcA.type === "attackArc", "team A sees the arc on its own visible units");
  assert.equal(arcA.attacker, null, "hidden attacker is null");
  assert.equal(arcA.program, null, "program id hidden when attacker is unseen");
  assert.deepEqual(arcA.targets, [aliasFor(sf, 0, v1), aliasFor(sf, 0, v2)]);
  assert.ok(arcB && arcB.type === "attackArc");
  assert.equal(arcB.attacker, aliasFor(sf, 2, shooter));
  assert.equal(arcB.program, "chargedarc");

  // Fog filtering: automatic chain targeting skips unseen cover-hidden units (invariant g) and jumps only to visible enemies.
  const sh = scene();
  const attacker = operative(sh, 0);
  const t1 = operative(sh, 2);
  place(sh, attacker, 35, 21.5);
  place(sh, operative(sh, 1), 20, 18);
  place(sh, operative(sh, 3), 72, 22);
  place(sh, t1, 38.5, 21.5);
  const midHidden = createDrone(sh.ctx, sh.world, 1, 0, "melee", 40, 24);
  const endVis = createDrone(sh.ctx, sh.world, 1, 0, "melee", 42, 21.5);
  for (const d of [midHidden, endVis]) {
    d.speed = 0;
    d.atkDamage = 0;
  }
  place(sh, midHidden, 40, 24);
  place(sh, endVis, 42, 21.5);
  assert.equal(midHidden.coverId, 0);
  equip(sh, 0, [CHARGED_ARC]);
  programState(sh, 0, "chargedarc").charges = 1;
  attacker.projSpeed = 0;
  const midMap = attackAndCollect(sh, 0, t1, [0, 2], 2);
  const visArcA = midMap.get(0)!.find((e) => e.type === "attackArc");
  const visArcB = midMap.get(2)!.find((e) => e.type === "attackArc");
  assert.ok(visArcA && visArcA.type === "attackArc");
  assert.ok(visArcB && visArcB.type === "attackArc");
  assert.deepEqual(visArcA.targets, [aliasFor(sh, 0, t1), aliasFor(sh, 0, endVis)], "team A jumps only across visible units");
  assert.deepEqual(visArcB.targets, [aliasFor(sh, 2, t1), aliasFor(sh, 2, endVis)], "cover-hidden drone is skipped by automatic chain");
  assert.equal(midHidden.hp, midHidden.maxHp, "cover-hidden drone takes zero chain damage");

  // Fog indistinguishability: chain occurring wholly in fog emits no attackArc to team A.
  const makeHiddenChain = (fire: boolean): ReturnType<typeof scene> => {
    const sc = scene();
    place(sc, operative(sc, 0), 30, 22);
    place(sc, operative(sc, 1), 26, 18);
    place(sc, operative(sc, 2), 62, 22);
    place(sc, operative(sc, 3), 72, 22);
    const neutral = createDrone(sc.ctx, sc.world, 0, 0, "melee", 65, 22);
    neutral.kind = "neutral";
    neutral.team = 2;
    neutral.speed = 0;
    neutral.atkDamage = 0;
    place(sc, neutral, 65, 22);
    equip(sc, 2, [CHARGED_ARC]);
    programState(sc, 2, "chargedarc").charges = 1;
    operative(sc, 2).projSpeed = 0;
    if (fire) attackAndCollect(sc, 2, neutral, [0], 2);
    else run(sc, sc.ctx.windowTicks * 2);
    return sc;
  };
  const hFired = makeHiddenChain(true);
  const hIdle = makeHiddenChain(false);
  assert.equal(view(hFired, 0).events.filter((e) => e.type === "attackArc").length, 0);
  assert.equal(JSON.stringify(view(hFired, 0)), JSON.stringify(view(hIdle, 0)));
});
