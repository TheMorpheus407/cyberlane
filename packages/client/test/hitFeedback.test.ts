import assert from "node:assert/strict";
import test from "node:test";
import { hitPriority, hitScale, deliveryOf, SecondaryContacts } from "../src/game/hitFeedbackModel.ts";
import { CombatNumbers, numberText, type Receipt } from "../src/game/combatNumbersModel.ts";
import { numberBounds, placeNumber } from "../src/game/combatNumberLayout.ts";
import { ProgramLaunch, type ProgramBolt } from "../src/game/programLaunch.ts";

test("integrity fraction sets contact strength, including shield absorption", () => {
  const small = hitScale(10, 800, "personal", false);
  const big = hitScale(40, 200, "personal", false);
  assert.ok(big.heavy && big.size > small.size && big.flash > small.flash);
  assert.deepEqual(big, hitScale(400, 2000, "personal", false));
  assert.equal(big.hold, 0.05);
  assert.equal(hitScale(400, 2000, "danger", false).hold, big.hold);
  assert.equal(hitScale(400, 2000, "personal", true).displacement, 0);
  assert.equal(hitScale(9999, 200, "personal", false).size, hitScale(200, 200, "personal", false).size);
});

test("a wave cannot consume reserved contacts for an Operative or local danger", () => {
  assert.equal(hitPriority(1, null, 1, false), "danger");
  assert.equal(hitPriority(1, 1, 9, false), "personal");
  assert.equal(hitPriority(1, 3, 9, true), "observed");
  const budget = new SecondaryContacts();
  const ambient = hitScale(10, 200, "ambient", false);
  for (let i = 0; i < 5; i++) assert.ok(budget.admit(1, ambient));
  assert.equal(budget.admit(1, ambient), false);
  for (let i = 0; i < 3; i++) assert.ok(budget.admit(1, { ...ambient, priority: "observed" }));
  assert.equal(budget.admit(1, { ...ambient, priority: "observed" }), false);
  assert.ok(budget.admit(1, { ...ambient, priority: "danger" }));
  assert.ok(budget.admit(1, { ...ambient, priority: "personal" }));
  assert.ok(budget.admit(2, ambient));
  assert.equal(deliveryOf("nova", true), "area");
  assert.equal(deliveryOf("target", true), "target");
  assert.equal(deliveryOf("line", true), "line");
});

const receipt: Receipt = { target: 1, source: 2, kind: "tick", priority: "personal", amount: 4, heavy: false, x: 1, y: 1, h: 1 };

test("ticks merge only within 120 ms, within source, target, program and outcome", () => {
  const m = new CombatNumbers();
  m.add(receipt, 0);
  m.add(receipt, 120);
  assert.equal(m.labels[0].amount, 8);
  m.add(receipt, 241);
  assert.deepEqual(m.labels.map(l => l.amount), [8, 4]);
  for (const different of [{ source: 3 }, { target: 2 }, { program: "other" }, { kind: "heal" as const }]) {
    const n = new CombatNumbers();
    n.add(receipt, 0);
    n.add({ ...receipt, ...different }, 10);
    assert.equal(n.labels.length, 2);
  }
});

test("a heavy Program and shield survive a later tick and distinguish loss, healing and crit", () => {
  const m = new CombatNumbers();
  m.add({ ...receipt, kind: "program", amount: 180, heavy: true }, 0);
  m.add({ ...receipt, kind: "shield", amount: 28, priority: "danger" }, 1);
  m.add(receipt, 30);
  const [program, shield] = m.labels;
  assert.equal(numberText(program), "◆180");
  assert.equal(numberText(shield), "⬡−28");
  assert.notEqual(program.slot, shield.slot);
  assert.equal(numberText({ ...program, kind: "crit" }), "✦180");
  assert.equal(numberText({ ...program, kind: "heal" }), "+180");
  m.expire(900);
  assert.equal(m.labels.length, 0);
});

test("a moving or returning Program never samples the muzzle a second time", () => {
  const launches = new ProgramLaunch();
  const bolt: ProgramBolt = { kind: "bolt", x: 3, y: 5, dx: 1, dy: 0, width: 0.6 };
  launches.begin();
  const first = launches.bolt(1, bolt, () => ({ x: 2.6, h: 1.35, y: 5.3 }));
  assert.equal(first.x, 2.6);
  assert.equal(first.height, 1.35);
  launches.begin();
  const sample = (x: number) => launches.bolt(1, { ...bolt, x }, () => assert.fail("sampled twice"));
  assert.equal(sample(8).x, 8);
  assert.equal(sample(3).height, 0.52);
});

test("a receipt clears a nearby plate and keeps its text inside the viewport", () => {
  const plate = numberBounds(85, 60, 28, 12);
  const point = placeNumber(44, 60, 1, 18, [plate], 1600, 900);
  assert.ok(point);
  assert.ok(point.box.bottom <= plate.top || point.box.top >= plate.bottom || point.box.right <= plate.left);
  assert.ok(point.box.left >= 0);
});
