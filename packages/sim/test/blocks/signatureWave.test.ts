// Wave 8 Expensive Signature Block tests: def.revive, def.rewind, cc.time_stop, cc.banish, frm.stance,
// st.steal, cd.reset — including spec v3 section 7 revive rules and cd.reset anti-loop checks.
import assert from "node:assert/strict";
import { test } from "node:test";
import { hit, operative, place, run, scene } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("def.revive resolver: prevents death (no bounty, no death count, no trg.on_death), enters stasis, restores hpPct", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const rev = active("rev", [{ block: "def.revive", seconds: 5, delay: 1.5, hpPct: 0.5 }]);
  const martyr = {
    id: "martyr",
    root: { block: "act.passive", trigger: { block: "trg.on_death", effects: [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.direct", amount: 200, type: "override" }] }] } },
  };
  equip(s, A, [rev, martyr]);
  place(s, a, 38, 20);
  place(s, b, 41, 20);
  const bCredits0 = s.world.players[B].credits;
  const bHp0 = b.hp;
  cast(s, A, "rev");
  run(s, 3);
  // Deal lethal damage to A!
  hit(s, a, 9999, b, "override");
  run(s, 5);
  assert.equal(a.alive, true, "revive prevented death");
  assert.equal(s.world.players[A].deaths, 0, "no death counted");
  assert.equal(s.world.players[B].kills, 0, "no kill credited");
  assert.equal(s.world.players[B].credits - bCredits0 < 50, true, "no kill bounty paid");
  assert.ok(bHp0 - b.hp < 5, "trg.on_death did NOT fire on prevented death");
  assert.ok(s.world.statuses.some((st) => st.targetId === a.id && st.kind === "reviving"), "in reviving stasis");
  // Wait out the 1.5 s stasis delay -> Integrity restored to 50% maxHp!
  run(s, 50);
  assert.ok(a.hp >= a.maxHp * 0.48, `restored ~50% Integrity on revival: hp=${a.hp.toFixed(1)}/${a.maxHp}`);
});

test("def.revive price: very expensive and scales with hpPct and window duration", () => {
  const base = active("r0", [{ block: "def.revive", seconds: 2, delay: 3, hpPct: 0.3 }]);
  const moreHp = active("r1", [{ block: "def.revive", seconds: 2, delay: 3, hpPct: 0.7 }]);
  const longerWin = active("r2", [{ block: "def.revive", seconds: 8, delay: 3, hpPct: 0.3 }]);
  const fasterDelay = active("r3", [{ block: "def.revive", seconds: 2, delay: 1.5, hpPct: 0.3 }]);
  assert.ok(total([base]) > 300, "base revive is expensive");
  assert.ok(total([moreHp]) > total([base]), "higher hpPct costs more");
  assert.ok(total([longerWin]) > total([base]), "longer window costs more");
  assert.ok(total([fasterDelay]) > total([base]), "shorter stasis delay costs more");
});

test("def.rewind resolver: restores past position and higher Integrity, cleanses debuffs", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("rew", [{ block: "def.rewind", seconds: 2, keepHigherHp: true }])]);
  equip(s, B, [active("hex", [{ block: "del.target_enemy", range: 12, effects: [{ block: "cc.slow", pct: 0.5, seconds: 5 }, { block: "st.debuff", stat: "plating", amount: 25, seconds: 5 }] }])]);
  place(s, a, 35, 20);
  place(s, b, 50, 20);
  // Run 60 ticks (2 s) so history records (35, 20, 600).
  run(s, 60);
  // Move A far away, damage A heavily, and apply hostile slow + plating shred debuffs.
  place(s, a, 46, 20);
  a.hp = 120;
  cast(s, B, "hex", { target: a });
  run(s, 3);
  assert.ok(a.plating < a.basePlating, "debuff active before rewind");
  cast(s, A, "rew");
  run(s, 3);
  assert.ok(Math.abs(a.x - 35) < 1.5, `rewound back to past position: a.x=${a.x.toFixed(2)}`);
  assert.ok(a.hp >= 580, `rewound back to past Integrity: hp=${a.hp.toFixed(1)}`);
  assert.equal(a.plating, a.basePlating, "def.rewind cleansed hostile debuff");
  assert.equal(s.world.statuses.filter((st) => st.targetId === a.id && st.kind === "slow").length, 0, "def.rewind cleansed slow");
});

test("def.rewind price: scales with look-back seconds, keepHigherHp, and Integrity synergy", () => {
  const base = active("w0", [{ block: "def.rewind", seconds: 1, keepHigherHp: false }]);
  const longer = active("w1", [{ block: "def.rewind", seconds: 4, keepHigherHp: false }]);
  const keepHp = active("w2", [{ block: "def.rewind", seconds: 1, keepHigherHp: true }]);
  assert.ok(total([longer]) > total([base]), "longer look-back costs more");
  assert.ok(total([keepHp]) > total([base]), "keepHigherHp costs more");
  const baseDelta = total([base]) - total([]);
  const tankDelta = total([base], { integrity: 6 }) - total([], { integrity: 6 });
  assert.ok(tankDelta > baseDelta, `higher Integrity increases def.rewind marginal price (${tankDelta} > ${baseDelta})`);
});

test("cc.time_stop resolver: freezes enemies inside dome while caster moves and acts freely", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("ts", [{ block: "cc.time_stop", range: 10, radius: 4, seconds: 2.5, alliesFrozen: true }])]);
  place(s, a, 40, 20);
  place(s, b, 42, 20);
  cast(s, A, "ts", { x: 41, y: 20 });
  run(s, 6);
  assert.ok((b.cc & 1) !== 0, "enemy inside time_stop dome is frozen (CC_STUN)");
  assert.equal(a.cc, 0, "caster inside own time_stop dome is NOT frozen");
});

test("cc.time_stop price: grows with radius, duration, and exempting allies", () => {
  const base = active("t0", [{ block: "cc.time_stop", range: 6, radius: 2.5, seconds: 1.5, alliesFrozen: true }]);
  const wider = active("t1", [{ block: "cc.time_stop", range: 6, radius: 5.5, seconds: 1.5, alliesFrozen: true }]);
  const longer = active("t2", [{ block: "cc.time_stop", range: 6, radius: 2.5, seconds: 4, alliesFrozen: true }]);
  const safeAllies = active("t3", [{ block: "cc.time_stop", range: 6, radius: 2.5, seconds: 1.5, alliesFrozen: false }]);
  assert.ok(total([wider]) > total([base]), "wider radius costs more");
  assert.ok(total([longer]) > total([base]), "longer duration costs more");
  assert.ok(total([safeAllies]) > total([base]), "exempting allies costs more");
});

test("cc.banish resolver: places enemy in hostile stasis (invulnerable + unable to act) and runs onEnd on return", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("ban", [
      {
        block: "del.target_enemy",
        range: 10,
        effects: [
          {
            block: "cc.banish",
            seconds: 1,
            onEnd: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 90, type: "override" }] }],
          },
        ],
      },
    ]),
  ]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "ban", { target: b });
  run(s, 3);
  // During banish, target is invulnerable to incoming damage.
  hit(s, b, 200, a, "override");
  assert.ok(b0 - b.hp < 5, "banished target ignores damage while in stasis");
  // After 1 s banish ends, onEnd explosion hits!
  run(s, 35);
  assert.ok(b0 - b.hp > 70, `onEnd burst resolved when banish ended: lost ${(b0 - b.hp).toFixed(1)}`);
});

test("cc.banish price: grows with duration and onEnd payload", () => {
  const short = active("b1", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cc.banish", seconds: 1 }] }]);
  const long = active("b2", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cc.banish", seconds: 3.5 }] }]);
  const withEnd = active("b3", [{ block: "del.target_enemy", range: 7, effects: [{ block: "cc.banish", seconds: 1, onEnd: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 120 }] }] }] }]);
  assert.ok(total([long]) > total([short]), "longer banish costs more");
  assert.ok(total([withEnd]) > total([short]), "onEnd payload raises banish price");
});

test("frm.stance resolver: raises gainStat while lowering tradeStat simultaneously", () => {
  const s = scene();
  const a = operative(s, A);
  equip(s, A, [active("st", [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 40, tradeStat: "plating", tradeAmount: 15, seconds: 5 }])]);
  place(s, a, 38, 20);
  const wp0 = a.atkDamage;
  const pl0 = a.plating;
  cast(s, A, "st");
  run(s, 3);
  assert.equal(a.atkDamage, wp0 + 40, "gainStat increased");
  assert.equal(a.plating, pl0 - 15, "tradeStat reduced");
});

test("frm.stance price: grows with gainAmount and lowers with larger tradeAmount", () => {
  const base = active("f0", [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 10, seconds: 6 }]);
  const moreGain = active("f1", [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 80, tradeStat: "plating", tradeAmount: 10, seconds: 6 }]);
  const moreTrade = active("f2", [{ block: "frm.stance", gainStat: "weaponPower", gainAmount: 30, tradeStat: "plating", tradeAmount: 50, seconds: 6 }]);
  assert.ok(total([moreGain]) > total([base]), "larger gainAmount costs more");
  assert.ok(total([moreTrade]) < total([base]), "larger tradeAmount lowers price");
});

test("st.steal resolver: drains stat from target and adds equal bonus to caster", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("stl", [{ block: "del.target_enemy", range: 10, effects: [{ block: "st.steal", stat: "weaponPower", pct: 0.2, flat: 10, seconds: 5 }] }])]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const a0 = a.atkDamage;
  const b0 = b.atkDamage; // 50 -> steals 10 + 0.2 * 50 = 20
  cast(s, A, "stl", { target: b });
  run(s, 3);
  assert.equal(a.atkDamage, a0 + 20, "caster gained stolen Weapon Power");
  assert.equal(b.atkDamage, b0 - 20, "target lost stolen Weapon Power");
});

test("st.steal price: grows with pct, flat and duration", () => {
  const base = active("s0", [{ block: "del.target_enemy", range: 7, effects: [{ block: "st.steal", stat: "weaponPower", pct: 0.05, flat: 5, seconds: 2 }] }]);
  const morePct = active("s1", [{ block: "del.target_enemy", range: 7, effects: [{ block: "st.steal", stat: "weaponPower", pct: 0.25, flat: 5, seconds: 2 }] }]);
  const moreFlat = active("s2", [{ block: "del.target_enemy", range: 7, effects: [{ block: "st.steal", stat: "weaponPower", pct: 0.05, flat: 40, seconds: 2 }] }]);
  const longer = active("s3", [{ block: "del.target_enemy", range: 7, effects: [{ block: "st.steal", stat: "weaponPower", pct: 0.05, flat: 5, seconds: 8 }] }]);
  assert.ok(total([morePct]) > total([base]), "higher pct costs more");
  assert.ok(total([moreFlat]) > total([base]), "higher flat costs more");
  assert.ok(total([longer]) > total([base]), "longer duration costs more");
});

test("cd.reset resolver: restores charges on other Programs without resetting itself or another cd.reset", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const nuke = active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 50 }] }]);
  const r1 = active("r1", [{ block: "cd.reset", charges: 1 }]);
  const r2 = active("r2", [{ block: "cd.reset", charges: 1 }]);
  equip(s, A, [nuke, r1, r2]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  cast(s, A, "nuke", { target: b });
  s.world.players[A].programs[2].charges = 0; // r2 spent
  assert.equal(s.world.players[A].programs[0].charges, 0, "nuke spent");
  cast(s, A, "r1");
  run(s, 3);
  assert.equal(s.world.players[A].programs[0].charges, 1, "nuke charge restored by cd.reset");
  assert.equal(s.world.players[A].programs[1].charges, 0, "cd.reset did NOT reset itself");
  assert.equal(s.world.players[A].programs[2].charges, 0, "cd.reset did NOT reset another cd.reset");
});

test("cd.reset price: synergises across the build's other active Programs", () => {
  const reset = active("rst", [{ block: "cd.reset", charges: 1 }], { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 60 }] } });
  const nuke = active("nk", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: 180 }] }]);
  const alone = total([reset]) - total([]);
  const paired = total([reset, nuke]) - total([nuke]);
  assert.ok(paired > alone, `cd.reset costs more alongside expensive active Programs (${paired} > ${alone})`);
});
