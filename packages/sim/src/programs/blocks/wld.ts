// World objects (wld.*): zones, auras and traps. They are entities, so they pass through the vision filter like
// everything else. A live zone reserves the price of the Program that made it (systems/transaction.ts).
import { liveUnit, ownerOf, ticksOf } from "../api.ts";
import { claimSingleSpawn, enforceZoneCap, spawnZone, zonesOfNode } from "../objects.ts";
import type { BlockSpec, CNode, FxCtx, PriceEnv, Rt } from "../types.ts";
import { FOREVER, childCtx } from "../types.ts";
import { AFFECTS, SIDE, affectsFactor, aimPoint, areaDrones, areaTargets, metres, reach, scale, seconds, touchesStructures, touchesWaves, unitSlot } from "./common.ts";

/** Where a world object is put: on the unit hit, else at the place of the event. */
function placeOf(rt: Rt, c: FxCtx): FxCtx {
  const k = childCtx(c);
  const t = liveUnit(rt, c.targetId);
  if (t) {
    k.x = t.x;
    k.y = t.y;
  }
  k.targetId = 0;
  return k;
}

export const wldZone: BlockSpec = {
  id: "wld.zone",
  axis: "wld",
  tier: 1,
  category: "action",
  status: "done",
  sustainable: true,
  summary: "Persistent area that applies its effects to the units inside on every pulse. With `follow` it is an aura on the owner.",
  note: "Placed on the unit hit, else at the place of the event (the owner at cast level; use del.circle with `atPoint` for a zone at a target point). The first pulse comes at once. An aura ends when its owner dies. In the always-on part of a passive or a toggle it has no end.",
  params: {
    radius: metres(0.5, 12, "Radius of the area."),
    seconds: seconds(0.5, 60, "Lifetime.", 3),
    interval: seconds(0.25, 5, "Time between two pulses.", 0.5),
    follow: { kind: "bool", def: false, doc: "The area stays centred on the owner (an aura)." },
    side: SIDE,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each unit inside on every pulse", true) },
  multiplicity(n) {
    // Pulses over its lifetime, each on up to 8 units (a bound for the expansion check, not a rule).
    return Math.ceil((n.p.seconds as number) / (n.p.interval as number)) * 8;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const follow = n.p.follow as boolean;
    if (follow && !o.alive) return;
    if (!claimSingleSpawn(rt, x, n, c)) return;
    if (!c.hold) enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 3);
    const k = placeOf(rt, c);
    if (follow) {
      k.x = o.x;
      k.y = o.y;
    }
    k.hold = false;
    const extra = follow && o.kind === "operative" ? Math.max(0, o.radius - rt.ctx.rules.operative.radius) : 0;
    spawnZone(rt, x, n, k, {
      mode: "zone",
      radius: (n.p.radius as number) + extra,
      ticks: c.hold ? FOREVER : ticksOf(rt, n.p.seconds as number),
      first: 0,
      interval: ticksOf(rt, n.p.interval as number),
      followId: follow ? o.id : 0,
      revealRange: 0,
    });
  },
  price(pr, n, env) {
    const extra = n.p.follow ? Math.max(0, pr.stats.radius - pr.rules.operative.radius) : 0;
    const radius = (n.p.radius as number) + extra;
    const interval = n.p.interval as number;
    const secs = n.p.seconds as number;
    const units = areaTargets(pr, 3.14159265 * radius * radius) * affectsFactor(pr, n);
    let pulses: number;
    // Pulses a unit would take if it could not leave. Only a zone on the ground that enemies walk out of has
    // more of these than it is priced for.
    let fullPulses = 0;
    if (pr.sustained) {
      // Always on: pulses per minute while units of value are inside.
      pulses = (60 / interval) * pr.k("auraUptime");
    } else if (n.p.follow) {
      // The owner carries the area to its targets.
      pulses = (secs * pr.k("auraEngagement")) / interval;
    } else if (n.p.side === "ally") {
      // Allies stand in a helpful area on purpose.
      pulses = (secs * pr.k("allyZoneStay")) / interval;
    } else {
      // A unit inside walks out as soon as it can; the rest of the lifetime denies the area. What walking out
      // takes away is handed to the control synergy like the dodged part of a skillshot: control anywhere in the
      // build, the zone's own included, keeps units inside and wins it back (price.ts).
      const exposed = Math.min(secs, pr.reaction + (radius + pr.k("refTargetRadius")) / pr.k("refTargetSpeed"));
      pulses = (exposed + pr.k("zoneDenial") * (secs - exposed)) / interval;
      fullPulses = secs / interval;
    }
    pulses = Math.max(1, pulses);
    fullPulses = Math.max(pulses, fullPulses);
    // Drones do not walk out: on a wave a zone pulses for its whole lifetime (an aura for the time it is carried).
    const area = 3.14159265 * radius * radius;
    const wavePulses = pr.sustained ? pulses : n.p.follow ? pulses : secs / interval;
    const baseW = env.w > 0 ? env.w : env.fire;
    const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
    const baseN = env.n > 0 ? env.n : env.fire;
    // A persistent ground zone lingers after spawning (and outer deliveries touching Drones spawn it reliably),
    // so wrapping wld.zone inside a delayed del.circle cannot stack a full dodge discount on top of zoneDenial.
    const persistentFloor = !pr.sustained && !n.p.follow ? 0.72 : 0;
    const effW = Math.max(baseW, baseWFull * persistentFloor);
    const inside: PriceEnv = {
      w: effW * units * pulses,
      wFull: baseWFull * units * fullPulses,
      rel: env.rel,
      gate: fullPulses > pulses && env.gate < 0 ? n.idx : env.gate,
      self: false,
      every: interval,
      cast: env.cast,
      n: baseN * units * pulses,
      units: env.units * Math.max(1, units),
      pve: touchesWaves(n) ? env.pve * areaDrones(pr, area) * wavePulses : 0,
      // A structure stays inside for every pulse.
      siege: touchesStructures(n) ? env.siege * (pr.sustained ? 60 / interval : secs / interval) : 0,
      fire: env.fire * pulses,
      condScale: env.condScale,
      condKeys: env.condKeys,
      maxRange: n.p.follow ? Math.min(env.maxRange, radius) : env.maxRange,
    };
    // What the zone puts on the units inside has its own duration: nothing below this point is held without end.
    const holding = pr.holding;
    pr.holding = false;
    const v = pr.slot(n, "effects", inside);
    pr.holding = holding;
    // The ground itself. A zone on the ground that threatens Operatives takes the place it lies on for as long
    // as it lasts: whoever stood there leaves, or takes every pulse. That is worth the same whether the pulses
    // are large or small, as long as staying costs enough to make leaving the right answer (`zoneThreat` points
    // for the whole stay); it grows with the lifetime and, up to a point, with the radius.
    if (!pr.sustained && !n.p.follow && n.p.side !== "ally" && affectsFactor(pr, n) > 0) {
      // What one Operative would take if it stayed for every pulse: the hostile effects of one pulse, as valued
      // on one unit. Read from the effects themselves, so that neither the Drones in the zone nor the size of
      // the teams change it; include hard/root CC threat so rooting ground zones pay full ground denial.
      let pulse = 0;
      for (const k of n.kids.effects ?? []) {
        const child = pr.node(k);
        if (!child.spec.hostile) continue;
        const val = child.spec.value ? child.spec.value(pr, child, inside) : 0;
        const holdThreat = child.spec.hold ? child.spec.hold(pr, child, inside) * pr.k("stunPerSecond") * 2.5 : 0;
        pulse += Math.max(val, holdThreat);
      }
      const stay = pulse * fullPulses;
      const threat = Math.min(1, stay / pr.k("zoneThreat"));
      const groundW = Math.max(env.w, env.wFull * persistentFloor);
      const ground = pr.k("zoneGroundPerSecond") * secs * Math.min(1.5, radius / 2) * threat * groundW;
      pr.note(n, "ground denied to Operatives", ground);
      return v + ground;
    }
    return v;
  },
};

export const wldTrap: BlockSpec = {
  id: "wld.trap",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Object on the ground that goes off on the first enemy unit touching it, after an arming time.",
  note: "At cast level it is placed at the aim point within `range`. With `revealRange` above 0 enemies see it only from that close (and only where they have vision). Each Program keeps at most `maxActive` traps; a new one replaces the oldest. When `integrity` is above 0, enemies can destroy the trap with basic attacks.",
  params: {
    range: metres(0, 20, "Placement range at cast level.", 5),
    radius: metres(0.5, 5, "Trigger radius."),
    arm: seconds(0.2, 5, "Time until it can go off.", 1),
    seconds: seconds(5, 300, "Lifetime.", 60),
    revealRange: metres(0, 14, "0 = visible like any object; above 0 enemies see it only from this close.", 0),
    maxActive: { kind: "number", min: 1, max: 10, integer: true, def: 3, unit: "", doc: "Traps of this block that may exist at once." },
    integrity: { kind: "number", min: 0, max: 1000, def: 0, unit: "Integrity", doc: "0 = indestructible; above 0 enemies can attack and destroy the trap." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Goes off on enemies." },
    affects: AFFECTS,
  },
  slots: { onTrigger: unitSlot("what happens to the unit that set it off", true) },
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    const k = placeAt(rt, n, c);
    const live = zonesOfNode(rt, x.seat, x.prog.id, n.idx);
    for (let i = 0; i + (n.p.maxActive as number) <= live.length; i++) live[i].removed = true;
    spawnZone(rt, x, n, k, {
      mode: "trap",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: ticksOf(rt, n.p.arm as number),
      interval: 0,
      followId: 0,
      revealRange: n.p.revealRange as number,
      hp: n.p.integrity as number,
    });
  },
  price(pr, n, env) {
    // The enemy has to walk into it. Seen (0), it is avoided; smaller positive revealRange is harder to spot and costs strictly more.
    const rr = n.p.revealRange as number;
    const hidden = rr > 0 ? pr.k("trapHidden") * (14 / (14 + rr * 2)) : 0;
    const hp = n.p.integrity as number;
    const durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
    const rangeMul = n.atCast ? 0.65 + 0.35 * reach(pr, n.p.range as number) : 1;
    const radMul = 0.72 + 0.28 * ((n.p.radius as number) / 1.5);
    const armMul = 1 / (1 + 0.18 * (n.p.arm as number));
    const secs = n.p.seconds as number;
    const durMul = 0.72 + 0.28 * (secs / (secs + 30));
    const countMul = 1 + 0.16 * ((n.p.maxActive as number) - 1);
    const f = (pr.k("trapFactor") + hidden) * affectsFactor(pr, n) * durable * rangeMul * radMul * armMul * durMul * countMul;
    const baseEnv = env.w > 0 ? env : { ...env, w: env.fire, wFull: env.wFull > 0 ? env.wFull : env.fire, n: env.n > 0 ? env.n : env.fire };
    const presence = 18 * f * baseEnv.w;
    return presence + pr.slot(n, "onTrigger", scale(baseEnv, f));
  },
};

function placeAt(rt: Rt, n: CNode, c: FxCtx): FxCtx {
  if (!n.atCast) return placeOf(rt, c);
  const k = childCtx(c);
  const [px, py] = aimPoint(n, c, n.p.range as number);
  k.x = px;
  k.y = py;
  k.targetId = 0;
  return k;
}
