// Damage blocks (dmg.*). Amounts are read when the effect resolves (v2 section 53): stats are the owner's
// current ones, percentages use the target's Integrity at that moment, every tick of damage over time reads again.
import type { DamageType } from "../../content/data.ts";
import type { Entity } from "../../types.ts";
import { dealDamage, evalAmount, isMarchingWrecker, isObjectiveBoss, liveUnit, ticksOf } from "../api.ts";
import { amountHasValue } from "../scaling.ts";
import { addStatus } from "../status.ts";
import type { Amount, BlockSpec, CNode, FxCtx, ParamSpec, PriceEnv, Pricer } from "../types.ts";
import { appliedSeconds, arrives, seconds } from "./common.ts";

const TYPE: ParamSpec = {
  kind: "enum",
  values: ["tech", "kinetic", "override"],
  def: "tech",
  doc: "Damage type: Tech meets Firewall, Kinetic meets Plating, Override ignores both (dmg.true in the survey).",
};
const PCT_OF: ParamSpec = {
  kind: "enum",
  values: ["none", "max", "current", "missing"],
  def: "none",
  doc: "Adds a share of the target's maximum, current or missing Integrity (dmg.pct_hp in the survey).",
};

function pctPart(n: CNode, c: FxCtx, t: Entity): number {
  const of = n.p.pctOf as string;
  if (of === "none") return 0;
  const base = of === "max" ? t.maxHp : of === "current" ? t.hp : t.maxHp - t.hp;
  const part = (n.p.pct as number) * Math.max(0, base) * c.mul;
  // Against anything but Operatives the percentage part is capped, so that it does not delete structures and camps.
  return t.kind === "operative" ? part : Math.min(part, n.p.pctCap as number);
}

function pctValue(pr: Pricer, n: CNode): number {
  const of = n.p.pctOf as string;
  if (of === "none") return 0;
  const share = of === "max" ? 1 : of === "current" ? pr.k("pctRefCurrent") : pr.k("pctRefMissing");
  return (n.p.pct as number) * pr.k("refTargetIntegrity") * share * pr.mul;
}

export const dmgDirect: BlockSpec = {
  id: "dmg.direct",
  axis: "dmg",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  countsAsHit: true,
  pve: true,
  summary: "Damage from a flat value and scaling parts (Weapon Power, Compute, own Integrity, stacks, distance travelled), plus an optional share of the target's Integrity.",
  note: "Covers dmg.pct_hp, dmg.true (type override) and dmg.distance of the survey as parameters. Program damage against structures is halved (balance: programs.structureDamageFactor).",
  params: {
    amount: { kind: "amount", max: 5000, def: 0, doc: "Flat damage, or an object with flat, weaponPower, compute, maxIntegrity, plating, firewall, perStack, perMetre." },
    type: TYPE,
    pctOf: PCT_OF,
    pct: { kind: "number", min: 0, max: 0.5, def: 0, unit: "share", doc: "Share of the target's Integrity added as damage." },
    pctCap: { kind: "number", min: 0, max: 5000, def: 300, unit: "damage", doc: "Cap of the percentage part against anything but Operatives." },
  },
  slots: {},
  check(n, _nodes, err) {
    const a = n.p.amount as Amount;
    const hasPct = n.p.pctOf !== "none" && ((n.p.pct as number) > 0 || n.scales?.pct !== undefined);
    if (!amountHasValue(a) && !hasPct) err("deals no damage: give it an amount or a percentage");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const amount = evalAmount(rt, x, c, n.p.amount as Amount, 5000) + pctPart(n, c, t);
    dealDamage(rt, x, n, t, amount, n.p.type as DamageType, true);
  },
  value(pr, n) {
    return (pr.amount(n.p.amount as Amount, n) + pctValue(pr, n)) * arrives(pr, n.p.type as string);
  },
};

export const dmgDot: BlockSpec = {
  id: "dmg.dot",
  axis: "dmg",
  tier: 1,
  category: "effect",
  status: "done",
  hostile: true,
  pve: true,
  summary: "Damage over time: an amount per second for a duration, dealt in pulses.",
  note: "Every pulse reads the owner's stats and the target's Integrity anew. Applying it again to the same unit refreshes the duration; it does not stack with itself. Pulses are not hits: they do not recharge and do not trigger on-hit Daemons.",
  params: {
    amount: { kind: "amount", max: 1000, def: 0, doc: "Damage per second (same parts as dmg.direct)." },
    seconds: seconds(0.5, 20, "Duration."),
    interval: seconds(0.25, 2, "Time between two pulses.", 0.5),
    type: TYPE,
    pctOf: PCT_OF,
    pct: { kind: "number", min: 0, max: 0.2, def: 0, unit: "share per second", doc: "Share of the target's Integrity per second." },
    pctCap: { kind: "number", min: 0, max: 1000, def: 60, unit: "damage per second", doc: "Cap of the percentage part against anything but Operatives." },
  },
  slots: {},
  check(n, _nodes, err) {
    const a = n.p.amount as Amount;
    const hasPct = n.p.pctOf !== "none" && ((n.p.pct as number) > 0 || n.scales?.pct !== undefined);
    if (!amountHasValue(a) && !hasPct) err("deals no damage: give it an amount or a percentage");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    addStatus(rt, x, n, t, "dot", { value: 0, ticks: ticksOf(rt, n.p.seconds as number), interval: ticksOf(rt, n.p.interval as number), c });
  },
  pulse(rt, n, s, t) {
    // The context of the hit that applied it: distance, stacks and falloff stay as delivered.
    const c: FxCtx = { targetId: t.id, x: t.x, y: t.y, sx: t.x, sy: t.y, ax: t.x, ay: t.y, dx: 1, dy: 0, aimId: 0, dist: s.dist, stacks: s.stacks, mul: s.mul, self: false, hold: false };
    const perSecond = evalAmount(rt, s.exec, c, n.p.amount as Amount, 2000) + pctPart(n, c, t);
    dealDamage(rt, s.exec, n, t, (perSecond * s.interval) / rt.ctx.rules.tickRate, n.p.type as DamageType, false);
  },
  value(pr: Pricer, n: CNode, env: PriceEnv) {
    const perSecond = pr.amount(n.p.amount as Amount, n) + pctValue(pr, n);
    const cadence = 1 + 0.08 / (0.25 + (n.p.interval as number));
    return perSecond * appliedSeconds(pr, n.p.seconds as number, env) * arrives(pr, n.p.type as string) * pr.k("dotFactor") * cadence;
  },
};

export const dmgExecute: BlockSpec = {
  id: "dmg.execute",
  axis: "dmg",
  tier: 2,
  category: "effect",
  status: "done",
  hostile: true,
  countsAsHit: true,
  summary: "Kills an Operative, Drone or neutral whose Integrity is at or below a share of its maximum.",
  note: "Dealt as Override damage equal to the unit's Integrity plus its shields. Does nothing above the threshold and nothing to structures.",
  params: {
    threshold: { kind: "number", min: 0.02, max: 0.5, unit: "share", doc: "Share of maximum Integrity at or below which the unit dies." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || t.kind === "structure" || isObjectiveBoss(t) || isMarchingWrecker(t) || t.hp > (n.p.threshold as number) * t.maxHp) return;
    // Structure damage is halved elsewhere; structures and Wrecker bosses are excluded here, so the amount arrives as written.
    dealDamage(rt, x, n, t, t.hp + t.shield + 1, "override", true);
  },
  value(pr, n) {
    return (n.p.threshold as number) * pr.k("refTargetIntegrity") * pr.k("executeFactor");
  },
};
