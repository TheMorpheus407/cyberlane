// The terms the price revision added (docs/design/programs.md, chapter 9): siege value of stats and Programs,
// on-hit Daemons priced by the classes they work on, control priced as what it enables, chains of control,
// recharge rates from measurements. For every new term: splitting one behaviour over several Programs is never
// cheaper, and a rebuild of equal value costs nothing.
import assert from "node:assert/strict";
import { test } from "node:test";
import { DEFAULT_PRICING, buildPrice, commitBuild, createPreview } from "../src/index.ts";
import { loadBalance, operative, scene } from "./helpers.ts";
import { BURST, HIT_50, active, lineCredits, price, targeted, total } from "./programs.ts";

const time = (seconds: number, max = 1): unknown => ({ block: "act.charges", max, sources: [{ block: "rch.time", seconds }] });
const c = { charges: time(10) };
/** A targeted Program whose delivery touches the given classes. */
const aimedAt = (id: string, effects: unknown[], affects: string[], extra: Record<string, unknown> = c): unknown => active(id, [{ block: "del.target_enemy", range: 8, affects, effects }], extra);
const term = (b: ReturnType<typeof price>, re: RegExp): number => b.lines.filter((l) => re.test(l.term)).reduce((s, l) => s + l.credits, 0);
const daemon = (id: string, affects: string[], amount = 20, every = 1): unknown => ({ id, root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", every, affects, effects: [{ block: "dmg.direct", amount }] } } });

test("pricing: basic attacks are priced by what they land on: Operatives, and the siege value on Drones and structures", () => {
  const b = price([], { weapon: 2, fireRate: 2 });
  const attack = term(b, /^attack$/);
  const siege = term(b, /^siege$/);
  assert.ok(attack > 0 && siege > 0, `${attack} ${siege}`);
  assert.ok(siege > attack, "most attacks land on Drones and structures, and that is where most of the price is");
  assert.equal(Math.round(attack + siege), b.total);
  // Weapon Power and Fire Rate still price each other: the product is in both terms.
  assert.ok(total([], { weapon: 2, fireRate: 2 }) > total([], { weapon: 2 }) + total([], { fireRate: 2 }));
  // Defence has no siege value.
  assert.equal(term(price([], { integrity: 3, plating: 2 }), /^siege$/), 0);
});

test("pricing: an on-hit Daemon never drops below its effect floor and adds wave and siege terms for extra classes", () => {
  const onOperatives = total([daemon("d", ["operative"])]);
  const onWaves = total([daemon("d", ["drone", "neutral"])]);
  const onStructures = total([daemon("d", ["structure"])]);
  const usual = total([daemon("d", ["operative", "drone", "neutral"])]);
  const everything = total([daemon("d", ["operative", "drone", "neutral", "structure"])]);
  assert.ok(onOperatives > 25 && onWaves >= onOperatives && onStructures >= onOperatives, `${onOperatives} ${onWaves} ${onStructures}`);
  assert.ok(usual >= onOperatives && everything >= usual, `${onOperatives} <= ${usual} <= ${everything}`);
  // The Daemon's own lines; the burst term is the build's and appears only beyond burstFree points per fight.
  const b = price([daemon("d", ["operative", "drone", "neutral", "structure"])]);
  assert.deepEqual(b.programs[0].lines.map((l) => l.term).filter((t) => t !== BURST).sort(), ["base Program fee", "on Drones and camps", "on structures", "value"]);
  // More fire rate, more triggers, on every class.
  assert.ok(total([daemon("d", ["structure"])], { fireRate: 4 }) - total([], { fireRate: 4 }) > onStructures);
  // Split: two Daemons of half the size cost what the one costs.
  assert.ok(total([daemon("a", ["operative", "structure"], 10), daemon("b", ["operative", "structure"], 10)]) >= total([daemon("d", ["operative", "structure"], 20)]) - 1);
});

test("pricing: what a Program does to structures adds a siege term on top and never discounts base effect cost", () => {
  const shot = (affects: string[], amount = 150): unknown => active("s", [{ block: "del.line", range: 12, width: 1, speed: 12, affects, onHit: [{ block: "dmg.direct", amount }] }], { castTime: 0.3, ...c });
  const withStructures = price([shot(["operative", "structure"])]);
  const without = price([shot(["operative"])]);
  const siege = lineCredits(withStructures, "s", "dmg.direct") - lineCredits(without, "s", "dmg.direct");
  assert.ok(siege > 5, `${siege}`);
  assert.ok(withStructures.programs[0].lines.some((l) => l.term === "on structures"));
  assert.equal(without.programs[0].lines.filter((l) => l.term === "on structures").length, 0);
  // Narrowing `affects` to ["structure"] never lowers the price below ["operative"].
  assert.ok(total([shot(["structure"])]) >= without.total, "structure-only never undercuts operative baseline");
  // Faster recharge increases total price strictly.
  const targetedSiege = total([{ id: "s", root: { block: "act.active", charges: time(10), do: [{ block: "del.target_enemy", range: 12, affects: ["structure"], effects: [{ block: "dmg.direct", amount: 150 }] }] } }]);
  const fast = price([active("s", [{ block: "del.target_enemy", range: 12, affects: ["structure"], effects: [{ block: "dmg.direct", amount: 150 }] }], { charges: time(5) })]).total;
  assert.ok(fast > targetedSiege, `${fast} against ${targetedSiege}`);
  // Split in two halves: not cheaper.
  assert.ok(total([shot(["structure"], 75), { ...(shot(["structure"], 75) as object), id: "t" }]) >= total([shot(["structure"], 150)]) - 1);
});

test("pricing: control is priced as what it enables: it costs more on a build that deals more damage", () => {
  const stun = targeted("stun", [{ block: "cc.stun", seconds: 1.5 }], 8, c);
  const nuke = targeted("nuke", [{ block: "dmg.direct", amount: 250 }], 8, c);
  const alone = price([stun]);
  const guarantees = term(alone, /^control guarantees/);
  assert.ok(guarantees > 0, "even alone a stun guarantees the owner's basic attacks");
  // With weapons bought, the same stun costs more: the cross term grows with the build's damage.
  const crossWeapons = total([stun], { weapon: 6, fireRate: 3 }) - total([], { weapon: 6, fireRate: 3 }) - total([stun]);
  assert.ok(crossWeapons > 50, `${crossWeapons}`);
  // With a damage Program in the build as well: more than the two apart, in either order of purchase.
  const crossNuke = total([stun, nuke]) - total([stun]) - total([nuke]);
  assert.ok(crossNuke > 20, `${crossNuke}`);
  assert.equal(total([stun, nuke]), total([nuke, stun]));
  // A root holds half as well as a stun, a slow by its strength; a push for the time of its flight.
  const g = (effects: unknown[]): number => term(price([targeted("x", effects, 8, c)]), /^control guarantees/);
  assert.ok(g([{ block: "cc.root", seconds: 1.5 }]) < guarantees && g([{ block: "cc.root", seconds: 1.5 }]) > 0);
  assert.ok(g([{ block: "cc.slow", pct: 0.4, seconds: 1.5 }]) < g([{ block: "cc.root", seconds: 1.5 }]));
  assert.ok(g([{ block: "cc.knockback", distance: 4 }]) > 0);
  // Control aimed at non-Operatives never drops its price to zero (invariant: Target classes).
  assert.ok(total([aimedAt("x", [{ block: "cc.stun", seconds: 1.5 }], ["drone"])]) >= total([aimedAt("x", [{ block: "cc.stun", seconds: 1.5 }], ["operative"])]));
  // And a stun on oneself is a drawback, not control.
  assert.equal(term(price([active("x", [{ block: "del.self", effects: [{ block: "cc.stun", seconds: 1.5 }] }], c)]), /^control/), 0);
});

test("pricing: chains of control cost more than their sum, and a longer stun more than in proportion", () => {
  const stun = (id: string, seconds: number, charges: unknown = time(10)): unknown => targeted(id, [{ block: "cc.stun", seconds }], 8, { charges });
  const one = total([stun("a", 1)]);
  const two = total([stun("a", 1), stun("b", 1)]);
  assert.ok(two > 2 * one + 30, `two stuns ${two}, twice one ${2 * one}`);
  const three = total([stun("a", 1), stun("b", 1), stun("c", 1)]);
  assert.ok(three - two > two - one, "every further stun in the build costs more than the one before");
  const long = total([stun("a", 2)]);
  assert.ok(long > 2 * one + 30, `2 s ${long}, twice 1 s ${2 * one}`);
  // One long stun and the same seconds in two Programs differ only by the second Program's base fee (25).
  assert.ok(Math.abs(two - long - 25) <= 1, `${long} ${two}`);
  // Rarely available control chains rarely.
  const rare = total([stun("a", 1), stun("b", 1, time(120))]) - total([stun("a", 1)]) - total([stun("b", 1, time(120))]);
  const often = two - 2 * one;
  assert.ok(rare > 0 && rare < often / 2, `${rare} ${often}`);
  assert.ok(term(price([stun("a", 1), stun("b", 1)]), /^control chains/) > 0);
});

test("pricing: splitting is never cheaper for the new terms", () => {
  const cmp = (whole: unknown[], parts: unknown[], what: string, aug: Record<string, number> = {}): void => {
    const w = total(whole, aug);
    const p = total(parts, aug);
    assert.ok(p >= w - 1, `${what}: split ${p}, whole ${w}`);
  };
  const stunNuke = (id: string, seconds: number, amount: number): unknown => targeted(id, [{ block: "cc.stun", seconds }, { block: "dmg.direct", amount }], 8, c);
  // Control and the damage it guarantees, in one Program or in two, with and without weapons.
  for (const aug of [{}, { weapon: 5, fireRate: 2 }] as Record<string, number>[]) {
    cmp([stunNuke("a", 1.5, 200)], [targeted("a", [{ block: "cc.stun", seconds: 1.5 }], 8, c), targeted("b", [{ block: "dmg.direct", amount: 200 }], 8, c)], "stun and damage", aug);
    cmp([stunNuke("a", 2, 200)], [stunNuke("a", 1, 100), stunNuke("b", 1, 100)], "a stun cut in two", aug);
    cmp([targeted("a", [{ block: "cc.root", seconds: 2 }, { block: "cc.slow", pct: 0.4, seconds: 2 }], 8, c)], [targeted("a", [{ block: "cc.root", seconds: 2 }], 8, c), targeted("b", [{ block: "cc.slow", pct: 0.4, seconds: 2 }], 8, c)], "root and slow", aug);
  }
  // Two charges against two Programs with one charge at half the rate each.
  cmp([targeted("a", [{ block: "cc.stun", seconds: 1 }], 8, { charges: time(10, 2) })], [targeted("a", [{ block: "cc.stun", seconds: 1 }], 8, { charges: time(20) }), targeted("b", [{ block: "cc.stun", seconds: 1 }], 8, { charges: time(20) })], "charges of a stun");
  // Siege damage, as one Program and as two.
  const siege = (id: string, amount: number): unknown => aimedAt(id, [{ block: "dmg.direct", amount }], ["operative", "structure"]);
  cmp([siege("a", 200)], [siege("a", 100), siege("b", 100)], "siege damage");
  // A cost in Credits cannot be moved to where it discounts more: it belongs to the Program that has it.
  const paid = (id: string, amount: number, credits: number): unknown => targeted(id, [{ block: "dmg.direct", amount }], 8, { ...c, cost: { block: "res.cost", credits } });
  cmp([paid("a", 300, 2000)], [paid("a", 290, 0), paid("b", 10, 2000)], "credit cost on a token Program");
  // A self-silence earns nothing by being moved to its own Program.
  const quiet = { block: "del.self", effects: [{ block: "cc.silence", seconds: 5 }] };
  cmp([active("a", [{ block: "del.target_enemy", range: 8, effects: [HIT_50] }, quiet], c), targeted("o", [HIT_50], 8, c)], [targeted("a", [HIT_50], 8, c), active("b", [{ block: "def.heal", amount: 1 }, quiet], c), targeted("o", [HIT_50], 8, c)], "silence in a Program of its own");
});

test("pricing: a rebuild of equal value costs nothing with the new terms in the build", () => {
  const s = scene();
  const p = s.world.players[0];
  const spawn = s.ctx.bases[p.team].spawns[p.slot];
  const e = operative(s, 0);
  e.x = spawn.x;
  e.y = spawn.y;
  p.credits = 100000;
  const stun = targeted("stun", [{ block: "cc.stun", seconds: 1.2 }, { block: "dmg.direct", amount: 80 }], 8, { ...c, cost: { block: "res.cost", credits: 30, bandwidth: 20 } });
  const siege = aimedAt("siege", [{ block: "dmg.direct", amount: 120 }], ["operative", "drone", "structure"]) as { id: string };
  const hush = active("hush", [{ block: "del.target_enemy", range: 8, effects: [{ block: "cc.silence", seconds: 2 }, { block: "st.vulnerable", pct: 0.3, seconds: 3 }] }, { block: "del.self", effects: [{ block: "cc.root", seconds: 1 }, { block: "vis.reveal", seconds: 4 }] }], c);
  const build = { augments: { weapon: 2, fireRate: 1 }, programs: [stun, siege, hush, daemon("d", ["operative", "structure"])] };
  const value = buildPrice(s.ctx, build);
  const first = commitBuild(s.ctx, s.world, 0, build);
  assert.deepEqual([first.ok, first.cost], [true, value]);
  // The same value in another shape: other ids, another order.
  const renamed = { augments: { fireRate: 1, weapon: 2 }, programs: [{ ...(daemon("x", ["operative", "structure"]) as object) }, { ...hush, id: "h2" }, { ...siege, id: "s2" }, { ...stun, id: "t2" }] };
  assert.equal(buildPrice(s.ctx, renamed), value);
  const second = commitBuild(s.ctx, s.world, 0, renamed);
  assert.deepEqual([second.ok, second.cost], [true, 0]);
  // And back again.
  assert.equal(commitBuild(s.ctx, s.world, 0, build).cost, 0);
});

test("pricing: recharge by hits counts basic attacks for the measured share and Program hits on top", () => {
  const uses = (source: unknown, aug: Record<string, number> = {}): number => price([targeted("z", [HIT_50], 10, { charges: { block: "act.charges", max: 1, sources: [source] } })], aug).programs[0].usesPerMinute;
  const near = (a: number, b: number): boolean => Math.abs(a - b) < 1e-6;
  // 60 attacks per minute, 8 % of them on Operatives, 4 hits per charge.
  assert.ok(near(uses({ block: "rch.hit", count: 4, classes: ["enemyOperative"], with: "attack" }), (60 * 0.08) / 4));
  assert.ok(near(uses({ block: "rch.hit", count: 4, classes: ["enemyOperative"], with: "program" }), 6 / 4), "Program hits: the measured most per minute");
  assert.ok(near(uses({ block: "rch.hit", count: 4, classes: ["enemyOperative"], with: "any" }), (60 * 0.08 + 6) / 4));
  assert.ok(uses({ block: "rch.hit", count: 4, classes: ["enemyOperative"], with: "attack" }, { fireRate: 5 }) > (60 * 0.08) / 4, "attacks follow the purchased fire rate");
  // Time stays the most expensive source: an event source that fills as fast in the best case is priced lower.
  const byTime = total([targeted("z", [HIT_50], 10, { charges: time(10) })]);
  const byHits = total([targeted("z", [HIT_50], 10, { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.hit", count: 10, classes: ["enemyOperative"], with: "attack" }] } })]);
  assert.ok(byHits < byTime, `${byHits} against ${byTime}`);
});

test("pricing: in a mode with teams, control also counts what the allies land on a held target", () => {
  const balance = loadBalance();
  const stun = { augments: {}, programs: [targeted("stun", [{ block: "cc.stun", seconds: 1.5 }], 8, c)] };
  const nuke = { augments: {}, programs: [targeted("nuke", [{ block: "dmg.direct", amount: 200 }], 8, c)] };
  const duel = createPreview(balance, DEFAULT_PRICING, 3);
  const team = createPreview(balance, DEFAULT_PRICING, 3, 4);
  assert.equal(createPreview(balance, DEFAULT_PRICING, 3, 1).price(stun), duel.price(stun), "without a team size the price is that of a duel");
  assert.ok(team.price(stun) > duel.price(stun) + 50, `${team.price(stun)} against ${duel.price(stun)}`);
  assert.equal(team.price(nuke), duel.price(nuke), "what holds nobody does not depend on the team");
  // Three allies at allyFollowUp damage per second, weighted by controlEnables and targetedPremium.
  const kc = DEFAULT_PRICING.coefficients;
  const g = kc.fightsPerMinute.value + kc.fightShare.value * 6;
  const expectedAlly =
    kc.creditsPerValue.value * g * 1.5 * kc.targetedPremium.value * 3 * kc.allyFollowUp.value * kc.controlEnables.value;
  assert.ok(Math.abs(team.price(stun) - duel.price(stun) - expectedAlly) <= 3);
});

test("pricing: heals and shields are worth more on an armoured build, and a heal counts out of fights too", () => {
  const heal = active("h", [{ block: "def.heal", amount: 150 }], c);
  const shield = active("s", [{ block: "def.shield", amount: 150, seconds: 4 }], c);
  for (const p of [heal, shield]) {
    const cross = total([p], { plating: 6 }) - total([], { plating: 6 }) - total([p]);
    assert.ok(cross > 20, `Plating makes it dearer: ${cross}`);
    assert.ok(Math.abs(total([p], { weapon: 3 }) - total([], { weapon: 3 }) - total([p])) <= 1, "weapons do not");
  }
  // In either order of purchase the build costs the same.
  assert.equal(total([heal, shield], { plating: 4, integrity: 2 }), total([shield, heal], { integrity: 2, plating: 4 }));
  // Both heals and shields count a share of all uses per minute (`healUseShare` / `shieldUseShare`) beyond fight uses.
  const g10 = DEFAULT_PRICING.coefficients.fightsPerMinute.value + DEFAULT_PRICING.coefficients.fightShare.value * 6;
  const hShare = DEFAULT_PRICING.coefficients.healUseShare.value;
  const sShare = DEFAULT_PRICING.coefficients.shieldUseShare.value;
  const hVal = DEFAULT_PRICING.coefficients.healValue.value;
  const sVal = DEFAULT_PRICING.coefficients.shieldValue.value;
  const shieldTail = 1 + (0.18 * (4 - 3)) / (4 + 3);
  const ratio = lineCredits(price([heal]), "h", "def.heal") / lineCredits(price([shield]), "s", "def.shield");
  const expected = (hVal * Math.max(g10, 6 * hShare)) / (sVal * Math.max(g10, 6 * sShare) * shieldTail);
  assert.ok(Math.abs(ratio - expected) < 0.02, `${ratio} vs ${expected}`);
  // Split in two halves: not cheaper.
  const half = (id: string): unknown => active(id, [{ block: "def.heal", amount: 75 }], c);
  assert.ok(total([half("a"), half("b")], { plating: 6 }) >= total([heal], { plating: 6 }) - 1);
});
