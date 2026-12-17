// Healing and shields (def.*), and the stat changes of st.* and vis.reveal. Reactive defences are priced as if
// they always came in time (spec v3 section 8): a script places them perfectly.
import { controllable, evalAmount, liveUnit, ownerOf, ticksOf } from "../api.ts";
import { emitHeal } from "../../systems/events.ts";
import { BUFF_STATS, addStatus, applyHealCut } from "../status.ts";
import type { Amount, BlockSpec, ParamSpec } from "../types.ts";
import { appliedSeconds, armourFactor, buffUptime, holdTicks, seconds } from "./common.ts";

/** Seconds between two pulses of healing over time. */
const HOT_INTERVAL = 0.5;

export const defHeal: BlockSpec = {
  id: "def.heal",
  axis: "def",
  tier: 1,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Restores Integrity, at once or spread over a duration.",
  note: "Never above the maximum. Structures cannot be healed.",
  params: {
    amount: { kind: "amount", max: 3000, doc: "Integrity restored in total (flat and scaling parts)." },
    seconds: seconds(0, 20, "0 = at once; otherwise the amount is spread over this time in pulses of half a second.", 0),
  },
  slots: {},
  check(n, _nodes, err) {
    const secs = n.p.seconds as number;
    if (secs > 0 && secs < HOT_INTERVAL) err(`"seconds" must be 0 (instant) or at least ${HOT_INTERVAL} s`);
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const secs = n.p.seconds as number;
    if (secs > 0) {
      addStatus(rt, x, n, t, "hot", { value: 0, ticks: ticksOf(rt, secs), interval: ticksOf(rt, HOT_INTERVAL), c });
      return;
    }
    const owner = ownerOf(rt, x);
    const power = 1 + owner.healPower;
    const amount = applyHealCut(t, evalAmount(rt, x, c, n.p.amount as Amount, 3000) * power);
    const before = t.hp;
    t.hp = Math.min(t.maxHp, t.hp + amount);
    emitHeal(rt.world, t, t.hp - before, owner);
  },
  pulse(rt, n, s, t) {
    const c = { targetId: t.id, x: t.x, y: t.y, sx: t.x, sy: t.y, ax: t.x, ay: t.y, dx: 1, dy: 0, aimId: 0, dist: s.dist, stacks: s.stacks, mul: s.mul, self: false, hold: false };
    const owner = ownerOf(rt, s.exec);
    const total = evalAmount(rt, s.exec, c, n.p.amount as Amount, 3000) * (1 + owner.healPower);
    const perPulse = applyHealCut(t, (total * HOT_INTERVAL) / (n.p.seconds as number));
    const before = t.hp;
    t.hp = Math.min(t.maxHp, t.hp + perPulse);
    emitHeal(rt.world, t, t.hp - before, owner);
  },
  value(pr, n) {
    // A heal does not wait for a fight: Integrity is lost all the time, and every point restored keeps its owner on
    // the lane. Stored charges beyond 1 still raise burst-heal value monotonically (r = g / g1 >= 1), and spreading
    // healing over time (`seconds > 0`) discounts slightly against instant healing.
    const baseAll = pr.sustained || pr.g <= 0 ? 1 : Math.max(1, (pr.uses * pr.k("healUseShare")) / pr.g);
    const r = pr.sustained || pr.g1 <= 0 ? 1 : Math.max(1, pr.g / pr.g1);
    const all = baseAll * (1 + 0.6 * (r - 1));
    // Bounded HoT discount: out of combat a heal-over-time restores full Integrity, so longer durations never
    // collapse below 80% of instant heal value (closes run-11 h5-6 / h4-10 4–6.45 s HoT discount farming).
    const overTime = 0.8 + 0.2 / (1 + 0.25 * (n.p.seconds as number));
    const power = 1 + Math.max(0, pr.stats.healPower) / 100;
    return pr.k("healValue") * pr.amount(n.p.amount as Amount, n) * power * all * overTime * armourFactor(pr);
  },
};

export const defShield: BlockSpec = {
  id: "def.shield",
  axis: "def",
  tier: 1,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Temporary extra Integrity that takes damage first and expires.",
  note: "Absorbs every damage type after Plating and Firewall. Shields from different blocks add up; the oldest is used first. A live shield reserves its Program's price (see transaction).",
  params: {
    amount: { kind: "amount", max: 3000, doc: "Damage the shield absorbs." },
    seconds: seconds(0.5, 20, "Duration."),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const power = 1 + ownerOf(rt, x).healPower;
    addStatus(rt, x, n, t, "shield", { value: evalAmount(rt, x, c, n.p.amount as Amount, 3000) * power, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n) {
    // A short shield has to be timed; above 3 s extra duration still carries smooth diminishing value without clamping.
    const secs = n.p.seconds as number;
    const lasting = pr.k("shieldBase") + Math.min(3, secs) * pr.k("shieldPerSecond") + (secs > 3 ? (0.18 * (secs - 3)) / (secs + 3) : 0);
    // Like a heal, a shield does not wait for a fight: Integrity is lost on the lane all the time (to Drones and
    // structures as much as to Operatives), and a script puts every charge in front of damage that is coming. So
    // the uses that count are a share of all uses per minute (`shieldUseShare`), where that is more than the
    // uses g(U) keeps for fights. At 0 the term is off and a shield is priced for its uses in fights alone.
    const all = pr.sustained || pr.g <= 0 ? 1 : Math.max(1, (pr.uses * pr.k("shieldUseShare")) / pr.g);
    // Shields take damage after Plating and Firewall, so they too are worth more on an armoured build.
    const power = 1 + Math.max(0, pr.stats.healPower) / 100;
    return pr.k("shieldValue") * pr.amount(n.p.amount as Amount, n) * power * lasting * all * armourFactor(pr);
  },
};

const STAT: ParamSpec = { kind: "enum", values: BUFF_STATS, doc: "The stat that changes." };
/** Largest sensible change per stat, so that a typo cannot buy a thousand attacks per second. */
const STAT_CAP: Record<string, number> = { weaponPower: 1000, plating: 500, firewall: 500, fireRate: 3, regen: 100 };

export const stBuff: BlockSpec = {
  id: "st.buff",
  axis: "st",
  tier: 1,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Raises a stat of the unit for a duration: Weapon Power, Plating, Firewall, Fire Rate or regeneration.",
  note: "Buffs from different blocks add up. In the always-on part of a passive or a toggle the buff has no end and is priced exactly like the Augment for the same stat. With `perStack` inside stk.stack, scales by the current stack count.",
  params: {
    stat: STAT,
    amount: { kind: "number", min: 0, max: 1000, def: 0, unit: "points", doc: "Base amount added (Fire Rate in attacks per second, regeneration in Integrity per second)." },
    perStack: { kind: "number", min: 0.01, max: 500, optional: true, unit: "points per stack", doc: "Extra amount added per stack handed over by stk.stack." },
    seconds: seconds(0.5, 60, "Duration.", 5),
  },
  slots: {},
  check(n, _nodes, err) {
    const stat = n.p.stat as string;
    const cap = STAT_CAP[stat];
    const amount = n.p.amount as number;
    const perStack = (n.p.perStack as number | undefined) ?? 0;
    if (amount <= 0 && perStack <= 0) err('give "amount" or "perStack"');
    if (amount > cap) err(`"amount" for ${stat} may be at most ${cap}`);
    if (perStack > cap) err(`"perStack" for ${stat} may be at most ${cap}`);
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const stat = n.p.stat as string;
    const total = Math.min(STAT_CAP[stat], (n.p.amount as number) + ((n.p.perStack as number | undefined) ?? 0) * c.stacks);
    if (total <= 0) return;
    const perTick = stat === "regen" ? rt.ctx.rules.tickRate : 1;
    addStatus(rt, x, n, t, "buff", { value: total / perTick, stat, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const stat = n.p.stat as string;
    const amount = Math.min(STAT_CAP[stat], (n.p.amount as number) + ((n.p.perStack as number | undefined) ?? 0) * pr.stacks);
    if (amount <= 0) return 0;
    if (pr.holding) {
      // Priced with the Augments: the standing stats of the build include it.
      pr.standing(stat, amount);
      return 0;
    }
    const secs = n.p.seconds as number;
    const up = buffUptime(pr, secs, env);
    pr.timedBuff(stat, amount, up);
    const perUse = pr.sustained ? 1 : Math.max(1e-9, pr.g);
    const effW = Math.max(1e-9, env.w > 0 ? env.w : env.fire);
    const fightVal = pr.timedStatValue(stat, amount, up, "fight") * up * Math.max(1, effW) * env.units;
    const siegeVal = pr.timedStatValue(stat, amount, up, "siege") * up;
    return (fightVal + siegeVal) / (perUse * effW);
  },
};

export const stDebuff: BlockSpec = {
  id: "st.debuff",
  axis: "st",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  sustainable: true,
  summary: "Lowers a stat of the unit for a duration (a Fire Rate debuff is the survey's fire-rate slow).",
  note: "Plating and Firewall can be pushed below zero only as far as zero counts: mitigation never turns into extra damage. With `perStack` inside stk.stack, scales by the current stack count.",
  params: {
    stat: STAT,
    amount: { kind: "number", min: 0, max: 1000, def: 0, unit: "points", doc: "Base amount taken away." },
    perStack: { kind: "number", min: 0.01, max: 500, optional: true, unit: "points per stack", doc: "Extra amount taken away per stack handed over by stk.stack." },
    seconds: seconds(0.5, 30, "Duration.", 4),
  },
  slots: {},
  check(n, _nodes, err) {
    const stat = n.p.stat as string;
    const cap = STAT_CAP[stat];
    const amount = n.p.amount as number;
    const perStack = (n.p.perStack as number | undefined) ?? 0;
    if (amount <= 0 && perStack <= 0 && n.scales?.amount === undefined) err('give "amount" or "perStack"');
    if (amount > cap) err(`"amount" for ${stat} may be at most ${cap}`);
    if (perStack > cap) err(`"perStack" for ${stat} may be at most ${cap}`);
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const stat = n.p.stat as string;
    const total = Math.min(STAT_CAP[stat], (n.p.amount as number) + ((n.p.perStack as number | undefined) ?? 0) * c.stacks);
    if (total <= 0) return;
    const perTick = stat === "regen" ? rt.ctx.rules.tickRate : 1;
    addStatus(rt, x, n, t, "debuff", { value: total / perTick, stat, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const stat = n.p.stat as string;
    const amount = Math.min(STAT_CAP[stat], (n.p.amount as number) + ((n.p.perStack as number | undefined) ?? 0) * pr.stacks);
    if (amount <= 0) return 0;
    if (pr.holding && env.self) {
      // A lasting debuff on oneself is a stat given up: it lowers the standing stats.
      pr.standing(stat, -amount);
      return 0;
    }
    return pr.k(`debuff.${stat}`) * amount * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const stVulnerable: BlockSpec = {
  id: "st.vulnerable",
  axis: "st",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "The unit takes more damage of every type for a duration.",
  note: "Applied after Plating and Firewall and before shields. Several of these do not add up: the strongest applies. Structures are immune. Inside del.self it is a chosen drawback: more damage taken for a while after the use.",
  params: {
    pct: { kind: "number", min: 0.05, max: 1, unit: "share", doc: "Share of extra damage taken (0.25 = a quarter more)." },
    seconds: seconds(0.5, 20, "Duration.", 4),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "vulnerable", { value: n.p.pct as number, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    // The extra share of what a unit takes per second while it is being fought.
    return pr.k("vulnerablePerSecond") * (n.p.pct as number) * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const visReveal: BlockSpec = {
  id: "vis.reveal",
  axis: "vis",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Marks a unit as visible to the owner's team for a duration, whatever the fog or cover says.",
  note: "Area reveals are this block inside an area delivery or a zone (vis.reveal_area and vis.reveal_target of the survey). There is no stealth yet, so nothing is detected beyond fog and cover.",
  params: { seconds: seconds(0.5, 30, "Duration.") },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    // Inside del.self the owner gives its own position away: the other team sees it for the duration.
    addStatus(rt, x, n, t, "reveal", { value: c.self ? 2 : 1, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    return pr.k("revealPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
};
