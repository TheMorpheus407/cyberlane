// What balance round 2 added to P(E): a worth of its own for the damage of a shot
// that goes through a wave (pierceDroneValue), split off from droneValue so that areas, which share their damage
// among Drones under the wave rule, and piercing shots, which do not, can be set apart. Wherever a test needs a
// number it reads it from the pricing data or sets the coefficient itself.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING } from "../src/index.ts";
import { HIT_50, active, price } from "./programs.ts";

type Breakdown = ReturnType<typeof price>;

const k = (name: string): number => DEFAULT_PRICING.coefficients[name].value;
const close = (a: number, b: number): boolean => Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b));
const ON_DRONES = "on Drones and camps";

function line(b: Breakdown, term: string): number {
  let sum = 0;
  for (const p of b.programs) for (const l of p.lines) if (l.term === term) sum += l.credits;
  return sum;
}

const shot = (hit?: unknown): unknown => active("s", [{ block: "del.line", range: 12, width: 1.4, speed: 22, ...(hit ? { hit } : {}), onHit: [HIT_50] }]);
const PIERCE = { block: "hit.pierce", max: 6, falloff: 1 };
const RETURN = { block: "hit.return", max: 3, factor: 0.5 };
const circle = active("c", [{ block: "del.circle", range: 10, radius: 3, delay: 0.5, effects: [HIT_50] }]);

test("pierceDroneValue: prices piercing and returning shots at or above droneValue for wave clear", () => {
  assert.ok(k("pierceDroneValue") >= k("droneValue"), "piercing wave-clear is priced at least as high as area droneValue");
  for (const p of [shot(), shot(PIERCE), shot(RETURN), circle]) {
    const shipped = price([p]);
    const same = price([p], {}, { coefficients: { pierceDroneValue: k("droneValue") } });
    if (k("pierceDroneValue") === k("droneValue")) assert.equal(shipped.total, same.total);
    assert.ok(line(shipped, ON_DRONES) > 0, "every one of them is priced for what it does to a wave");
  }
});

test("pierceDroneValue: the wave part of a piercing or returning shot follows it, and nothing else does", () => {
  const base = k("pierceDroneValue");
  for (const hit of [PIERCE, RETURN]) {
    const one = price([shot(hit)], {}, { coefficients: { pierceDroneValue: base } });
    const two = price([shot(hit)], {}, { coefficients: { pierceDroneValue: 2 * base } });
    assert.ok(close(line(two, ON_DRONES), 2 * line(one, ON_DRONES)), "twice the coefficient, twice the wave part");
    assert.ok(close(two.programs[0].lines.filter((l) => l.term !== ON_DRONES).reduce((s, l) => s + l.credits, 0), one.programs[0].lines.filter((l) => l.term !== ON_DRONES).reduce((s, l) => s + l.credits, 0)), "the rest of the Program costs the same");
  }
  // A shot that stops at the first unit and an area are priced by droneValue alone.
  for (const p of [shot(), circle]) {
    const one = price([p]);
    const two = price([p], {}, { coefficients: { pierceDroneValue: 5 * base } });
    assert.equal(two.total, one.total, "pierceDroneValue does not touch them");
    const dear = price([p], {}, { coefficients: { droneValue: 2 * k("droneValue") } });
    assert.ok(close(line(dear, ON_DRONES), 2 * line(one, ON_DRONES)), "droneValue does");
  }
  // And droneValue no longer moves the piercing shot.
  const before = price([shot(PIERCE)]);
  const after = price([shot(PIERCE)], {}, { coefficients: { droneValue: 2 * k("droneValue") } });
  assert.ok(close(line(after, ON_DRONES), line(before, ON_DRONES)), "a piercing shot's wave part is its own coefficient's");
});

// A shield priced for all its uses.

const guard = (seconds: number, charges = 1): unknown => ({ id: "g", root: { block: "act.active", charges: { block: "act.charges", max: charges, sources: [{ block: "rch.time", seconds }] }, do: [{ block: "del.self", effects: [{ block: "def.shield", amount: 100, seconds: 4 }] }] } });
const VALUE = "value";

test("shieldUseShare: off it changes nothing; on, a shield on a short recharge is priced for the share of all its uses", () => {
  const off = price([guard(12)], {}, { coefficients: { shieldUseShare: 0 } });
  if (k("shieldUseShare") === 0) assert.equal(price([guard(12)]).total, off.total, "shipped off: the price from before the term");
  const p = off.programs[0];
  // A 12 s recharge gives 5 uses a minute, of which g keeps 1.5 + 0.2 x 5 = 2.5 for fights.
  assert.ok(close(p.usesPerMinute, 5) && close(p.g, k("fightsPerMinute") + k("fightShare") * 5));
  const all = price([guard(12)], {}, { coefficients: { shieldUseShare: 1 } });
  assert.ok(close(line(all, VALUE), (line(off, VALUE) * 5) / p.g), "every use counts: the value line grows by uses over g");
  const half = price([guard(12)], {}, { coefficients: { shieldUseShare: 0.5 } });
  assert.ok(close(line(half, VALUE), line(off, VALUE)), "a share that counts no more uses than a fight has leaves the price alone");
  // A shield on a long recharge is used once a fight anyway: nothing to add.
  const slow = (share: number): number => line(price([guard(60)], {}, { coefficients: { shieldUseShare: share } }), VALUE);
  assert.ok(close(slow(1), slow(0)));
  // Splitting one shield into two halves on the same recharge costs the same with the term on.
  const whole = price([guard(12)], {}, { coefficients: { shieldUseShare: 1 } }).total;
  const halves = price(
    [0, 1].map((i) => ({ id: "h" + i, root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 12 }] }, do: [{ block: "del.self", effects: [{ block: "def.shield", amount: 50, seconds: 4 }] }] } })),
    {},
    { coefficients: { shieldUseShare: 1 } },
  ).total;
  assert.ok(halves >= whole - 1, `two halves (${halves}) are not cheaper than the whole (${whole})`);
});
