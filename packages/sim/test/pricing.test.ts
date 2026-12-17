// The price function P(E) as a whole: its contract (v2 section 7), the reliability axis, uses per minute,
// synergies across the build, drawbacks, and that splitting a behaviour into several Programs is never cheaper.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING, createPreview, createPriceContext, priceBuild } from "../src/index.ts";
import { loadBalance, scene } from "./helpers.ts";
import { HIT_50, active, compiled, price, targeted, total } from "./programs.ts";

const time = (seconds: number, max = 1): unknown => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });
const near = (a: number, b: number, eps: number): boolean => Math.abs(a - b) <= eps;

test("pricing: every coefficient is data, finite, and carries its one-line reason", () => {
  const names = Object.keys(DEFAULT_PRICING.coefficients);
  assert.ok(names.length > 80);
  for (const name of names) {
    const c = DEFAULT_PRICING.coefficients[name];
    assert.ok(Number.isFinite(c.value), name);
    assert.ok(typeof c.why === "string" && c.why.length > 20 && !c.why.includes("\n"), `${name}: one line of reasoning`);
  }
  const s = scene();
  assert.throws(() => createPriceContext(s.ctx.rules, { version: 1, coefficients: {} }, 3), /reactionWindows/);
  const without = { version: 1, coefficients: { ...DEFAULT_PRICING.coefficients } };
  delete (without.coefficients as Record<string, unknown>).stunPerSecond;
  const pc = createPriceContext(s.ctx.rules, without, 3);
  assert.throws(() => priceBuild(pc, {}, [compiled(targeted("z", [{ block: "cc.stun", seconds: 1 }]))]), /no coefficient "stunPerSecond"/);
});

test("pricing: the contract: pure, whole Credits, never negative, the empty build is free", () => {
  assert.equal(total([]), 0);
  const kit = [targeted("a", [HIT_50]), active("b", [{ block: "mob.dash", distance: 6 }])];
  assert.equal(total(kit, { weapon: 2 }), total(kit, { weapon: 2 }), "the same build gives the same number");
  assert.ok(Number.isInteger(total(kit, { weapon: 2 })));
  // A Program that is nothing but drawbacks still costs its floor; the build never goes below zero.
  const burden = active("b", [{ block: "del.self", effects: [{ block: "cc.stun", seconds: 5 }] }]);
  assert.equal(total([burden]), 25);
  // Order of Programs in the build does not matter.
  assert.equal(total([kit[1], kit[0]]), total(kit));
});

test("pricing: the breakdown explains the total: lines per Program and per term add up to it", () => {
  const stun = targeted("stun", [{ block: "cc.stun", seconds: 1 }, { block: "dmg.direct", amount: 90 }], 8, { cost: { block: "res.cost", bandwidth: 40 } });
  const shot = active("shot", [{ block: "del.line", range: 14, width: 1, speed: 14, onHit: [{ block: "dmg.direct", amount: { flat: 100, compute: 0.6 } }] }], { castTime: 0.3 });
  const b = price([stun, shot], { weapon: 2, compute: 3 });
  let sum = 0;
  for (const l of b.lines) if (l.program === "") sum += l.credits;
  for (const p of b.programs) for (const l of p.lines) sum += l.credits;
  assert.ok(near(sum, b.total, 1), `lines ${sum} against total ${b.total}`);
  const stunPrice = b.programs.find((p) => p.id === "stun");
  assert.ok(stunPrice);
  assert.deepEqual(stunPrice.lines.map((l) => `${l.block}: ${l.term.split(":")[0]}`).sort(), ["act.active: base Program fee", "act.active: burst", "act.active: control chains", "act.active: control guarantees", "cc.stun: value", "dmg.direct: on Drones and camps", "dmg.direct: value", "res.cost: runtime cost"]);
  assert.ok(stunPrice.lines.find((l) => l.block === "res.cost")!.credits < 0, "the runtime cost shows as a discount");
  const terms = b.lines.filter((l) => l.program === "").map((l) => l.term);
  assert.ok(terms.includes("attack") && terms.includes("siege") && terms.includes("compute"), "Augments have their terms in the same function");
  assert.ok(b.lines.some((l) => /control synergy/.test(l.term)), "and synergies are named");
  assert.equal(stunPrice.usesPerMinute, 6, "one charge per ten seconds");
});

test("pricing: uses per minute: stored charges count once per fight, recharge during fights for its share", () => {
  const p = (seconds: number, max = 1): { uses: number; g: number } => {
    const q = price([targeted("z", [HIT_50], 10, { charges: time(seconds, max) })]).programs[0];
    return { uses: q.usesPerMinute, g: q.g };
  };
  // g(U) = min(U, fightsPerMinute x charges) + fightShare x U
  const F = DEFAULT_PRICING.coefficients.fightsPerMinute.value;
  const fs = DEFAULT_PRICING.coefficients.fightShare.value;
  assert.deepEqual(p(6), { uses: 10, g: F + fs * 10 });
  assert.ok(near(p(100).g, 0.6 + fs * 0.6, 1e-9) && p(100).uses === 0.6);
  assert.deepEqual(p(6, 3), { uses: 10, g: F * 3 + fs * 10 });
  // An ultimate on 100 s is worth a fraction of the same effect on 6 s.
  const ratio = total([targeted("z", [HIT_50], 10, { charges: time(100) })]) / total([targeted("z", [HIT_50], 10, { charges: time(6) })]);
  assert.ok(ratio > 0.12 && ratio < 0.28, `${ratio}`);
  // No Program is used more often than its wind-up allows.
  const slowCast = price([targeted("z", [HIT_50], 10, { castTime: 2, charges: time(0.5) })]).programs[0];
  assert.ok(near(slowCast.usesPerMinute, 60 / 2.25, 0.01));
});

test("pricing: the reference reaction time follows the mode's command window", () => {
  const balance = loadBalance();
  const scripted = createPreview(balance, DEFAULT_PRICING, 3);
  const human = createPreview(balance, DEFAULT_PRICING, 8);
  assert.ok(near(scripted.reaction, 0.2, 1e-9) && near(human.reaction, 16 / 30, 1e-9));
  const shot = { augments: {}, programs: [active("s", [{ block: "del.line", range: 14, width: 1, speed: 14, affects: ["operative"], onHit: [HIT_50] }], { castTime: 0.2 })] };
  assert.ok(human.price(shot) > scripted.price(shot), "against slower reactions the same shot is more reliable and costs more");
  const aimed = { augments: {}, programs: [targeted("s", [HIT_50])] };
  assert.equal(human.price(aimed), scripted.price(aimed), "targeted delivery does not depend on it");
  assert.equal(scripted.price({ augments: {}, programs: [{ id: "x", root: { block: "nope" } }] }), -1);
});

test("pricing: control elsewhere in the build makes a dodgeable delivery dearer, up to what dodging took away", () => {
  const slowShot = active("shot", [{ block: "del.line", range: 14, width: 1, speed: 10, affects: ["operative"], onHit: [{ block: "dmg.direct", amount: 150 }] }], { castTime: 0.4, charges: time(8) });
  const sureShot = active("shot", [{ block: "del.target_enemy", range: 14, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 150 }] }], { charges: time(8) });
  const stun = targeted("stun", [{ block: "cc.stun", seconds: 1.2 }], 10, { charges: time(8) });
  const slow = targeted("slow", [{ block: "cc.slow", pct: 0.4, seconds: 2 }], 10, { charges: time(8) });
  const synergy = (programs: unknown[]): number => price(programs).lines.filter((l) => /control synergy/.test(l.term)).reduce((s, l) => s + l.credits, 0);
  const apart = total([slowShot]) + total([stun]);
  const together = total([slowShot, stun]);
  assert.ok(together > apart + 50, `together ${together}, apart ${apart}`);
  // The stun turns the skillshot into a sure hit: the synergy is what dodging had taken from the shot.
  const fastShot = active("shot", [{ block: "del.line", range: 14, width: 1, speed: 80, affects: ["operative"], onHit: [{ block: "dmg.direct", amount: 150 }] }], { charges: time(8) });
  // Fully covered, the synergy restores all dodge loss (and the faster zero-cast shot still keeps its own speed/wind-up edge).
  assert.ok(total([slowShot, stun]) > apart + 100 && total([slowShot, stun]) <= total([fastShot, stun]), `${total([slowShot, stun])} against ${total([fastShot, stun])}`);
  assert.equal(synergy([sureShot, stun]), 0, "a delivery that cannot be dodged gains nothing from it");
  assert.ok(synergy([slowShot, slow]) > 0 && synergy([slowShot, slow]) < synergy([slowShot, stun]), "a slow helps less than a stun");
  // A stun carried by the dodgeable shot itself does not make that shot reliable.
  const selfStun = active("shot", [{ block: "del.line", range: 14, width: 1, speed: 10, affects: ["operative"], onHit: [{ block: "dmg.direct", amount: 150 }, { block: "cc.stun", seconds: 1.2 }] }], { castTime: 0.4, charges: time(8) });
  assert.ok(!price([selfStun]).lines.some((l) => /control synergy/.test(l.term)));
});

test("pricing: splitting one behaviour into several Programs is never cheaper", () => {
  const cmp = (whole: unknown[], parts: unknown[], what: string, aug: Record<string, number> = {}): void => {
    const w = total(whole, aug);
    const p = total(parts, aug);
    assert.ok(p >= w - 1, `${what}: split ${p}, whole ${w}`);
  };
  const c = { charges: time(10) };
  // 1. Two effects of one cast, delivered separately.
  cmp(
    [targeted("a", [{ block: "cc.stun", seconds: 1 }, { block: "dmg.direct", amount: 120 }], 10, c)],
    [targeted("a", [{ block: "cc.stun", seconds: 1 }], 10, c), targeted("b", [{ block: "dmg.direct", amount: 120 }], 10, c)],
    "stun and damage",
  );
  // 2. A targeted stun followed by a skillshot: the synergy is the same inside one Program and across two.
  const line = { block: "del.line", range: 14, width: 1, speed: 10, affects: ["operative"], onHit: [{ block: "dmg.direct", amount: 150 }] };
  const stun = { block: "del.target_enemy", range: 10, affects: ["operative"], effects: [{ block: "cc.stun", seconds: 1.2 }] };
  cmp([active("a", [stun, line], c)], [active("a", [stun], c), active("b", [line], c)], "stun then shot");
  // 3. One Program with two charges against two Programs with one charge at half the rate each.
  cmp(
    [targeted("a", [HIT_50], 10, { charges: time(10, 2) })],
    [targeted("a", [HIT_50], 10, { charges: time(20) }), targeted("b", [HIT_50], 10, { charges: time(20) })],
    "charges",
  );
  // 4. One big hit against two small ones.
  cmp([targeted("a", [{ block: "dmg.direct", amount: 200 }], 10, c)], [targeted("a", [{ block: "dmg.direct", amount: 100 }], 10, c), targeted("b", [{ block: "dmg.direct", amount: 100 }], 10, c)], "magnitude");
  // 5. A stat bought as an Augment against the same stat spread over always-on passives.
  const passive = (id: string, amount: number): unknown => ({ id, root: { block: "act.passive", standing: [{ block: "st.buff", stat: "weaponPower", amount }] } });
  cmp([], [passive("a", 15), passive("b", 15), passive("c", 15), passive("d", 15)], "stat as passives", { fireRate: 6 });
  assert.ok(total([passive("a", 60)], { fireRate: 6 }) >= total([], { fireRate: 6, weapon: 4 }), "and not cheaper than the Augment");
  // 6. A zone with two effects against two zones with one each.
  const zone = (effects: unknown[]): unknown => ({ block: "del.circle", range: 10, radius: 1, atPoint: [{ block: "wld.zone", radius: 3, seconds: 4, effects }] });
  cmp(
    [active("a", [zone([{ block: "dmg.direct", amount: 20 }, { block: "cc.slow", pct: 0.3, seconds: 1 }])], c)],
    [active("a", [zone([{ block: "dmg.direct", amount: 20 }])], c), active("b", [zone([{ block: "cc.slow", pct: 0.3, seconds: 1 }])], c)],
    "zone effects",
  );
  // 7. A drawback cannot be moved to where it discounts more: the self-slow belongs to the Program that has it.
  const selfSlow = { block: "del.self", effects: [{ block: "cc.slow", pct: 0.5, seconds: 2 }] };
  cmp(
    [active("a", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300 }] }, selfSlow], c)],
    [targeted("a", [{ block: "dmg.direct", amount: 300 }], 10, c), active("b", [selfSlow], c)],
    "drawback",
  );
  // 8. An on-hit Daemon and a proc-carrying Program, merged or apart.
  const daemon = { id: "d", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 20 }] } } };
  const multi = (id: string, shots: number): unknown => ({ id, proc: 1, root: { block: "act.active", charges: time(10), do: [{ block: "del.delay", seconds: 0.1, repeat: shots, interval: 0.1, then: [{ block: "del.target_enemy", range: 10, effects: [HIT_50] }] }] } });
  cmp([daemon, multi("a", 4)], [daemon, multi("a", 2), multi("b", 2)], "proc hits");
});

test("pricing: scaling follows the purchased stats, in both orders of purchase", () => {
  const scaling = targeted("z", [{ block: "dmg.direct", amount: { flat: 20, weaponPower: 1.5 } }]);
  const flat = targeted("z", [{ block: "dmg.direct", amount: 95 }]);
  // At the regulation Weapon Power of 50 both deal 95 and cost the same.
  assert.equal(total([scaling]), total([flat]));
  // With weapon Augments the scaling Program is worth more: the build pays for the combination.
  const cross = total([scaling], { weapon: 6 }) - total([], { weapon: 6 }) - total([scaling]);
  assert.ok(cross > 100, `the cross term: ${cross}`);
  assert.ok(Math.abs(total([flat], { weapon: 6 }) - (total([], { weapon: 6 }) + total([flat]))) <= 1, "a flat Program has none (but for the one rounding)");
});

test("pricing: the ordering holds: a skillshot is the base; targeted, piercing and effects each cost extra", () => {
  const c = { charges: time(8) };
  const base = total([active("s", [{ block: "del.line", range: 12, width: 1.2, speed: 16, onHit: [{ block: "dmg.direct", amount: 100 }] }], { castTime: 0.25, ...c })]);
  const pierce = total([active("s", [{ block: "del.line", range: 12, width: 1.2, speed: 16, hit: { block: "hit.pierce" }, onHit: [{ block: "dmg.direct", amount: 100 }] }], { castTime: 0.25, ...c })]);
  const withSlow = total([active("s", [{ block: "del.line", range: 12, width: 1.2, speed: 16, onHit: [{ block: "dmg.direct", amount: 100 }, { block: "cc.slow", pct: 0.4, seconds: 2 }] }], { castTime: 0.25, ...c })]);
  const withStun = total([active("s", [{ block: "del.line", range: 12, width: 1.2, speed: 16, onHit: [{ block: "dmg.direct", amount: 100 }, { block: "cc.stun", seconds: 1.5 }] }], { castTime: 0.25, ...c })]);
  const aimed = total([targeted("s", [{ block: "dmg.direct", amount: 100 }], 12, c)]);
  const aimedStun = total([targeted("s", [{ block: "dmg.direct", amount: 100 }, { block: "cc.stun", seconds: 1.5 }], 12, c)]);
  assert.ok(base < pierce && base < withSlow && withSlow < withStun, `${base} ${pierce} ${withSlow} ${withStun}`);
  assert.ok(aimed > base * 1.5, `targeted costs a clear premium: ${aimed} against ${base}`);
  assert.ok(aimedStun > withStun && aimedStun > aimed, "instant targeted hard control is the dearest of these");
  // A first Program is affordable from the starting Credits.
  assert.ok(base > 100 && base <= 500, `the base skillshot costs ${base}`);
});
