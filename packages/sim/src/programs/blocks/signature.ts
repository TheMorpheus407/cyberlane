// Wave 8 Expensive Signature blocks: def.revive, def.rewind, cc.time_stop, cc.banish, frm.stance, st.steal, cd.reset.
import { boundedDiscount } from "../../pricing/stats.ts";
import { emitHeal } from "../../systems/events.ts";
import { CC_GROUND, CC_HARD, PROT_STASIS } from "../../types.ts";
import { controllable, isMarchingWrecker, isObjectiveBoss, liveUnit, ownerOf, run, ticksOf } from "../api.ts";
import { addFill } from "../charges.ts";
import { landingPoint, relocate } from "../move.ts";
import { claimSingleSpawn, enforceZoneCap, spawnZone } from "../objects.ts";
import { addStatus, ccTicks, cleanseStatuses, disabled, hardControlTicks, isCcImmune } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { childCtx } from "../types.ts";
import { aimPoint, appliedSeconds, areaEase, areaTargets, armourFactor, buffUptime, holdTicks, metres, placeSlot, reach, scale, seconds } from "./common.ts";

const CORE_STATS = ["weaponPower", "plating", "firewall"];

export const defRevive: BlockSpec = {
  id: "def.revive",
  axis: "def",
  tier: 3,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Places a revive buffer on an Operative for `seconds`; lethal damage prevents death, enters stasis for `delay`, and restores `hpPct` Integrity.",
  note: "Per spec v3 section 7: prevents the death event completely (no kill/assist bounty, no death count, no trg.on_death). Counterplay: wait out the revive window before lethal, or surround the reviving Operative during the stasis delay.",
  params: {
    seconds: seconds(2, 10, "Window during which lethal damage triggers revival.", 4),
    delay: seconds(1.5, 3.5, "Stasis duration while reviving.", 2),
    hpPct: { kind: "number", min: 0.3, max: 0.7, def: 0.5, unit: "share", doc: "Share of maximum Integrity restored on revival." },
  },
  slots: {},
  checkProgram(_n, nodes, err) {
    if (nodes[0].block === "act.passive" && (nodes[0].kids.charges?.length ?? 0) === 0) {
      err("def.revive on an act.passive requires act.charges (an internal cooldown)");
    }
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || t.kind !== "operative") return;
    addStatus(rt, x, n, t, "revive", { value: n.p.hpPct as number, ticks: ticksOf(rt, n.p.seconds as number), ax: n.p.delay as number });
  },
  pulse(rt, _n, s, t) {
    if (!t.alive || s.kind !== "reviving") return;
    const targetHp = Math.min(t.maxHp, Math.max(t.hp, t.maxHp * s.value));
    const gained = targetHp - t.hp;
    t.hp = targetHp;
    if (gained > 0) emitHeal(rt.world, t, gained, ownerOf(rt, s.exec));
  },
  value(pr, n, env) {
    const secs = n.p.seconds as number;
    const hpPct = n.p.hpPct as number;
    const delay = n.p.delay as number;
    pr.addUptime("revive", 1, env);
    const ehp = pr.stats.integrity * armourFactor(pr);
    const delayFactor = 1.15 - 0.1 * delay;
    const teamScale = 1 + 0.15 * Math.max(0, pr.foes - 1);
    return (pr.k("reviveBase") + pr.k("reviveHpShare") * hpPct * ehp + pr.k("reviveWindowPerSecond") * secs) * Math.max(0.75, delayFactor) * teamScale;
  },
};

export const defRewind: BlockSpec = {
  id: "def.rewind",
  axis: "def",
  tier: 3,
  category: "action",
  status: "done",
  summary: "Rewinds the caster back `seconds` in time, restoring past position and Integrity, cleansing debuffs and dropping homing shots.",
  note: "Counterplay: silence, stun, suppress or ground the Operative before casting; camp their previous path; cannot cast while disabled or in stasis.",
  params: {
    seconds: seconds(1, 5, "Seconds back to rewind position and Integrity.", 3),
    keepHigherHp: { kind: "bool", def: true, doc: "If true, keeps max(current Integrity, past Integrity); if false, restores exact past Integrity." },
  },
  slots: {},
  resolve(rt, n, _c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o) || (o.cc & (CC_HARD | CC_GROUND)) !== 0 || (o.prot & PROT_STASIS) !== 0) return;
    const targetTick = rt.world.tick - ticksOf(rt, n.p.seconds as number);
    let rx = o.x;
    let ry = o.y;
    let rhp = o.hp;
    const h = o.history;
    if (h.length >= 4) {
      let bestIdx = 0;
      let bestDiff = Math.abs(h[0] - targetTick);
      for (let i = 4; i < h.length; i += 4) {
        const diff = Math.abs(h[i] - targetTick);
        if (diff <= bestDiff) {
          bestDiff = diff;
          bestIdx = i;
        }
      }
      rx = h[bestIdx + 1];
      ry = h[bestIdx + 2];
      rhp = h[bestIdx + 3];
    }
    const [lx, ly] = landingPoint(rt, o, rx, ry);
    relocate(rt, o, lx, ly, true);
    const before = o.hp;
    const nextHp = Math.min(o.maxHp, n.p.keepHigherHp === true ? Math.max(o.hp, rhp) : rhp);
    o.hp = Math.max(1, nextHp);
    if (o.hp > before) emitHeal(rt.world, o, o.hp - before, o);
    cleanseStatuses(rt, o, "all");
    // Drop enemy homing projectiles currently tracking the rewound Operative.
    for (const p of rt.world.entities) {
      if (p.kind === "projectile" && !p.removed && p.targetId === o.id && p.team !== o.team) p.removed = true;
    }
  },
  value(pr, n) {
    const secs = n.p.seconds as number;
    const ehp = pr.stats.integrity * armourFactor(pr);
    const keepMul = n.p.keepHigherHp === true ? 1.15 : 0.9;
    return (pr.k("rewindBase") + pr.k("rewindPerSecond") * secs + pr.k("rewindEhpShare") * ehp) * keepMul;
  },
};

export const ccTimeStop: BlockSpec = {
  id: "cc.time_stop",
  axis: "cc",
  tier: 3,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Opens a time-stop dome that freezes every other unit inside (enemies stunned, allies in stasis if `alliesFrozen`) while the caster acts freely.",
  note: "Counterplay: stay spread outside `radius`, dash/blink out during cast wind-up, or fire ranged attacks from outside the dome onto the caster.",
  params: {
    range: metres(0, 14, "Cast range to the centre of the dome.", 8),
    radius: metres(2.5, 6, "Radius of the time-stop dome.", 3.5),
    seconds: seconds(1.5, 4.5, "Duration of the dome.", 2.5),
    alliesFrozen: { kind: "bool", def: true, doc: "If true, allies inside are also frozen in protective stasis (lowers price)." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 0);
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const k = childCtx(c);
    k.x = px;
    k.y = py;
    spawnZone(rt, x, n, k, {
      mode: "time_stop",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: 0,
      interval: 3,
      followId: 0,
      revealRange: 0,
      bothTeams: n.p.alliesFrozen === true,
    });
  },
  value(pr, n) {
    const radius = n.p.radius as number;
    const secs = n.p.seconds as number;
    const area = 3.14159265 * radius * radius;
    const targets = areaTargets(pr, area) * areaEase(pr, area);
    const allyDrawback = n.p.alliesFrozen === true ? 0.85 : 1.15;
    return pr.k("timeStopPerSecond") * secs * targets * reach(pr, Math.max(4, n.p.range as number)) * allyDrawback;
  },
  lock(pr, n) {
    return Math.min(1, (n.p.seconds as number) / pr.k("lockSeconds"));
  },
  hold(pr, n) {
    const radius = n.p.radius as number;
    const area = 3.14159265 * radius * radius;
    return (n.p.seconds as number) * areaTargets(pr, area) * (n.p.alliesFrozen === true ? 0.85 : 1);
  },
};

export const ccBanish: BlockSpec = {
  id: "cc.banish",
  axis: "cc",
  tier: 3,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Removes an enemy unit from play in hostile stasis for `seconds` (untargetable, invulnerable, unable to act), optionally running `onEnd` upon return.",
  note: "Counterplay: banished target is invulnerable during the duration; spell shield and CC immunity block it; control resilience and control fatigue shorten it.",
  params: {
    seconds: seconds(1, 4, "Duration of banishment.", 2),
  },
  slots: {
    onEnd: placeSlot("optional effect at the target's position when banishment ends"),
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t) || isObjectiveBoss(t) || isMarchingWrecker(t) || isCcImmune(t)) return;
    const lasts = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
    addStatus(rt, x, n, t, "stasis", { value: 1, ticks: lasts, interval: lasts, c });
  },
  pulse(rt, n, s, t) {
    const k = childCtx({ targetId: t.id, x: t.x, y: t.y, sx: t.x, sy: t.y, ax: t.x, ay: t.y, dx: 1, dy: 0, aimId: 0, dist: s.dist, stacks: s.stacks, mul: s.mul, self: false, hold: false });
    run(rt, s.exec, n, "onEnd", k);
  },
  price(pr, n, env) {
    const secs = n.p.seconds as number;
    pr.addControl(n, env, 0.65 * secs, 0.8);
    const base = pr.k("banishPerSecond") * secs * env.w;
    const end = pr.slot(n, "onEnd", scale(env, 0.9));
    return base + end;
  },
};

export const frmStance: BlockSpec = {
  id: "frm.stance",
  axis: "frm",
  tier: 3,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Switches into an asymmetric combat stance: raises `gainStat` by `gainAmount` while trading away `tradeAmount` of `tradeStat`.",
  note: "Counterplay: exploit the lowered `tradeStat` (e.g. burst an Assault stance that traded Plating, or out-trade a Bulwark stance that gave up Weapon Power).",
  params: {
    gainStat: { kind: "enum", values: CORE_STATS, def: "weaponPower", doc: "Stat increased while in this stance." },
    gainAmount: { kind: "number", min: 5, max: 120, def: 30, unit: "points", doc: "Points added to gainStat." },
    tradeStat: { kind: "enum", values: CORE_STATS, def: "plating", doc: "Stat reduced as the stance trade-off." },
    tradeAmount: { kind: "number", min: 5, max: 120, def: 20, unit: "points", doc: "Points traded away from tradeStat." },
    seconds: seconds(2, 30, "Duration outside an always-on passive or toggle.", 6),
  },
  slots: {},
  check(n, _nodes, err) {
    if (n.p.gainStat === n.p.tradeStat) err("frm.stance gainStat and tradeStat must be different stats");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    const ticks = holdTicks(rt, c, n.p.seconds as number);
    // Single active stance per caster at a time: activating a new stance replaces any earlier stance.
    addStatus(rt, x, n, t, "buff", { value: n.p.gainAmount as number, stat: n.p.gainStat as string, ticks, key: `${x.seat}:stance:g` });
    addStatus(rt, x, n, t, "debuff", { value: n.p.tradeAmount as number, stat: n.p.tradeStat as string, ticks, key: `${x.seat}:stance:t` });
  },
  value(pr, n, env) {
    const gainStat = n.p.gainStat as string;
    const gainAmount = n.p.gainAmount as number;
    const tradeStat = n.p.tradeStat as string;
    const tradeAmount = n.p.tradeAmount as number;
    if (pr.holding) {
      pr.standing(gainStat, gainAmount);
      pr.standing(tradeStat, -tradeAmount);
      return pr.k("stanceSwitchFee") / (1 + 0.015 * tradeAmount);
    }
    const up = buffUptime(pr, n.p.seconds as number, env);
    pr.timedBuff(gainStat, gainAmount, up);
    const baseVal =
      tradeStat === "weaponPower"
        ? pr.baseStats.weaponPower
        : tradeStat === "compute"
          ? pr.baseStats.compute
          : tradeStat === "plating"
            ? pr.baseStats.plating
            : pr.baseStats.firewall;
    const effTrade = tradeAmount <= baseVal ? tradeAmount : baseVal + 0.04 * (tradeAmount - baseVal);
    const gainVal = pr.timedStatValue(gainStat, gainAmount, up);
    // Evaluate trade-off loss at regulation baseline (capped at 16% of gainVal) so buying Integrity never
    // subsidises a Plating/Firewall stance trade-off, while higher tradeAmount still discounts smoothly.
    const regLoss =
      effTrade > 0
        ? tradeStat === "weaponPower"
          ? effTrade * 60 * pr.k("attackOnOperatives") * (pr.rules.mitigationBase / (pr.rules.mitigationBase + pr.k("refTargetPlating")))
          : tradeStat === "plating"
            ? pr.rules.operative.maxHp * ((pr.k("kineticShare") * effTrade) / pr.rules.mitigationBase) * pr.k("ehpUsesPerMinute")
            : tradeStat === "firewall"
              ? pr.rules.operative.maxHp * (((1 - pr.k("kineticShare")) * effTrade) / pr.rules.mitigationBase) * pr.k("ehpUsesPerMinute")
              : 0
        : 0;
    const net = gainVal - boundedDiscount(0.28 * regLoss, 0.16 * gainVal);
    const perUse = pr.sustained ? 1 : Math.max(1e-9, pr.g);
    const effW = Math.max(1e-9, env.w > 0 ? env.w : env.fire);
    const minFee = pr.k("stanceSwitchFee") / (1 + 0.015 * tradeAmount);
    return Math.max(minFee, (net * up * Math.max(1, effW) * env.units) / (perUse * effW));
  },
};

export const stSteal: BlockSpec = {
  id: "st.steal",
  axis: "st",
  tier: 3,
  category: "effect",
  status: "done",
  hostile: true,
  summary: "Drains a share plus flat points of a stat from the target and grants the same bonus to the caster for `seconds`.",
  note: "Counterplay: spell shield blocks the steal; def.cleanse (scope `all`) removes the debuff on the target; disengage until the duration expires.",
  params: {
    stat: { kind: "enum", values: CORE_STATS, def: "weaponPower", doc: "Stat drained from the target and given to the caster." },
    pct: { kind: "number", min: 0.05, max: 0.3, def: 0.15, unit: "share", doc: "Share of the target's stat drained." },
    flat: { kind: "number", min: 0, max: 60, def: 10, unit: "points", doc: "Flat stat points drained." },
    seconds: seconds(2, 12, "Duration of the stat transfer.", 5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    const o = ownerOf(rt, x);
    // Operatives only: cannot drain stats from Drones, camp monsters, Wrecker, or structures.
    if (!t || t.kind !== "operative" || !o.alive) return;
    const stat = n.p.stat as string;
    const targetVal = stat === "weaponPower" ? t.atkDamage : stat === "plating" ? t.plating : t.firewall;
    const amt = Math.min(200, (n.p.flat as number) + Math.max(0, targetVal) * (n.p.pct as number));
    if (amt <= 0) return;
    const ticks = ticksOf(rt, n.p.seconds as number);
    addStatus(rt, x, n, t, "debuff", { value: amt, stat, ticks, key: `${x.seat}:steal:d:${x.prog.id}` });
    addStatus(rt, x, n, o, "buff", { value: amt, stat, ticks, key: `${x.seat}:steal:b:${x.prog.id}` });
  },
  value(pr, n, env) {
    const stat = n.p.stat as string;
    const refStat = stat === "weaponPower" ? 80 : 40;
    const amt = (n.p.flat as number) + refStat * (n.p.pct as number);
    const secs = appliedSeconds(pr, n.p.seconds as number, env);
    const up = buffUptime(pr, n.p.seconds as number, env);
    pr.timedBuff(stat, amt, up);
    const debuff = pr.k(`debuff.${stat}`) * amt * secs;
    const buff = pr.timedStatValue(stat, amt, up, "fight") * Math.min(1, secs / (60 * pr.k("fightShare"))) * pr.k("buffShare");
    return debuff + buff;
  },
};

export const cdReset: BlockSpec = {
  id: "cd.reset",
  axis: "cd",
  tier: 3,
  category: "action",
  status: "done",
  summary: "Immediately restores `charges` full charges on every other equipped Program (excluding other cd.reset Programs).",
  note: "Counterplay: very high Credit price and long recharge; cannot reset itself or another cd.reset Program (no infinite loops); resource costs still apply to refreshed casts.",
  params: {
    charges: { kind: "number", min: 1, max: 3, integer: true, def: 1, unit: "charges", doc: "Charges restored to every other Program (up to each Program's max)." },
  },
  slots: {},
  resolve(rt, n, _c, x) {
    const player = rt.world.players[x.seat];
    const gain = n.p.charges as number;
    for (const ps of player.programs) {
      if (ps.prog.id === x.prog.id || ps.prog.maxCharges === 0) continue;
      if (ps.prog.nodes.some((nd) => nd.block === "cd.reset")) continue;
      addFill(ps, gain);
    }
  },
  price(pr, n, env) {
    const gain = n.p.charges as number;
    const w = env.w > 0 ? env.w : env.fire;
    pr.boost(n, "reset", 0, gain, env.n > 0 ? env.n : env.fire, n.hasUnit);
    const base = pr.k("cdResetBase") * gain * w;
    pr.note(n, "cooldown reset", base);
    return base;
  },
};
