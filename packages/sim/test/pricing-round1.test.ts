// The terms balance round 1 added to P(E) or changed: the burst term, the held seconds
// per fight that carry no chain surcharge, the cap on further targets by team size, areas on waves under the wave
// rule, the share of fire rate the attack terms count, the cap on empowered attacks, and the ground a zone takes.
// Wherever a test needs a number it reads it from the pricing data, so the tests follow the coefficients. Two of
// the mechanisms ship switched off by their value (chainFreeSeconds 0, fireRateShare 1): their tests set the
// coefficient themselves and check that the shipped value leaves them off.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING, createPriceContext, priceBuild } from "../src/index.ts";
import type { PricingData } from "../src/index.ts";
import { scene } from "./helpers.ts";
import { BURST, HIT_50, active, price, targeted, termCredits, total, withCoefficients } from "./programs.ts";
import type { PriceOptions } from "./programs.ts";

type Breakdown = ReturnType<typeof price>;

const k = (name: string): number => DEFAULT_PRICING.coefficients[name].value;

/** True if two numbers agree to a relative 1e-9 (or an absolute 1e-9 near zero). */
const close = (a: number, b: number): boolean => Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b));

/** Credits of the lines of one block with one term, over every Program of the breakdown. */
function line(b: Breakdown, block: string, term: string): number {
  let sum = 0;
  for (const p of b.programs) for (const l of p.lines) if (l.block === block && l.term === term) sum += l.credits;
  return sum;
}

/** A targeted Program at 10 m that deals `amount` Override damage. */
const zap = (id: string, amount: number): unknown => targeted(id, [{ block: "dmg.direct", amount, type: "override" }]);

const ON_DRONES = "on Drones and camps";
const CHAINS = "control chains: held seconds per fight, squared";
const GROUND = "ground denied to Operatives";

// The burst term.

/**
 * B, the Program damage a single damage Program puts on Operatives per fight, read from its value line: the line
 * is creditsPerValue x g x (damage value per use), and B is g x (damage value per use) / fightsPerMinute.
 */
function perFight(b: Breakdown): number {
  return line(b, "dmg.direct", "value") / (k("creditsPerValue") * k("fightsPerMinute"));
}

/** The burst term from the coefficients for B points per fight: only the excess over burstFree, squared. */
function burstFor(points: number): number {
  const excess = Math.max(0, points - k("burstFree"));
  return (k("creditsPerValue") * k("fightsPerMinute") * excess * excess) / k("burstIntegrity");
}

/** A cast on a unit at `range` metres, every `seconds` seconds, of `amount` damage of the default type. */
const castOn = (range: number, amount: unknown, seconds = 8): unknown =>
  active("c", [{ block: "del.target_enemy", range, effects: [{ block: "dmg.direct", amount }] }], {
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds }] },
  });

test("burst: beyond burstFree points per fight a build pays creditsPerValue x fightsPerMinute x excess^2 / burstIntegrity", () => {
  const b = price([zap("z", 150)]);
  assert.ok(perFight(b) > k("burstFree"), `${perFight(b)} points per fight`);
  const burst = termCredits(b, BURST);
  assert.ok(burst > 0);
  assert.ok(close(burst, burstFor(perFight(b))), `${burst} for ${perFight(b)} points per fight`);
});

test("burst: none up to burstFree points per fight, as for the flat cast on a unit of 140 every 8 s", () => {
  // Below burstFree points per fight there is no burst surcharge at all.
  for (const range of [6, 8]) {
    const b = price([castOn(range, 140)]);
    assert.ok(perFight(b) <= k("burstFree") + 1e-9, `${range} m: ${perFight(b)} points per fight`);
    assert.ok(termCredits(b, BURST) < 1e-9, `${range} m: no burst`);
  }
  assert.equal(price([castOn(6, 140)]).programs[0].lines.filter((l) => l.term === BURST).length, 0, "below the free part there is no burst line at all");
  assert.equal(termCredits(price([zap("z", 50)]), BURST), 0, "a small zap has none either");
});

test("burst: absent for Programs that deal no damage (heal, stun); narrowing affects to drones never removes burst price", () => {
  const heal = active("h", [{ block: "def.heal", amount: 100 }]);
  const stun = targeted("s", [{ block: "cc.stun", seconds: 1 }]);
  for (const def of [heal, stun]) {
    const b = price([def]);
    assert.ok(b.total > 0);
    assert.equal(termCredits(b, BURST), 0, (def as { id: string }).id);
  }
  // Structural rule (Target classes): narrowing affects never lowers an effect's price or burst surcharge.
  const onWaves = active("w", [{ block: "del.target_enemy", range: 8, affects: ["drone"], effects: [{ block: "dmg.direct", amount: 1000, type: "override" }] }]);
  const onOps = active("o", [{ block: "del.target_enemy", range: 8, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 1000, type: "override" }] }]);
  assert.ok(termCredits(price([onWaves]), BURST) >= termCredits(price([onOps]), BURST), "drone-only damage keeps full burst surcharge");
});

test("burst: convex in the excess: the burst line follows the square of what lies beyond burstFree", () => {
  const once = price([zap("z", 150)]);
  const twice = price([zap("z", 300)]);
  assert.ok(close(perFight(twice) / perFight(once), 2), "twice the damage, twice the points per fight");
  const excess = (b: Breakdown): number => perFight(b) - k("burstFree");
  assert.ok(excess(once) > 0);
  assert.ok(close(termCredits(twice, BURST) / termCredits(once, BURST), (excess(twice) / excess(once)) ** 2));
  assert.ok(termCredits(twice, BURST) > 2 * termCredits(once, BURST), "more than twice for twice the damage");
});

test("burst: computed on the build's sum: one hit of 300 costs what two Programs of 150 cost (plus one extra base fee), and each carries its share", () => {
  const one = price([zap("z", 300)]);
  const two = price([zap("a", 150), zap("b", 150)]);
  assert.ok(Math.abs(two.total - one.total - 25) <= 1, `${one.total} against ${two.total}`);
  assert.ok(termCredits(two, BURST) > 0);
  assert.ok(close(termCredits(one, BURST), termCredits(two, BURST)));
  for (const p of two.programs) {
    const own = p.lines.filter((l) => l.term === BURST).reduce((sum, l) => sum + l.credits, 0);
    assert.ok(close(own, termCredits(two, BURST) / 2), `${p.id} carries half`);
  }
  // Bought in two builds, the halves cost less than together: the term reads the build, not the Program.
  assert.ok(total([zap("a", 150)]) + total([zap("b", 150)]) < two.total);
});

test("burst: a Program that scales with Compute pays none at low Compute and more than proportionally more at high Compute", () => {
  // The scaling cast of the round: 110 + 0.8 Compute on a unit at 8 m every 8 s.
  const at = (compute: number): Breakdown => price([castOn(8, { flat: 110, compute: 0.8 })], { compute });
  for (const level of [0, 2]) {
    assert.ok(perFight(at(level)) <= k("burstFree"), `level ${level}: ${perFight(at(level))}`);
    assert.equal(termCredits(at(level), BURST), 0, `Compute level ${level}: within the free part`);
  }
  for (const level of [5, 10, 20]) assert.ok(close(termCredits(at(level), BURST), burstFor(perFight(at(level)))), `Compute level ${level}`);
  const ratio = perFight(at(20)) / perFight(at(10));
  assert.ok(termCredits(at(20), BURST) / termCredits(at(10), BURST) > ratio * ratio, "the burst line grows faster than the square of the damage");
  assert.ok(termCredits(at(10), BURST) > 0);
});

// Control chains begin after chainFreeSeconds. The shipped value is 0, which switches the free seconds off; the
// tests of the mechanism switch it on themselves.

const CHAIN_FREE = 3.0;
const freeChains: PriceOptions = { coefficients: { chainFreeSeconds: CHAIN_FREE } };

/** Held seconds per fight of a build of stun Programs, read from their stun lines (hold = applied seconds x weight). */
function heldPerFight(b: Breakdown): number {
  return line(b, "cc.stun", "value") / (k("creditsPerValue") * k("stunPerSecond") * k("fightsPerMinute"));
}

/** The chain term from the coefficients for H held seconds per fight, with `free` seconds per fight free. */
function chainsFor(h: number, free: number): number {
  const beyond = Math.max(0, h - free);
  return (k("creditsPerValue") * k("fightsPerMinute") * k("stunPerSecond") * beyond * beyond) / k("chainSeconds");
}

const stunFor = (id: string, seconds: number): unknown => targeted(id, [{ block: "cc.stun", seconds }]);

test("control chains: held seconds per fight up to chainFreeSeconds are free; beyond them the term grows with the square", () => {
  const chains: number[] = [];
  for (const seconds of [0.5, 1, 2, 3]) {
    const b = price([stunFor("s", seconds)], {}, freeChains);
    const h = heldPerFight(b);
    assert.ok(close(termCredits(b, CHAINS), chainsFor(h, CHAIN_FREE)), `${seconds} s: ${termCredits(b, CHAINS)} for ${h} held seconds per fight`);
    chains.push(termCredits(b, CHAINS));
  }
  assert.ok(heldPerFight(price([stunFor("s", 0.5)], {}, freeChains)) <= CHAIN_FREE);
  assert.equal(chains[0], 0, "a single short stun pays no chain surcharge");
  // Still convex: every further second costs more than the one before.
  assert.ok(chains[1] > 0 && chains[2] - chains[1] > chains[1] - chains[0] && chains[3] - chains[2] > chains[2] - chains[1], chains.join(" "));
  // As shipped the mechanism is off: the term starts at the first held second.
  const shipped = price([stunFor("s", 0.5)]);
  assert.ok(termCredits(shipped, CHAINS) > 0 && close(termCredits(shipped, CHAINS), chainsFor(heldPerFight(shipped), 0)), "as shipped, chainFreeSeconds 0");
});

test("control chains: two short stuns in one build pay the surcharge that neither pays alone", () => {
  assert.equal(termCredits(price([stunFor("a", 0.5)], {}, freeChains), CHAINS), 0);
  const both = price([stunFor("a", 0.5), stunFor("b", 0.5)], {}, freeChains);
  assert.ok(heldPerFight(both) > CHAIN_FREE);
  assert.ok(termCredits(both, CHAINS) > 0);
  assert.ok(close(termCredits(both, CHAINS), chainsFor(heldPerFight(both), CHAIN_FREE)));
});

// Further targets are capped by the team size.

const DENSITY_PI = 3.14159265;

test("team cap: an area counts 1 + min(maxExtraTargets, team size - 1, area x unitDensity) Operatives", () => {
  const circle = (radius: number): unknown => active("c", [{ block: "del.circle", range: 9, radius, effects: [HIT_50] }]);
  const value = (radius: number, teamSize: number): number => line(price([circle(radius)], {}, { teamSize }), "dmg.direct", "value");
  for (const radius of [3, 8]) {
    for (const teamSize of [2, 4, 8]) {
      const units = 1 + Math.min(k("maxExtraTargets"), teamSize - 1, DENSITY_PI * radius * radius * k("unitDensity"));
      assert.ok(close(value(radius, teamSize) / value(radius, 1), units), `radius ${radius}, team size ${teamSize}`);
    }
  }
  // Even in a duel a larger circle carries a small monotonic area-ease premium; in teams the multi-target cap dominates.
  assert.ok(value(8, 1) > value(3, 1));
  assert.ok(value(8, 4) - value(3, 4) > (value(8, 1) - value(3, 1)) * 3);
});

test("team cap: a piercing shot costs in a duel what the shot that stops at the first Operative costs, more in a team, never beyond maxExtraTargets", () => {
  const shot = (hit: unknown): unknown => active("s", [{ block: "del.line", range: 12, width: 1, speed: 30, affects: ["operative"], hit, onHit: [HIT_50] }]);
  const first = shot({ block: "hit.first" });
  const pierce = (max: number, falloff = 1): unknown => shot({ block: "hit.pierce", max, falloff });
  assert.equal(total([pierce(5)]), total([first]), "a duel");
  const value = (def: unknown, o: PriceOptions): number => line(price([def], {}, o), "dmg.direct", "value");
  const four = { teamSize: 4 };
  assert.ok(close(value(pierce(5), four) / value(first, four), 1 + Math.min(k("maxExtraTargets"), 3, k("pierceExtra") * 4)));
  assert.ok(close(value(pierce(5, 0.5), four) / value(first, four), 1 + 0.5 * Math.min(k("maxExtraTargets"), 3, k("pierceExtra") * 4)));
  assert.ok(total([pierce(5)], {}, four) > total([first], {}, four));
  const eight = { teamSize: 8 };
  assert.ok(close(value(pierce(20), eight) / value(first, eight), 1 + k("maxExtraTargets")), "the coefficient caps it however many could be pierced");
});

// Areas on waves under the wave rule.

test("areaDrones: with areaDroneHits 0 an area is priced for the Drones it covers, as shipped (1) for one Drone's worth, never for more than the rule deals", () => {
  const circle = (radius: number): unknown => active("c", [{ block: "del.circle", range: 9, radius, effects: [HIT_50] }]);
  const waves = (radius: number, hits: number | null): number =>
    line(price([circle(radius)], {}, hits === null ? {} : { balance: { waveRules: { areaDroneHits: hits } } }), "dmg.direct", ON_DRONES);
  const covered = (radius: number): number => 1 + Math.min(k("maxDrones") - 1, DENSITY_PI * radius * radius * k("droneDensity"));
  for (const radius of [0.5, 3]) {
    const shipped = waves(radius, null);
    assert.ok(shipped > 0);
    assert.ok(close(waves(radius, 1), shipped), "balance.json ships areaDroneHits 1");
    assert.ok(close(waves(radius, 0) / shipped, covered(radius)), `radius ${radius}: off, the area is priced for ${covered(radius)} Drones`);
    assert.ok(close(waves(radius, 2) / shipped, Math.min(covered(radius), 2)), `radius ${radius}: two hits, two Drones' worth at most`);
  }
  assert.ok(waves(3, 0) > waves(3, 1));
});

// Fire rate counts for a share in the attack terms. The shipped share is 1, which switches the mechanism off; the
// test of the mechanism sets a share below 1 itself.

/** A stat line of a build of Augments only, priced with the given pricing data. */
function statLine(pricing: PricingData, augments: Record<string, number>, term: string): number {
  const s = scene();
  const b = priceBuild(createPriceContext(s.ctx.rules, pricing, 3), augments, []);
  return b.lines.filter((l) => l.program === "" && l.term === term).reduce((sum, l) => sum + l.credits, 0);
}

test("fireRateShare: a level of fire rate adds fireRateShare of what it would add at share 1; a weapon level at the regulation rate is unaffected", () => {
  const share = 0.5;
  const counted = withCoefficients({ fireRateShare: share });
  const full = withCoefficients({ fireRateShare: 1 });
  for (const term of ["attack", "siege"]) {
    const part = statLine(counted, { fireRate: 1 }, term);
    assert.ok(part > 0);
    assert.ok(close(part / statLine(full, { fireRate: 1 }, term), share), term);
    assert.ok(close(statLine(counted, { weapon: 1 }, term), statLine(full, { weapon: 1 }, term)), `${term}: weapon level`);
    // As shipped the mechanism is off: a level of fire rate counts in full.
    assert.ok(close(statLine(DEFAULT_PRICING, { fireRate: 1 }, term), statLine(full, { fireRate: 1 }, term)), `${term}: as shipped`);
  }
  // The attack line of one fire-rate level from the coefficients: the regulation Weapon Power times the counted
  // share of the extra rate, per minute, for the attacks that land on the reference target.
  const s = scene();
  const rules = s.ctx.rules;
  const base = rules.mitigationBase;
  const expected =
    k("creditsPerValue") * rules.operative.attack.damage * share * rules.augments.fireRate.perLevel * 60 * k("attackOnOperatives") * (base / (base + k("refTargetPlating")));
  assert.ok(close(statLine(counted, { fireRate: 1 }, "attack"), expected));
});

// Empowered attacks are capped by the attacks that land on Operatives.

const empower = (count: number, extra: Record<string, unknown> = {}): unknown => active("e", [{ block: "del.attack", count, onHit: [HIT_50], ...extra }]);

test("del.attack cap: with few uses the Operative part is uncapped; beyond the attacks that land on Operatives it stops growing and the rest is priced on Drones", () => {
  const one = price([empower(1)]);
  const g = one.programs[0].g;
  const landing = k("attackOnOperatives") * one.standing.fireRate * 60;
  assert.ok(landing / g >= 1, "one empowered attack per use lands on an Operative");
  assert.equal(line(one, "dmg.direct", ON_DRONES), 0, "nothing left over for Drones");
  const perAttack = line(one, "dmg.direct", "value");
  const firstOverflow = Math.max(2, Math.ceil(landing / g));
  const counts = [...new Set([firstOverflow, Math.min(5, firstOverflow + 1), 5])];
  let prevOp = perAttack;
  for (const count of counts) {
    const b = price([empower(count)]);
    const op = line(b, "dmg.direct", "value");
    const dr = line(b, "dmg.direct", ON_DRONES);
    assert.ok(op > prevOp && op <= perAttack * (landing / g) + 1e-6, `count ${count}: Operative part rises smoothly toward landing`);
    assert.ok(dr > 0, `count ${count}: overflow priced on Drones (${dr})`);
    prevOp = op;
  }
  assert.ok(line(price([empower(5)]), "dmg.direct", "value") > line(price([empower(firstOverflow)]), "dmg.direct", "value"), "strictly monotonic while approaching the cap");
  assert.ok(line(price([empower(5)]), "dmg.direct", "value") <= perAttack * (landing / g) + 1e-6, "never exceeds the landing cap");
  // More fire rate lands more attacks on Operatives and lifts the cap.
  assert.ok(line(price([empower(firstOverflow)], { fireRate: 5 }), "dmg.direct", "value") > line(price([empower(firstOverflow)]), "dmg.direct", "value"));
});

test("del.attack cap: an empowered attack that does not touch Drones gets no Drone part", () => {
  const b = price([empower(5, { affects: ["operative", "structure"] })]);
  assert.equal(line(b, "dmg.direct", ON_DRONES), 0);
  assert.ok(close(line(b, "dmg.direct", "value"), line(price([empower(5)]), "dmg.direct", "value")));
});

// The ground a zone takes.

/** A zone on the ground around the owner (cast level, delivery weight 1) that takes Operatives only. */
const groundZone = (o: Record<string, unknown> = {}, amount = 50): unknown =>
  active("z", [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, affects: ["operative"], effects: [{ block: "dmg.direct", amount, type: "override" }], ...o }]);

/** Pulses one unit takes if it stays for the whole zone. */
const pulsesOf = (seconds: number, interval: number): number => seconds / interval;

test("wld.zone ground: a hostile zone on the ground that touches Operatives takes zoneGroundPerSecond x seconds x min(1.5, radius / 2)", () => {
  // 50 Override per pulse for eight pulses is far above zoneThreat: the ground counts in full.
  assert.ok(50 * k("overridePremium") * pulsesOf(4, 0.5) >= k("zoneThreat"));
  const b = price([groundZone()]);
  const g = b.programs[0].g;
  const expected = k("creditsPerValue") * g * k("zoneGroundPerSecond") * 4 * Math.min(1.5, 3 / 2);
  assert.ok(close(line(b, "wld.zone", GROUND), expected), `${line(b, "wld.zone", GROUND)} against ${expected}`);
  const ground = (o: Record<string, unknown>): number => line(price([groundZone(o)]), "wld.zone", GROUND);
  assert.ok(close(ground({ seconds: 8 }), 2 * ground({})), "it grows with the lifetime");
  assert.ok(close(ground({ radius: 2 }), ground({}) / 1.5), "and with the radius up to 3 m");
  assert.ok(close(ground({ radius: 6 }), ground({})), "but not beyond");
});

test("wld.zone ground: none for an aura, an always-on zone, or a zone for allies; narrowing affects to drones keeps full ground price", () => {
  const aura = groundZone({ follow: true });
  const always = { id: "z", root: { block: "act.passive", standing: [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, affects: ["operative"], effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }] } };
  const allies = active("z", [{ block: "wld.zone", radius: 3, seconds: 4, interval: 0.5, side: "ally", affects: ["operative"], effects: [{ block: "def.heal", amount: 20 }] }]);
  for (const [name, def] of [
    ["aura", aura],
    ["always on", always],
    ["for allies", allies],
  ] as const) {
    const b = price([def]);
    assert.ok(b.total > 0, name);
    assert.equal(line(b, "wld.zone", GROUND), 0, name);
  }
  // Structural rule (Target classes): narrowing affects never removes ground-denial value.
  const wavesOnly = groundZone({ affects: ["drone"] });
  const opsZone = groundZone({ affects: ["operative"] });
  assert.ok(line(price([wavesOnly]), "wld.zone", GROUND) >= line(price([opsZone]), "wld.zone", GROUND), "drone-only zone keeps full ground price");
});

test("wld.zone ground: below zoneThreat points for a whole stay it counts in proportion", () => {
  const ground = (amount: number): number => line(price([groundZone({}, amount)]), "wld.zone", GROUND);
  const full = ground(50);
  for (const amount of [1, 2, 5]) {
    const threat = Math.min(1, (amount * k("overridePremium") * pulsesOf(4, 0.5)) / k("zoneThreat"));
    assert.ok(threat < 1);
    assert.ok(close(ground(amount) / full, threat), `${amount} per pulse: ${ground(amount) / full} against ${threat}`);
  }
  assert.ok(close(ground(100), full), "above it, more damage takes no more ground");
});

test("wld.zone ground: the threat is what one Operative takes, whatever the zone also does to Drones", () => {
  // The same pulses on an Operative, once with Drones in the affected classes. Below zoneThreat, so the threat
  // decides the ground; a Drone does not leave a zone and has no say in whether staying is worth it.
  const ground = (affects: string[]): number => line(price([groundZone({ affects }, 5)]), "wld.zone", GROUND);
  assert.ok(close(ground(["operative", "drone"]), ground(["operative"])), `${ground(["operative", "drone"])} against ${ground(["operative"])}`);
});
