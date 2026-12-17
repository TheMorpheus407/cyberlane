import assert from "node:assert/strict";
import { test } from "node:test";
import { compileRules, cooldownTicks, createContext, createHasher, createPrng, mergeBalance } from "../src/index.ts";
import { loadBalance, loadMap, loadModes } from "./helpers.ts";

test("rules: seconds and metres per second become ticks and metres per tick", () => {
  const r = compileRules(loadBalance());
  assert.equal(r.tickRate, 30);
  assert.equal(r.operative.maxHp, 600);
  assert.equal(r.operative.speed, 5 / 30);
  assert.equal(r.operative.attack.cooldown, 30);
  assert.equal(r.operative.attack.projSpeed, 25 / 30);
  assert.equal(r.drones.waveInterval, 900);
  assert.equal(r.drones.types.siege.prefersStructures, true);
  assert.equal(r.structures.outer.attack.cooldown, 33, "0.9 attacks per second is 33 whole ticks");
  assert.equal(r.gate.downTicks, 240 * 30);
  assert.deepEqual(r.drones.wave, [
    { type: "melee", count: 3 },
    { type: "ranged", count: 3 },
  ]);
});

test("rules: attack intervals are whole ticks, at least one", () => {
  assert.equal(cooldownTicks(30, 1), 30);
  assert.equal(cooldownTicks(30, 1.1), 27);
  assert.equal(cooldownTicks(30, 100), 1);
});

test("rules: mode overrides patch the balance key by key and reject unknown keys", () => {
  const base = loadBalance();
  const patched = mergeBalance(base, { credits: { passivePerSecond: 9 }, structures: { core: { integrity: 1 } } });
  assert.equal(patched.credits.passivePerSecond, 9);
  assert.equal(patched.credits.start, base.credits.start, "untouched siblings stay");
  assert.equal(patched.structures.core.integrity, 1);
  assert.equal(patched.structures.core.attack.damage, base.structures.core.attack.damage);
  assert.equal(base.credits.passivePerSecond, 3, "the base object is not changed");
  assert.throws(() => mergeBalance(base, { credits: { pasive: 1 } }), /unknown value balance.credits.pasive/);
});

test("content: every mode fits its maps and its bot roster", () => {
  const modes = loadModes();
  const balance = loadBalance();
  for (const [id, mode] of Object.entries(modes)) {
    for (const mapId of mode.maps) {
      const ctx = createContext(loadMap(mapId), balance, mode);
      assert.equal(ctx.seats, mode.teamSize * 2, id);
      assert.equal(mode.defaultBots?.length, mode.teamSize, `${id}: one default bot per seat of a team`);
      for (const bot of mode.defaultBots ?? []) assert.ok(ctx.laneIds.includes(bot.lane), `${id}: lane ${bot.lane}`);
    }
  }
  assert.equal(modes["4v4"].windowTicks, 3, "scripted modes use 100 ms windows");
  assert.equal(modes["4v4-human"].windowTicks, 8, "the human mode uses 267 ms windows");
});

test("content: a mode refuses a map it is not played on", () => {
  assert.throws(() => createContext(loadMap("backstreet"), loadBalance(), loadModes()["4v4"]), /does not allow map/);
});

test("content: maps carry what the rules need", () => {
  const district = loadMap("district");
  assert.equal(district.lanes.length, 2);
  assert.equal(district.structures.length, 10);
  assert.equal(district.camps.length, 12);
  assert.deepEqual(district.objectives.map((o) => o.type).sort(), ["relay", "wrecker"]);
  const backstreet = loadMap("backstreet");
  assert.equal(backstreet.lanes.length, 1);
  assert.deepEqual(
    backstreet.structures.filter((s) => s.team === "A").map((s) => s.kind).sort(),
    ["core", "gate", "middle", "outer"],
  );
  for (const map of [district, backstreet]) {
    for (const s of map.structures) {
      const twin = map.structures.find((o) => o.team !== s.team && o.kind === s.kind && o.lane === s.lane);
      assert.ok(twin, `${s.id} has a counterpart`);
      assert.ok(Math.abs(twin.x - (map.width - s.x)) < 1e-9 && twin.y === s.y, `${s.id} is mirrored`);
    }
  }
});

test("hash: equal input gives equal digests, any difference a different one", () => {
  const digest = (values: number[]): string => {
    const h = createHasher();
    for (const v of values) h.num(v);
    return h.digest();
  };
  assert.equal(digest([1, 2, 3]), digest([1, 2, 3]));
  assert.notEqual(digest([1, 2, 3]), digest([1, 2, 3.0000000000000004]));
  assert.notEqual(digest([1, 2, 3]), digest([3, 2, 1]));
  assert.equal(digest([0]), digest([-0]), "negative zero counts as zero");
  assert.match(digest([]), /^[0-9a-f]{16}$/);
});

test("prng: reproducible from the seed and roughly uniform", () => {
  const a = createPrng(42);
  const b = createPrng(42);
  const c = createPrng(43);
  const first = [a.next(), a.next(), a.next()];
  assert.deepEqual(first, [b.next(), b.next(), b.next()]);
  assert.notDeepEqual(first, [c.next(), c.next(), c.next()]);
  let sum = 0;
  for (let i = 0; i < 10000; i++) {
    const v = a.next();
    assert.ok(v >= 0 && v < 1);
    sum += v;
  }
  assert.ok(Math.abs(sum / 10000 - 0.5) < 0.02);
  for (let i = 0; i < 100; i++) assert.ok(a.int(5) < 5);
});
