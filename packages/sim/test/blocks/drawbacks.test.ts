// Costs and chosen drawbacks added with the price revision: Credits per use, silence, vulnerability, giving the
// own position away, and the rules decided for blinks (possible while rooted, not while stunned or
// knocked up).
import assert from "node:assert/strict";
import { test } from "node:test";
import { CC_AIRBORNE, CC_ROOT, CC_STUN, DEFAULT_PRICING, seenByTeam } from "../../src/index.ts";
import { hit, operative, place, privateEvents, run, seconds, send } from "../helpers.ts";
import { A, B, HIT_50, active, cast, compiled, duel, equip, errorsOf, lineCredits, price, programState, recharge, targeted, total, totalDamage, withoutBurst } from "../programs.ts";

const time = (secs: number): unknown => ({ block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: secs }] });
const self = (effects: unknown[]): unknown => ({ block: "del.self", effects });

test("mob.blink resolver: a blink is possible while rooted and impossible while stunned or knocked up", () => {
  for (const [block, flag, reason] of [["cc.root", CC_ROOT, null], ["cc.stun", CC_STUN, "disabled"], ["cc.airborne", CC_AIRBORNE, "disabled"]] as [string, number, string | null][]) {
    const s = duel(5);
    const b = operative(s, B);
    equip(s, A, [targeted("hold", [{ block, seconds: 2 }])]);
    equip(s, B, [active("blink", [{ block: "mob.blink", distance: 5 }])]);
    cast(s, A, "hold", { target: b }, 1);
    assert.equal(b.cc & flag, flag, block);
    const x = b.x;
    const r = cast(s, B, "blink", { x: 60, y: 17 }, 1);
    assert.equal(r.reason, reason, `${block}: the cast is ${reason === null ? "accepted" : "refused"}`);
    assert.equal(Math.abs(b.x - x) > 4, reason === null, `${block}: ${reason === null ? "it moved" : "it stayed"}`);
    // A refused cast spends nothing.
    if (reason !== null) assert.equal(programState(s, B, "blink").charges, 1);
  }
});

test("res.cost resolver: Credits per use are taken from the owner, told privately, and a use without them is refused", () => {
  const s = duel(5);
  const b = operative(s, B);
  equip(s, A, [targeted("paid", [HIT_50], 10, { cost: { block: "res.cost", credits: 120 } })]);
  const p = s.world.players[A];
  // Passive income keeps running while the test casts; what is checked is the step of 120.
  p.credits = 300;
  const spentBefore = p.spent;
  assert.equal(cast(s, A, "paid", { target: b }, 1).reason, null);
  assert.ok(p.credits >= 180 && p.credits < 190, `${p.credits}`);
  assert.equal(p.spent, spentBefore, "it is not a purchase: the build's price is untouched");
  assert.deepEqual(privateEvents(s, A, "credits").filter((e) => e.reason === "programCost").map((e) => e.amount), [-120]);
  assert.equal(privateEvents(s, B, "credits").filter((e) => e.reason === "programCost").length, 0, "the other side is not told");
  recharge(s, A);
  p.credits = 60;
  const before = b.hp;
  assert.equal(cast(s, A, "paid", { target: b }, 1).reason, "noCredits");
  assert.equal(programState(s, A, "paid").charges, 1, "the charge stays");
  assert.ok(p.credits >= 60 && p.credits < 70 && b.hp >= before, "nothing is spent and nothing happens");
  // Credits are a cost per use, not an upkeep, and they are whole.
  assert.match(errorsOf({ id: "t", root: { block: "act.toggle", charges: time(4), upkeep: { block: "res.cost", credits: 5 }, while: [{ block: "st.buff", stat: "plating", amount: 10 }] } }).join(" "), /Credits cannot be an upkeep/);
  assert.match(errorsOf(targeted("x", [HIT_50], 10, { cost: { block: "res.cost", credits: 1.5 } })).join(" "), /credits/);
  assert.equal(compiled(targeted("x", [HIT_50])).cost.credits, 0);
});

test("res.cost price: Credits per use lower the price by the expected uses, capped at a quarter of the Program", () => {
  const nuke = (credits: number, secs = 10): unknown => targeted("z", [{ block: "dmg.direct", amount: 300 }], 10, credits > 0 ? { charges: time(secs), cost: { block: "res.cost", credits } } : { charges: time(secs) });
  const plain = total([nuke(0)]);
  const small = total([nuke(10)]);
  const large = total([nuke(2000)]);
  assert.ok(small < plain && large < small, `${plain} ${small} ${large}`);
  // 10 Credits x g (fightsPerMinute + fightShare * 6) x creditCostMinutes x creditCostShare.
  const g10 = DEFAULT_PRICING.coefficients.fightsPerMinute.value + DEFAULT_PRICING.coefficients.fightShare.value * 6;
  const expectedSmall = 10 * g10 * DEFAULT_PRICING.coefficients.creditCostMinutes.value * DEFAULT_PRICING.coefficients.creditCostShare.value;
  assert.ok(Math.abs(plain - small - expectedSmall) <= 1.5, `${plain - small} vs ${expectedSmall}`);
  // The cap is on what the Program itself is worth; the burst term (damage per fight, squared) is not a part of
  // that and no cost changes it, so the comparison is made before it.
  // The cap is on the Program's variable value above the base fee (`programFloor` = 25), approached smoothly.
  const keep = 1 - DEFAULT_PRICING.coefficients.creditCostCap.value;
  const plainVar = withoutBurst([nuke(0)]) - 25;
  const largeVar = withoutBurst([nuke(2000)]) - 25;
  assert.ok(largeVar >= plainVar * keep - 1.5 && largeVar <= plainVar * (keep + 0.05) + 1.5, `three quarters of variable price remain: ${largeVar} of ${plainVar}`);
  // A rare, decisive Program pays rarely, so its discount is small.
  const rare = total([nuke(0, 120)]) - total([nuke(60, 120)]);
  const often = total([nuke(0, 6)]) - total([nuke(60, 6)]);
  assert.ok(rare < often / 4 && rare > 0, `${rare} against ${often}`);
  // Together with other costs the cap on runtime costs holds: never more than half.
  const stacked = total([targeted("z", [{ block: "dmg.direct", amount: 300 }], 10, { cost: { block: "res.cost", credits: 2000, bandwidth: 1000, integrity: 500 } })]);
  assert.ok(stacked >= plain * 0.5 - 1, `${stacked} of ${plain}`);
  assert.ok(lineCredits(price([nuke(40)]), "z", "res.cost") < 0);
});

test("cc.silence resolver: no Program casts for its duration; walking, attacking and Daemons go on", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("hush", [{ block: "cc.silence", seconds: 2 }])]);
  equip(s, B, [targeted("zap", [HIT_50]), { id: "sting", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 30, type: "override" }] } } }, { id: "tog", root: { block: "act.toggle", charges: time(1), while: [{ block: "st.buff", stat: "plating", amount: 10 }] } }]);
  assert.equal(cast(s, B, "tog", {}, 1).reason, null);
  cast(s, A, "hush", { target: b }, 1);
  assert.equal(cast(s, B, "zap", { target: a }).reason, "silenced");
  assert.equal(programState(s, B, "zap").charges, 1, "nothing is spent");
  assert.equal(cast(s, B, "tog", {}, 1).reason, null, "a toggle that is on can be switched off");
  const x = b.x;
  send(s, B, { type: "move", x: b.x + 3, y: b.y });
  run(s, seconds(s, 0.5));
  assert.ok(b.x > x + 1, "it walks");
  const log = hitWith(s, b, a);
  assert.ok(log >= 30, "its on-hit Daemon still fires");
  run(s, seconds(s, 2));
  assert.equal(cast(s, B, "zap", { target: a }).reason, null, "and after two seconds it casts again");
});

function hitWith(s: ReturnType<typeof duel>, attacker: ReturnType<typeof operative>, target: ReturnType<typeof operative>): number {
  const before = target.hp;
  hit(s, target, 10, attacker, "override", "basicAttack");
  run(s, 3);
  return before - target.hp;
}

test("cc.silence price: a silence costs less than a stun; on oneself it is worth what it keeps the build from casting", () => {
  assert.ok(total([targeted("z", [{ block: "cc.silence", seconds: 2 }])]) < total([targeted("z", [{ block: "cc.stun", seconds: 2 }])]) / 2);
  const nuke = (extra: unknown[] = []): unknown => active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300 }] }, ...extra]);
  const other = targeted("other", [{ block: "dmg.direct", amount: 200 }]);
  const quiet = nuke([self([{ block: "cc.silence", seconds: 4 }])]);
  // Alone there is nothing else to cast: the drawback costs nothing and earns nothing.
  assert.equal(total([quiet]), total([nuke()]));
  // With another Program in the build it is a real drawback.
  const saved = total([nuke(), other]) - total([quiet, other]);
  assert.ok(saved > 20, `${saved}`);
  assert.ok(total([quiet, other]) >= total([other]) + total([nuke()]) * 0.6 - 1, "the cap on drawbacks holds");
  // Passive Programs are not silenced, so they do not count.
  const daemon = { id: "d", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", effects: [{ block: "dmg.direct", amount: 20 }] } } };
  assert.equal(total([quiet, daemon]), total([nuke(), daemon]));
});

test("st.vulnerable resolver: the unit takes more damage of every kind for the duration; the strongest applies", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("mark", [{ block: "st.vulnerable", pct: 0.5, seconds: 3 }]), targeted("mark2", [{ block: "st.vulnerable", pct: 0.2, seconds: 3 }]), targeted("zap", [{ block: "dmg.direct", amount: 100, type: "override" }])]);
  const plain = totalDamage(cast(s, A, "zap", { target: b }, 2).log, b);
  recharge(s, A);
  cast(s, A, "mark", { target: b }, 1);
  cast(s, A, "mark2", { target: b }, 1);
  assert.deepEqual(b.cc & (CC_STUN | CC_ROOT | CC_AIRBORNE), 0, "it is not control: the unit acts freely");
  const more = totalDamage(cast(s, A, "zap", { target: b }, 2).log, b);
  assert.ok(Math.abs(more - plain * 1.5) < 0.01, `${more} against ${plain}`);
  const before = b.hp;
  hit(s, b, 40, a, "override", "basicAttack");
  run(s, 2);
  assert.ok(Math.abs(before - b.hp - 60) < 2.5, "basic attacks too");
  run(s, seconds(s, 3));
  recharge(s, A);
  assert.ok(Math.abs(totalDamage(cast(s, A, "zap", { target: b }, 2).log, b) - plain) < 0.01, "and it ends");
});

test("st.vulnerable price: stronger and longer cost more; on oneself it lowers the price within the cap", () => {
  const v = (pct: number, secs: number): number => total([targeted("z", [{ block: "st.vulnerable", pct, seconds: secs }])]);
  assert.ok(v(0.2, 3) < v(0.4, 3) && v(0.4, 3) < v(0.4, 6));
  const nuke = (extra: unknown[] = []): unknown => active("nuke", [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 300 }] }, ...extra]);
  const plain = total([nuke()]);
  const exposed = total([nuke([self([{ block: "st.vulnerable", pct: 0.3, seconds: 4 }])])]);
  const reckless = total([nuke([self([{ block: "st.vulnerable", pct: 1, seconds: 20 }, { block: "cc.slow", pct: 0.9, seconds: 10 }])])]);
  assert.ok(exposed < plain && reckless < exposed);
  assert.ok(reckless >= plain * 0.6 - 1, "drawbacks never pay for more than 40 % of a Program");
});

test("vis.reveal resolver: inside del.self the owner gives its position away to the other team", () => {
  const s = duel(5);
  const a = operative(s, A);
  equip(s, A, [active("flare", [{ block: "def.heal", amount: 10 }, self([{ block: "vis.reveal", seconds: 3 }])])]);
  // Far from every enemy eye.
  place(s, a, 8, 17);
  place(s, operative(s, B), 64, 17);
  run(s, 2);
  assert.equal(seenByTeam(a, 1), false);
  cast(s, A, "flare", {}, 2);
  assert.equal(seenByTeam(a, 1), true, "team B sees it through the fog");
  run(s, seconds(s, 3) + 2);
  assert.equal(seenByTeam(a, 1), false, "for three seconds");
});

test("vis.reveal price: giving the own position away is a small drawback", () => {
  const plain = total([active("z", [{ block: "def.heal", amount: 300 }])]);
  const shown = total([active("z", [{ block: "def.heal", amount: 300 }, self([{ block: "vis.reveal", seconds: 10 }])])]);
  assert.ok(shown < plain && shown > plain * 0.85, `${shown} against ${plain}`);
});

test("pricing: a drawback that costs its owner nothing earns no discount", () => {
  const strike = { block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 60 }] };
  // A channel keeps its owner in place for three seconds anyway: a self-root of that length is no drawback.
  const channel = (extra: unknown[]): unknown => ({ id: "c", root: { block: "act.channel", seconds: 3, interval: 0.5, charges: time(12), onStart: extra, onTick: [strike] } });
  assert.equal(total([channel([self([{ block: "cc.root", seconds: 3 }])])]), total([channel([])]));
  assert.equal(total([channel([self([{ block: "cc.slow", pct: 0.8, seconds: 2.5 }])])]), total([channel([])]));
  // Beyond the channel it is one, for the seconds beyond.
  const longer = total([channel([self([{ block: "cc.root", seconds: 6 }])])]);
  assert.ok(longer < total([channel([])]));
  // The same root on an instant cast is a drawback in full, and the wind-up of a cast takes its length off.
  const instant = (castTime: number, extra: unknown[]): unknown => active("a", [strike, ...extra], { castTime, charges: time(12) });
  const full = total([instant(0, [])]) - total([instant(0, [self([{ block: "cc.root", seconds: 2 }])])]);
  const wound = total([instant(1.5, [])]) - total([instant(1.5, [self([{ block: "cc.root", seconds: 2 }])])]);
  assert.ok(full > 0 && wound > 0 && wound < full * 0.6, `${full} ${wound}`);
});

test("cc.stun resolver: control fatigue is on by default (6 s, 0.5x) and can be switched off in balance data", () => {
  const stunFor = (s: ReturnType<typeof duel>, program: string): number => {
    const b = operative(s, B);
    cast(s, A, program, { target: b }, 0);
    let ticks = 0;
    while ((b.cc & (CC_STUN | CC_AIRBORNE)) !== 0 && ticks < 300) {
      run(s, 1);
      ticks++;
    }
    return ticks;
  };
  const kit = [targeted("one", [{ block: "cc.stun", seconds: 1 }]), targeted("two", [{ block: "cc.stun", seconds: 1 }]), targeted("up", [{ block: "cc.airborne", seconds: 1 }]), targeted("root", [{ block: "cc.root", seconds: 1 }])];
  // Switched off in balance data: every stun lasts its full second, however close they follow each other.
  const plain = duel(5, { balance: { programs: { controlFatigueSeconds: 0, controlFatigueFactor: 0.5 } } });
  equip(plain, A, kit);
  const full = stunFor(plain, "one");
  assert.ok(full >= 29 && full <= 31, `${full}`);
  assert.equal(stunFor(plain, "two"), full);
  assert.equal(operative(plain, B).statusCount, 0, "and no marker is left");
  // As shipped (6 s, 0.5x): half, then a quarter, for stuns and knock-ups alike; a root is not touched.
  const s = duel(5);
  equip(s, A, kit);
  const b = operative(s, B);
  assert.equal(stunFor(s, "one"), full, "the first one lasts its full length");
  const second = stunFor(s, "two");
  assert.ok(Math.abs(second - full / 2) <= 1, `the second lasts half: ${second}`);
  const third = stunFor(s, "up");
  assert.ok(Math.abs(third - full / 4) <= 1, `a knock-up counts the same way: ${third}`);
  cast(s, A, "root", { target: b }, 1);
  assert.equal(b.cc & CC_ROOT, CC_ROOT);
  run(s, 20);
  assert.equal(b.cc & CC_ROOT, CC_ROOT, "the root still lasts its second");
  // Six seconds after the last hard control the marker is gone and the next stun is whole again.
  run(s, seconds(s, 7));
  recharge(s, A);
  assert.equal(stunFor(s, "one"), full);
});
