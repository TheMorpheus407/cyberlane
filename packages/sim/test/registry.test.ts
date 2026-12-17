// The block register. Nothing is listed as done without tests: for every implemented block the files in
// test/blocks must contain a resolver test and a price test that carry its id in their names.
import assert from "node:assert/strict";
import { test } from "node:test";
import { readFileSync, readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { BLOCKS, DEFAULT_PRICING, blockRegister } from "../src/index.ts";

const HERE = dirname(fileURLToPath(import.meta.url));
const BLOCK_TESTS = readdirSync(join(HERE, "blocks"))
  .filter((f) => f.endsWith(".test.ts"))
  .map((f) => readFileSync(join(HERE, "blocks", f), "utf8"))
  .join("\n");

function hasTest(id: string, kind: "resolver" | "price"): boolean {
  return BLOCK_TESTS.includes(`test("${id} ${kind}: `);
}

test("register: every implemented block has a resolver test and a price test that name it", () => {
  const missing: string[] = [];
  for (const id of Object.keys(BLOCKS)) {
    if (!hasTest(id, "resolver")) missing.push(`${id} resolver`);
    if (!hasTest(id, "price")) missing.push(`${id} price`);
  }
  assert.deepEqual(missing, []);
});

test("register: block ids follow the survey's axes, and every block documents its parameters with domains", () => {
  const axes = ["act", "res", "rch", "del", "hit", "dmg", "cc", "def", "st", "vis", "mob", "trg", "stk", "cd", "cnd", "wld", "ter", "frm", "msc"];
  for (const [id, spec] of Object.entries(BLOCKS)) {
    assert.equal(spec.id, id);
    assert.equal(id.split(".")[0], spec.axis, id);
    assert.ok(axes.includes(spec.axis), `${id}: axis`);
    assert.ok(spec.label && spec.label.length >= 3, `${id}: plain-word label`);
    assert.ok(spec.counterplay && spec.counterplay.length >= 15, `${id}: structured counterplay`);
    assert.ok(spec.summary.length > 20, `${id}: summary`);
    assert.ok(spec.status === "done" || (spec.status === "partial" && (spec.note ?? "").includes("Missing")), `${id}: a partial block says what is missing`);
    for (const [name, p] of Object.entries(spec.params)) {
      assert.ok(p.label && p.label.length >= 2, `${id}.${name}: plain-word param label`);
      assert.ok(p.doc.length > 5, `${id}.${name}: doc`);
      if (p.kind === "number") assert.ok(p.min <= p.max && (p.def === undefined || (p.def >= p.min && p.def <= p.max)), `${id}.${name}: domain`);
      if (p.kind === "enum") assert.ok(p.values.length > 0 && (p.def === undefined || p.values.includes(p.def)), `${id}.${name}: enum`);
      if (p.kind === "set") assert.ok(p.values.length > 0 && (p.def ?? []).every((v) => p.values.includes(v)), `${id}.${name}: set`);
    }
    for (const [name, slot] of Object.entries(spec.slots)) {
      assert.ok(slot.label && slot.label.length >= 2, `${id}.${name}: plain-word slot label`);
      assert.ok(slot.accepts.length > 0 && slot.doc.length > 5, `${id}.${name}: slot`);
    }
    // Every block has a part in the runtime and a part in the price.
    const runs = spec.resolve !== undefined || spec.gain !== undefined || spec.category === "root" || ["charges", "recast", "stage", "hit", "trigger", "cost"].includes(spec.category);
    const priced = spec.price !== undefined || spec.value !== undefined || spec.rate !== undefined || spec.category === "charges";
    assert.ok(runs, `${id}: resolver`);
    assert.ok(priced, `${id}: price contribution`);
  }
});

test("register: tier 1 of the survey is complete, and the register lists the rest with its state", () => {
  const tier1 = [
    "act.active", "act.passive", "act.recast", "act.charges",
    "del.target_enemy", "del.target_ally", "del.line", "del.line_area", "del.cone", "del.circle", "del.nova", "del.attack", "del.delay",
    "hit.pierce", "trg.on_attack_hit", "dmg.direct", "dmg.dot",
    "cc.slow", "cc.stun", "cc.root", "cc.knockback", "cc.airborne",
    "def.heal", "def.shield", "st.buff", "st.debuff",
    "mob.dash", "mob.blink", "mob.leap", "mob.haste", "wld.zone", "stk.stack",
  ];
  const reg = blockRegister();
  const state = (id: string): string | undefined => reg.find((r) => r.id === id)?.state;
  for (const id of tier1) assert.equal(state(id), "done", id);
  // Asked for beyond tier 1: channels, the Uplink's teleport, and the returning shot that the catch source needs.
  assert.equal(state("act.channel"), "done");
  assert.equal(state("mob.teleport"), "partial");
  assert.equal(state("hit.return"), "done");
  assert.equal(new Set(reg.map((r) => r.id)).size, reg.length, "no id twice");
  const counts: Record<string, number> = {};
  for (const r of reg) counts[r.state] = (counts[r.state] ?? 0) + 1;
  assert.ok(counts.done >= 54, JSON.stringify(counts));
  for (const r of reg) if (r.state === "planned" || r.state === "partial") assert.ok(r.note.length > 5, `${r.id}: says what is missing`);
});

test("register: the recharge sources cover every source the spec names, each with the five target classes where they apply", () => {
  const sources = Object.keys(BLOCKS).filter((id) => id.startsWith("rch.")).sort();
  assert.deepEqual(sources, ["rch.catch", "rch.cover", "rch.damage_taken", "rch.distance", "rch.hit", "rch.last_hit", "rch.still", "rch.takedown", "rch.time"]);
  for (const id of ["rch.hit", "rch.last_hit", "rch.damage_taken"]) {
    const p = BLOCKS[id].params.classes;
    assert.ok(p.kind === "set");
    assert.deepEqual(p.values, ["enemyOperative", "enemyDrone", "ownDrone", "neutral", "summon"]);
    for (const cls of p.values) {
      const prefix = id === "rch.hit" ? "avail.hit" : id === "rch.last_hit" ? "avail.lastHit" : "avail.damageTaken";
      assert.ok(DEFAULT_PRICING.coefficients[`${prefix}.${cls}`], `${prefix}.${cls} has a coefficient`);
    }
  }
});
