// Effect blocks: dmg.direct, dmg.dot, dmg.execute, cc.slow, cc.stun, cc.root, cc.airborne, cc.knockback,
// cc.pull, def.heal, def.shield, st.buff, st.debuff, vis.reveal, mob.dash, mob.blink, mob.leap, mob.haste,
// mob.teleport. One resolver test and one price test per block, named by block id.
import assert from "node:assert/strict";
import { test } from "node:test";
import { CC_AIRBORNE, CC_ROOT, CC_STUN, DEFAULT_PRICING, seenByTeam } from "../../src/index.ts";
import { hit, operative, orderAttack, place, run, send, structure } from "../helpers.ts";
import { A, B, HIT_50, active, cast, damageTo, duel, equip, errorsOf, lineCredits, price, recharge, runLog, targeted, total, totalDamage, withoutBurst } from "../programs.ts";

const near = (a: number, b: number, eps = 1e-6): boolean => Math.abs(a - b) <= eps;

// ---- damage -----------------------------------------------------------------------------------------------------

test("dmg.direct resolver: type decides the defence; scaling reads the owner's stats when the effect resolves", () => {
  const s = duel();
  const a = operative(s, A);
  const b = operative(s, B);
  const dmg = (id: string, o: Record<string, unknown>): unknown => targeted(id, [{ block: "dmg.direct", ...o }]);
  equip(
    s,
    A,
    [
      dmg("tech", { amount: 120 }),
      dmg("kin", { amount: 120, type: "kinetic" }),
      dmg("true", { amount: 120, type: "override" }),
      dmg("scale", { amount: { flat: 10, weaponPower: 1, compute: 0.5, maxIntegrity: 0.1 }, type: "override" }),
      dmg("slowscale", { amount: { weaponPower: 1 }, type: "override" }),
    ] as never,
    { compute: 2 },
  );
  b.basePlating = 50;
  b.plating = 50;
  assert.ok(near(totalDamage(cast(s, A, "tech", { target: b }).log, b), 100), "120 Tech against 20 Firewall");
  assert.ok(near(totalDamage(cast(s, A, "kin", { target: b }).log, b), 80), "120 Kinetic against 50 Plating");
  assert.equal(totalDamage(cast(s, A, "true", { target: b }).log, b), 120, "Override ignores both");
  // 10 + 50 Weapon Power + 0.5 x 40 Compute + 0.1 x 600 Integrity.
  assert.equal(totalDamage(cast(s, A, "scale", { target: b }).log, b), 140);
  // Read at resolution: a buff that arrives during the wind-up counts, though the cast began without it.
  equip(s, A, [targeted("slowscale", [{ block: "dmg.direct", amount: { weaponPower: 1 }, type: "override" }], 10, { castTime: 0.5 })]);
  cast(s, A, "slowscale", { target: b });
  a.baseAtkDamage = 200;
  a.atkDamage = 200;
  assert.equal(totalDamage(runLog(s, 20), b), 200);
});

test("dmg.direct resolver: a share of the target's Integrity is read at that moment and capped against non-Operatives", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [
    targeted("max", [{ block: "dmg.direct", pctOf: "max", pct: 0.1, type: "override" }]),
    targeted("cur", [{ block: "dmg.direct", pctOf: "current", pct: 0.5, type: "override" }]),
    targeted("mis", [{ block: "dmg.direct", pctOf: "missing", pct: 0.5, type: "override" }]),
    active("node", [{ block: "del.target_enemy", range: 20, affects: ["structure"], effects: [{ block: "dmg.direct", pctOf: "max", pct: 0.5, type: "override" }] }]),
  ]);
  b.hp = 400;
  assert.equal(totalDamage(cast(s, A, "max", { target: b }).log, b), 60);
  b.hp = 400;
  assert.ok(near(totalDamage(cast(s, A, "cur", { target: b }).log, b), 200, 1));
  b.hp = 400;
  assert.ok(near(totalDamage(cast(s, A, "mis", { target: b }).log, b), 100, 1));
  const node = structure(s, "B.mid.outer");
  place(s, operative(s, A), 44, 17);
  const dealt = totalDamage(cast(s, A, "node", { target: node }).log, node);
  assert.equal(dealt, 150, "capped at 300, and Program damage on structures is halved");
  assert.match(errorsOf(targeted("x", [{ block: "dmg.direct" }])).join("\n"), /deals no damage/);
});

test("dmg.direct price: more damage costs more; scaling follows the purchased stats; Override costs most", () => {
  const p = (o: Record<string, unknown>, aug: Record<string, number> = {}): number => total([targeted("z", [{ block: "dmg.direct", ...o }])], aug) - total([], aug);
  const plainOf = (o: Record<string, unknown>): number => withoutBurst([targeted("z", [{ block: "dmg.direct", ...o }])]) - withoutBurst([]) - 25;
  assert.ok(near(plainOf({ amount: 200 }) / plainOf({ amount: 100 }), 2, 0.02), "linear in the amount before the burst term");
  assert.ok(p({ amount: 200 }) - 25 > 2 * (p({ amount: 100 }) - 25), "more than linear with it: damage per fight beyond burstFree is priced squared on top");
  assert.ok(p({ amount: 100, type: "override" }) > p({ amount: 100 }) && p({ amount: 100 }) > p({ amount: 100, type: "kinetic" }));
  assert.ok(p({ amount: { weaponPower: 1 } }, { weapon: 4 }) > p({ amount: { weaponPower: 1 } }) * 2, "the same Program costs more on a build with more Weapon Power");
  assert.ok(p({ amount: { compute: 1 } }) > 25, "Compute scaling carries a base scaling-potential fee even at 0 Compute");
  assert.ok(p({ amount: { compute: 1 } }, { compute: 5 }) > p({ amount: { compute: 1 } }) + 100);
  assert.ok(p({ pctOf: "max", pct: 0.1 }) > p({ pctOf: "current", pct: 0.1 }));
});

test("dmg.dot resolver: pulses for its duration, reads the target anew each pulse, refreshes instead of stacking", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [
    targeted("burn", [{ block: "dmg.dot", amount: 40, seconds: 2, interval: 0.5, type: "override" }]),
    targeted("rot", [{ block: "dmg.dot", pctOf: "current", pct: 0.2, seconds: 2, interval: 1, type: "override" }]),
  ]);
  const c = cast(s, A, "burn", { target: b }, 100);
  const pulses = damageTo(c.log, b);
  assert.equal(pulses.length, 4, "four pulses of 20 over two seconds");
  assert.ok(near(totalDamage(c.log, b), 80));
  assert.equal(pulses[0].instance.sourceKind, "dot");
  assert.equal(pulses[0].instance.directHit, false, "a pulse is not a hit");
  // Refresh: a second application half-way does not double the pulses, it restarts the duration.
  recharge(s, A);
  let log = cast(s, A, "burn", { target: b }, 20).log;
  recharge(s, A);
  log = log.concat(cast(s, A, "burn", { target: b }, 100).log);
  assert.ok(near(totalDamage(log, b), 20 + 80), `one pulse of the first, four of the second: ${totalDamage(log, b)}`);
  b.hp = 500;
  b.baseRegen = 0;
  b.regen = 0;
  const rot = damageTo(cast(s, A, "rot", { target: b }, 70).log, b);
  assert.ok(near(rot[0].amount, 100) && near(rot[1].amount, 80), "20 % of 500, then 20 % of the 400 that are left");
});

test("dmg.dot price: the same total over time costs less than at once", () => {
  const dot = total([targeted("z", [{ block: "dmg.dot", amount: 50, seconds: 2 }])]);
  const direct = total([targeted("z", [{ block: "dmg.direct", amount: 100 }])]);
  assert.ok(dot < direct && dot > direct * 0.7);
});

test("dmg.execute resolver: kills at or below the threshold, shields and all; does nothing above it", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [targeted("end", [{ block: "dmg.execute", threshold: 0.25 }])]);
  equip(s, B, [active("ward", [{ block: "def.shield", amount: 500, seconds: 10 }])]);
  b.hp = 200;
  assert.equal(totalDamage(cast(s, A, "end", { target: b }).log, b), 0, "200 of 600 is above a quarter");
  b.hp = 140;
  cast(s, B, "ward", {}, 1);
  assert.equal(b.shield, 500);
  recharge(s, A);
  cast(s, A, "end", { target: b }, 1);
  assert.equal(b.alive, false, "below a quarter: dead, the shield does not save it");
  assert.equal(s.world.players[A].kills, 1);
});

test("dmg.execute price: a higher threshold costs more", () => {
  const ex = (threshold: number): number => total([targeted("z", [{ block: "dmg.execute", threshold }])]);
  assert.ok(ex(0.3) > ex(0.1) * 2);
});

// ---- crowd control ----------------------------------------------------------------------------------------------

test("cc.slow resolver: takes a share of the speed for its duration; the strongest slow applies", () => {
  const s = duel();
  const b = operative(s, B);
  equip(s, A, [targeted("s30", [{ block: "cc.slow", pct: 0.3, seconds: 2 }]), targeted("s60", [{ block: "cc.slow", pct: 0.6, seconds: 1 }])]);
  cast(s, A, "s30", { target: b }, 1);
  assert.ok(near(b.speed, (5 / 30) * 0.7));
  cast(s, A, "s60", { target: b }, 1);
  assert.ok(near(b.speed, (5 / 30) * 0.4), "not 0.7 x 0.4");
  run(s, 35);
  assert.ok(near(b.speed, (5 / 30) * 0.7), "the weaker, longer one is still there");
  run(s, 40);
  assert.equal(b.speed, 5 / 30);
  assert.equal(structure(s, "B.mid.outer").statusCount, 0);
});

test("cc.slow price: stronger and longer cost more", () => {
  const slow = (pct: number, seconds: number): number => total([targeted("z", [{ block: "cc.slow", pct, seconds }])]);
  assert.ok(slow(0.6, 2) > slow(0.3, 2) && slow(0.3, 4) > slow(0.3, 2));
});

test("cc.stun resolver: no movement, no attacks, no casts, for its duration; longer with distance if asked", () => {
  const s = duel(5, { balance: { programs: { controlFatigueSeconds: 0 } } });
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    targeted("stun", [{ block: "cc.stun", seconds: 1 }]),
    active("arrow", [{ block: "del.line", range: 20, width: 1, speed: 30, onHit: [{ block: "cc.stun", seconds: 0.5, perMetre: 0.2, maxSeconds: 3 }] }]),
  ]);
  equip(s, B, [targeted("zap", [HIT_50])]);
  send(s, B, { type: "move", x: 60, y: 17 });
  cast(s, A, "stun", { target: b }, 1);
  assert.equal(b.cc & CC_STUN, CC_STUN);
  const x = b.x;
  assert.equal(cast(s, B, "zap", { target: a }).reason, "disabled");
  run(s, 20);
  assert.equal(b.x, x, "it does not move");
  run(s, 15);
  assert.equal(b.cc, 0);
  assert.ok(b.x > x, "afterwards its move order is carried out");
  // Attacks: an attack order given during a stun is accepted and carried out when the stun ends.
  place(s, b, 41, 17);
  recharge(s, A);
  cast(s, A, "stun", { target: b }, 1);
  orderAttack(s, B, a);
  run(s, 20);
  assert.equal(a.hp, 600, "it does not attack while stunned");
  run(s, 30);
  assert.ok(a.hp < 600, "and does once the stun is over");
  // Distance scaling: wait past the 10 s hard-CC rolling window, then hit after 9.5 m of flight -> 0.5 + 0.2 x 9.5 = 2.4 s.
  send(s, B, { type: "stop" });
  run(s, 300);
  place(s, b, 46.5, 17);
  cast(s, A, "arrow", { x: 60, y: 17 }, 12);
  const stun = s.world.statuses.find((q) => q.kind === "stun" && q.targetId === b.id);
  assert.ok(stun, "stunned by the arrow");
  const secs = (stun.until - s.world.tick + 3) / 30;
  assert.ok(secs > 2.3 && secs < 2.6, `about 2.4 s: ${secs}`);
});

test("cc.stun price: a second of stun is worth the second it denies (stunPerSecond points of damage), and costs more than in proportion to its length", () => {
  const k = (name: string): number => DEFAULT_PRICING.coefficients[name].value;
  const b = price([targeted("z", [{ block: "cc.stun", seconds: 1 }, { block: "dmg.direct", amount: 100, type: "override" }])]);
  const stun = lineCredits(b, "z", "cc.stun");
  // The value line of the damage on Operatives: 100 points of Override, which arrive in full plus overridePremium.
  const dmg = b.programs[0].lines.filter((l) => l.block === "dmg.direct" && l.term === "value").reduce((sum, l) => sum + l.credits, 0);
  assert.ok(near(stun / dmg, k("stunPerSecond") / (100 * k("overridePremium")), 1e-9), `${stun} against ${dmg}`);
  const stunOf = (seconds: number): ReturnType<typeof price> => price([targeted("z", [{ block: "cc.stun", seconds }])]);
  assert.ok(near(lineCredits(stunOf(2), "z", "cc.stun"), 2 * lineCredits(stunOf(1), "z", "cc.stun"), 1e-6), "the stun's own line is linear in its length");
  assert.ok(stunOf(2).total > stunOf(1).total * 1.8, "the control terms of the build make the whole more than linear");
});

test("cc.root resolver: no movement, but attacks and casts go on; dashes are refused, blinks are not", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("root", [{ block: "cc.root", seconds: 2 }])]);
  equip(s, B, [targeted("zap", [HIT_50]), active("dash", [{ block: "mob.dash", distance: 5 }]), active("blink", [{ block: "mob.blink", distance: 5 }])]);
  send(s, B, { type: "move", x: 60, y: 17 });
  cast(s, A, "root", { target: b }, 1);
  assert.equal(b.cc & CC_ROOT, CC_ROOT);
  const x = b.x;
  assert.equal(cast(s, B, "zap", { target: a }).reason, null, "a rooted Operative casts");
  assert.equal(cast(s, B, "dash", { x: 60, y: 17 }).reason, "rooted");
  assert.equal(b.x, x);
  assert.equal(cast(s, B, "blink", { x: 60, y: 17 }, 1).reason, null);
  assert.ok(near(b.x, x + 5, 0.3), "the blink works");
});

test("cc.root price: a root costs less than a stun of the same length", () => {
  assert.ok(total([targeted("z", [{ block: "cc.root", seconds: 1.5 }])]) < total([targeted("z", [{ block: "cc.stun", seconds: 1.5 }])]));
});

test("cc.airborne resolver: a knock-up disables like a stun and is its own class", () => {
  const s = duel(5);
  const b = operative(s, B);
  equip(s, A, [targeted("up", [{ block: "cc.airborne", seconds: 1 }])]);
  equip(s, B, [targeted("zap", [HIT_50])]);
  cast(s, A, "up", { target: b }, 1);
  assert.equal(b.cc, CC_AIRBORNE);
  assert.equal(cast(s, B, "zap", { target: operative(s, A) }).reason, "disabled");
  run(s, 30);
  assert.equal(b.cc, 0);
});

test("cc.airborne price: a knock-up costs a little more than a stun", () => {
  const up = total([targeted("z", [{ block: "cc.airborne", seconds: 1 }])]);
  const stun = total([targeted("z", [{ block: "cc.stun", seconds: 1 }])]);
  assert.ok(up > stun && up < stun * 1.3);
});

test("cc.knockback resolver: pushes away from where the delivery came from, stops at walls, interrupts", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("shove", [{ block: "cc.knockback", distance: 6, speed: 30 }])]);
  equip(s, B, [targeted("zap", [HIT_50], 10, { castTime: 1 })]);
  cast(s, B, "zap", { target: a });
  assert.ok(s.world.players[B].casting !== null);
  cast(s, A, "shove", { target: b }, 12);
  assert.ok(near(b.x, 47, 0.2) && near(b.y, 17, 0.2), `pushed 6 m along the line from caster to target: ${b.x}, ${b.y}`);
  assert.equal(s.world.players[B].casting, null, "the push interrupted its wind-up");
  // Against a wall: pushed up from y = 15, the lane ends at y = 14.
  place(s, a, 41, 18);
  place(s, b, 41, 15.5);
  recharge(s, A);
  cast(s, A, "shove", { target: b }, 12);
  assert.ok(b.y > 14.2 && b.y < 15.5, `stopped by the wall: ${b.y}`);
});

test("cc.knockback price: a longer push costs more", () => {
  const push = (distance: number): number => total([targeted("z", [{ block: "cc.knockback", distance }])]);
  assert.ok(push(8) > push(2) * 2);
});

test("cc.pull resolver: pulls toward the owner and stops a gap in front", () => {
  const s = duel(9);
  const b = operative(s, B);
  equip(s, A, [active("hook", [{ block: "del.line", range: 12, width: 1, speed: 30, onHit: [{ block: "cc.pull", distance: 20, gap: 1.5, speed: 30 }] }])]);
  cast(s, A, "hook", { x: 60, y: 17 }, 25);
  assert.ok(near(b.x, 37.5, 0.2), `1.5 m in front of the owner at x = 36: ${b.x}`);
});

test("cc.pull price: a pull costs more than a push of the same length", () => {
  assert.ok(total([targeted("z", [{ block: "cc.pull", distance: 6 }])]) > total([targeted("z", [{ block: "cc.knockback", distance: 6 }])]));
});

// ---- healing, shields, stats, vision ------------------------------------------------------------------------------

test("def.heal resolver: restores Integrity at once or over time, never above the maximum, never for an enemy", () => {
  const s = duel(5);
  const a = operative(s, A);
  equip(s, A, [active("mend", [{ block: "def.heal", amount: { flat: 50, maxIntegrity: 0.1 } }]), active("drip", [{ block: "def.heal", amount: 120, seconds: 2 }])]);
  a.baseRegen = 0;
  a.regen = 0;
  a.hp = 300;
  cast(s, A, "mend", {}, 1);
  assert.equal(a.hp, 410, "50 + 10 % of 600");
  a.hp = 590;
  recharge(s, A);
  cast(s, A, "mend", {}, 1);
  assert.equal(a.hp, 600);
  a.hp = 300;
  cast(s, A, "drip", {}, 31);
  assert.ok(a.hp > 345 && a.hp < 375, `half of it after a second: ${a.hp}`);
  run(s, 60);
  assert.ok(near(a.hp, 420, 0.01), `all of it after two: ${a.hp}`);
});

test("def.heal price: a point healed costs about what a point of targeted damage costs, by the share of its uses that count", () => {
  const heal = total([active("z", [{ block: "def.heal", amount: 100 }])]);
  // Against what a point of targeted damage costs on Operatives alone (damage on Drones is a term of its own),
  // before the burst term: that reads damage per fight on Operatives, which a heal does not deal.
  const dmg = withoutBurst([active("z", [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 100, type: "override" }] }])]);
  // A heal counts a share of all its uses (healUseShare: 0.55 until balance round 2, all of them since), damage
  // the uses that fall into fights; at 0.55 the two stood level.
  const share = DEFAULT_PRICING.coefficients.healUseShare.value / 0.55;
  assert.ok(heal > dmg * 0.7 * share && heal < dmg * 1.3 * share, `${heal} against ${dmg} at a share of ${share}`);
});

test("def.shield resolver: takes damage before Integrity, whatever the type, and expires", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("ward", [{ block: "def.shield", amount: 100, seconds: 3 }])]);
  a.baseRegen = 0;
  a.regen = 0;
  cast(s, A, "ward", {}, 1);
  assert.equal(a.shield, 100);
  hit(s, a, 60, b);
  assert.deepEqual([a.shield, a.hp], [40, 600]);
  hit(s, a, 60, b);
  assert.deepEqual([a.shield, a.hp], [0, 580], "what is left over reaches Integrity");
  recharge(s, A);
  cast(s, A, "ward", {}, 1);
  run(s, 95);
  assert.equal(a.shield, 0, "expired");
});

test("def.shield price: a shield costs a little less than a heal of the same size", () => {
  const shield = total([active("z", [{ block: "def.shield", amount: 100, seconds: 3 }])]);
  const heal = total([active("z", [{ block: "def.heal", amount: 100 }])]);
  // A heal counts for most of its uses, in and out of fights; a shield only for the fights it is timed into.
  assert.ok(shield < heal && shield > heal * 0.45, `${shield} against ${heal}`);
  assert.ok(total([active("z", [{ block: "def.shield", amount: 100, seconds: 0.5 }])]) < shield, "a very short shield is cheaper");
});

test("st.buff resolver: raises a stat for its duration; buffs from different blocks add up", () => {
  const s = duel(5);
  const a = operative(s, A);
  equip(s, A, [
    active("fury", [{ block: "st.buff", stat: "weaponPower", amount: 20, seconds: 2 }, { block: "st.buff", stat: "fireRate", amount: 1, seconds: 2 }]),
    active("more", [{ block: "st.buff", stat: "weaponPower", amount: 5, seconds: 2 }, { block: "st.buff", stat: "plating", amount: 30, seconds: 2 }]),
  ]);
  cast(s, A, "fury", {}, 1);
  cast(s, A, "more", {}, 1);
  assert.deepEqual([a.atkDamage, a.atkCooldown, a.plating], [75, 15, 50]);
  run(s, 70);
  assert.deepEqual([a.atkDamage, a.atkCooldown, a.plating], [50, 30, 20]);
  assert.match(errorsOf(active("x", [{ block: "st.buff", stat: "fireRate", amount: 50 }])).join("\n"), /at most 3/);
});

test("st.buff price: a timed buff never costs more than having the stat for good", () => {
  const forGood = total([], { weapon: 2 });
  const short = total([active("z", [{ block: "st.buff", stat: "weaponPower", amount: 30, seconds: 3 }], { charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 30 }] } })]);
  const always = total([active("z", [{ block: "st.buff", stat: "weaponPower", amount: 30, seconds: 60 }])]);
  assert.ok(short < forGood * 0.5, `${short} against ${forGood}`);
  assert.ok(always <= forGood + 26, `permanent uptime costs the stat: ${always} against ${forGood}`);
});

test("st.debuff resolver: lowers a stat of the target; defences below zero count as zero", () => {
  const s = duel(5);
  const b = operative(s, B);
  equip(s, A, [targeted("shred", [{ block: "st.debuff", stat: "plating", amount: 50, seconds: 2 }]), targeted("kin", [{ block: "dmg.direct", amount: 100, type: "kinetic" }])]);
  cast(s, A, "shred", { target: b }, 1);
  assert.equal(b.plating, -30);
  assert.equal(totalDamage(cast(s, A, "kin", { target: b }).log, b), 100, "no mitigation, and no bonus damage either");
  run(s, 70);
  assert.equal(b.plating, 20);
});

test("st.debuff price: priced per point and second", () => {
  const d = (amount: number, seconds: number): number => total([targeted("z", [{ block: "st.debuff", stat: "plating", amount, seconds }])]);
  assert.ok(near(d(40, 4) / d(20, 4), 2, 0.1) && d(20, 8) > d(20, 4));
});

test("vis.reveal resolver: the unit is seen by the owner's team wherever it goes, for the duration", () => {
  const s = duel(8);
  const b = operative(s, B);
  equip(s, A, [targeted("tag", [{ block: "vis.reveal", seconds: 3 }])]);
  cast(s, A, "tag", { target: b }, 1);
  place(s, b, 72, 20);
  run(s, 2);
  assert.ok(seenByTeam(b, 0), "36 m away, far outside vision, and still seen");
  run(s, 100);
  assert.ok(!seenByTeam(b, 0), "the mark has run out");
});

test("vis.reveal price: information is priced high", () => {
  const reveal = total([targeted("z", [{ block: "vis.reveal", seconds: 4 }])]);
  // Against the plain value of a second of stun (what the stun enables is priced on top of that, across the build).
  const stun = lineCredits(price([targeted("z", [{ block: "cc.stun", seconds: 1 }])]), "z", "cc.stun");
  assert.ok(reveal > stun * 0.8);
});

// ---- movement ---------------------------------------------------------------------------------------------------

test("mob.dash resolver: moves the owner fast toward the aim, toward a unit up to contact, or away; walls stop it", () => {
  const s = duel(8);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("dash", [{ block: "mob.dash", distance: 6, speed: 30 }]),
    active("gap", [{ block: "del.target_enemy", range: 10, effects: [{ block: "mob.dash", distance: 12, speed: 60, toward: "target" }] }]),
    active("back", [{ block: "mob.dash", distance: 4, speed: 30, toward: "away" }]),
  ]);
  cast(s, A, "dash", { x: 50, y: 17 }, 8);
  assert.ok(near(a.x, 42, 0.05) && near(a.y, 17, 0.05), `6 m in 6 ticks: ${a.x}`);
  cast(s, A, "back", { x: 50, y: 17 }, 8);
  assert.ok(near(a.x, 38, 0.05));
  cast(s, A, "gap", { target: b }, 8);
  assert.ok(near(a.x, 43, 0.3), `up to contact with the target at 44: ${a.x}`);
  place(s, a, 40, 15);
  recharge(s, A);
  cast(s, A, "dash", { x: 40, y: 0 }, 10);
  assert.ok(a.y > 14.2, `a wall stops a dash: ${a.y}`);
});

test("mob.dash price: priced per metre; a slow dash costs less", () => {
  const dash = (distance: number, speed = 30): number => total([active("z", [{ block: "mob.dash", distance, speed }])]) - 25;
  assert.ok(near(dash(8) / dash(4), 2, 0.1));
  assert.ok(dash(6, 12) < dash(6));
});

test("mob.blink resolver: instant, through walls, onto the furthest legal point", () => {
  const s = duel(8);
  const a = operative(s, A);
  equip(s, A, [active("blink", [{ block: "mob.blink", distance: 12 }])]);
  // From the lane at (40, 15) across the wall into the alley at y = 6.
  place(s, a, 40, 15);
  cast(s, A, "blink", { x: 40, y: 6 }, 0);
  assert.ok(near(a.x, 40, 0.01) && near(a.y, 6, 0.3), `through the wall: ${a.y}`);
  // Aimed into the wall: it lands on the last legal point before it.
  place(s, a, 40, 15);
  recharge(s, A);
  cast(s, A, "blink", { x: 40, y: 11 }, 0);
  assert.ok(a.y >= 14.4 && a.y < 15, `not inside the wall: ${a.y}`);
});

test("mob.blink price: a blink costs about twice a dash of the same length", () => {
  const blink = total([active("z", [{ block: "mob.blink", distance: 6 }])]);
  const dash = total([active("z", [{ block: "mob.dash", distance: 6 }])]);
  assert.ok(blink > dash * 1.8 && blink < dash * 2.2);
});

test("mob.leap resolver: jumps over a wall with a travel time and cannot be pushed in the air", () => {
  const s = duel(8);
  const a = operative(s, A);
  equip(s, A, [active("leap", [{ block: "mob.leap", distance: 12, speed: 15 }])]);
  equip(s, B, [targeted("shove", [{ block: "cc.knockback", distance: 6 }], 30)]);
  place(s, a, 40, 15);
  place(s, operative(s, B), 40, 20);
  cast(s, A, "leap", { x: 40, y: 6 }, 3);
  assert.ok(a.y < 15 && a.y > 6.5, "on its way");
  cast(s, B, "shove", { target: a }, 30);
  assert.ok(near(a.y, 6, 0.3) && near(a.x, 40, 0.1), `landed where it aimed, the push did nothing: ${a.x}, ${a.y}`);
});

test("mob.leap price: between a dash and a blink", () => {
  const leap = total([active("z", [{ block: "mob.leap", distance: 6 }])]);
  assert.ok(leap > total([active("z", [{ block: "mob.dash", distance: 6 }])]) && leap < total([active("z", [{ block: "mob.blink", distance: 6 }])]));
});

test("mob.haste resolver: more speed for a while; the strongest haste applies and a slow multiplies with it", () => {
  const s = duel(8);
  const a = operative(s, A);
  equip(s, A, [active("run", [{ block: "mob.haste", pct: 0.5, seconds: 2 }])]);
  equip(s, B, [targeted("slow", [{ block: "cc.slow", pct: 0.5, seconds: 2 }])]);
  cast(s, A, "run", {}, 1);
  assert.ok(near(a.speed, (5 / 30) * 1.5));
  cast(s, B, "slow", { target: a }, 1);
  assert.ok(near(a.speed, (5 / 30) * 0.75));
  run(s, 70);
  assert.equal(a.speed, 5 / 30);
});

test("mob.haste price: always-on speed is priced like the mobility Augment", () => {
  const passive = { id: "z", root: { block: "act.passive", standing: [{ block: "mob.haste", pct: 0.1 }] } };
  // +10 % of 5 m/s is two levels of the mobility Augment.
  assert.ok(Math.abs(total([passive]) - total([], { mobility: 2 })) <= 26);
  assert.ok(total([active("z", [{ block: "mob.haste", pct: 0.5, seconds: 3 }])]) > 25);
});

test("mob.teleport resolver: behind a channel it is the Uplink, the way back to the base", () => {
  const s = duel(8);
  const a = operative(s, A);
  const uplink = { id: "uplink", root: { block: "act.channel", seconds: 4, breaksOnDamage: true, charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 30 }] }, onComplete: [{ block: "mob.teleport", to: "base" }] } };
  equip(s, A, [uplink]);
  send(s, A, { type: "attack", target: 0 });
  assert.equal(cast(s, A, "uplink", {}, 100).reason, null);
  assert.ok(near(a.x, 36) && near(a.y, 17), "still channelling after 3.3 s");
  run(s, 25);
  assert.deepEqual([a.x, a.y], [6, 18], "at its spawn point");
});

test("mob.teleport price: the Uplink is a cheap Program", () => {
  const uplink = { id: "uplink", root: { block: "act.channel", seconds: 6, breaksOnDamage: true, charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 30 }] }, onComplete: [{ block: "mob.teleport", to: "base" }] } };
  const p = total([uplink]);
  assert.ok(p >= 25 && p <= 120, `cheap, but not free: ${p}`);
});
