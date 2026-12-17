// Parameter specs, runtime factories, and price helpers shared by several blocks.
import type { BlockSpec, CNode, FxCtx, ParamSpec, PriceEnv, Pricer, Rt, SlotSpec } from "../types.ts";
import { FOREVER } from "../types.ts";
import { controllable, liveUnit, ticksOf } from "../api.ts";
import { addStatus, ccTicks, hardControlTicks } from "../status.ts";

/** Unit classes a delivery can be told to affect. */
const UNIT_CLASSES = ["operative", "drone", "neutral", "structure"];
/** Target classes a recharge source can count (spec v3 section 7). */
export const RECHARGE_CLASSES = ["enemyOperative", "enemyDrone", "ownDrone", "neutral", "summon"];

export const ENEMY_ONLY: ParamSpec = { kind: "enum", values: ["enemy"], def: "enemy", doc: "Targeted at enemies." };
export const ALLY_ONLY: ParamSpec = { kind: "enum", values: ["ally"], def: "ally", doc: "Targeted at allies." };

export const SIDE: ParamSpec = {
  kind: "enum",
  values: ["enemy", "ally", "any"],
  def: "enemy",
  doc: "Which side the delivery touches. There is no friendly fire: hostile effects skip allies, helpful ones skip enemies.",
};

export const AFFECTS: ParamSpec = {
  kind: "set",
  values: UNIT_CLASSES,
  def: ["operative", "drone", "neutral"],
  doc: "Unit classes the delivery touches. Structures take reduced Program damage and no control.",
};

export function seconds(min: number, max: number, doc: string, def?: number): ParamSpec {
  return def === undefined ? { kind: "number", min, max, unit: "s", doc } : { kind: "number", min, max, def, unit: "s", doc };
}

export function metres(min: number, max: number, doc: string, def?: number): ParamSpec {
  return def === undefined ? { kind: "number", min, max, unit: "m", doc } : { kind: "number", min, max, def, unit: "m", doc };
}

/** Slot for what happens to each unit a delivery hits. */
export function unitSlot(doc: string, required = false): SlotSpec {
  return { accepts: ["effect", "action", "delivery", "condition"], many: true, required, target: "unit", doc };
}

/** Slot for things that happen at a place, without a unit. */
export function placeSlot(doc: string): SlotSpec {
  return { accepts: ["action", "delivery", "effect", "condition"], many: true, target: "none", doc };
}

/** Duration of a status in ticks: its seconds, or without end when an always-on passive or a toggle holds it. */
export function holdTicks(rt: Rt, c: FxCtx, secs: number): number {
  return c.hold ? FOREVER : ticksOf(rt, secs);
}

// ---- pricing ----------------------------------------------------------------------------------------------------

/** Value of being able to reach a unit at `range` metres, relative to the reference range. */
export function reach(pr: Pricer, range: number): number {
  const b = pr.k("reachBase");
  return (b + range) / (b + pr.k("refRange"));
}

/** Weight of a delivery of which the share `safe` cannot be dodged: the rest counts as pressure only. */
export function dodgeWeight(pr: Pricer, safe: number): number {
  const s = Math.max(0, Math.min(1, safe));
  return s + pr.k("pressure") * (1 - s);
}

/**
 * Share of an instant area that lands under perfect dodging. The target stands `exit` metres from the nearest
 * edge and learns of the hit `warning` seconds before it: it needs exit / speed plus its reaction time.
 */
export function areaSafe(pr: Pricer, exit: number, warning: number): number {
  if (warning <= 0) return 1;
  const needed = (exit + pr.k("refTargetRadius")) / pr.k("refTargetSpeed") + pr.reaction;
  return Math.min(1, needed / warning);
}

/**
 * Expected number of units of value inside an area of `area` square metres, the intended one included. Never
 * more than the mode has enemy Operatives: an area in a duel is priced for one.
 */
export function areaTargets(pr: Pricer, area: number): number {
  return 1 + extraTargets(pr, area * pr.k("unitDensity"));
}

/** Further units of value beyond the first that a delivery is priced for: capped by the coefficient and by the mode. */
export function extraTargets(pr: Pricer, wanted: number): number {
  return Math.max(0, Math.min(pr.k("maxExtraTargets"), pr.foes - 1, wanted));
}

/**
 * Target-class factor (invariant: Target classes).
 * An effect's price never falls when target classes are changed or narrowed (`affects` never grants a discount);
 * touching waves or structures adds non-negative `pve` and `siege` value on top.
 */
export function affectsFactor(_pr: Pricer, _n: CNode): number {
  return 1;
}

/**
 * How much more a point of Integrity is worth on this build than on the regulation Operative: damage meets
 * Plating and Firewall before it meets Integrity, so every point healed or shielded undoes more incoming damage
 * the better the build is armoured. Heals and shields are priced with it, as Integrity itself is (the defence
 * term is a product of Integrity and defences).
 */
export function armourFactor(pr: Pricer): number {
  const base = pr.rules.mitigationBase;
  const ks = pr.k("kineticShare");
  const have = ks * Math.max(0, pr.stats.plating) + (1 - ks) * Math.max(0, pr.stats.firewall);
  const regulation = ks * pr.rules.operative.plating + (1 - ks) * pr.rules.operative.firewall;
  return (base + have) / (base + regulation);
}

/** True if a delivery touches enemy structures. */
export function touchesStructures(n: CNode): boolean {
  return n.p.side !== "ally" && (n.p.affects as string[]).indexOf("structure") >= 0;
}

/** True if a delivery touches enemy units that do not dodge: Drones and camps. */
export function touchesWaves(n: CNode): boolean {
  const a = n.p.affects as string[];
  return n.p.side !== "ally" && (a.indexOf("drone") >= 0 || a.indexOf("neutral") >= 0);
}

/**
 * Expected number of Drones' worth of damage that one hit of an area of `area` square metres deals on a wave.
 * Under the wave rule `areaDroneHits` an area has that many Drones' worth of damage for the Drones it touches,
 * however many they are, and the price follows the rule.
 */
export function areaDrones(pr: Pricer, area: number): number {
  const drones = 1 + Math.min(pr.k("maxDrones") - 1, area * pr.k("droneDensity"));
  const hits = pr.rules.waves.areaDroneHits;
  return hits > 0 ? Math.min(drones, hits) : drones;
}

/** The same environment with every weight multiplied by `f` (conditions, repetitions, drawbacks of a cast). */
export function scale(env: PriceEnv, f: number): PriceEnv {
  return { ...env, w: env.w * f, wFull: env.wFull * f, n: env.n * f, pve: env.pve * f, siege: env.siege * f, fire: env.fire * f };
}

/**
 * Environment for one branch (`then` or `else`) of a condition block: floors every branch at `conditionFloor`,
 * floors cumulative nested condition discounts at `conditionFloor`, and refuses double-discounting duplicate
 * ancestor conditions.
 */
export function branchEnv(pr: Pricer, env: PriceEnv, rawProb: number, key: string): PriceEnv {
  const floor = pr.k("conditionFloor");
  const duplicate = env.condKeys.indexOf(key) >= 0;
  const local = duplicate ? 1 : Math.max(floor, Math.min(1, rawProb));
  const nextCond = Math.max(floor, env.condScale * local);
  const eff = env.condScale > 0 ? nextCond / env.condScale : local;
  return {
    ...scale(env, eff),
    condScale: nextCond,
    condKeys: duplicate ? env.condKeys : env.condKeys.concat(key),
  };
}

/**
 * Environment for the children of a delivery. `safe` is the share that cannot be dodged and `units` the expected
 * number of units of value (Operatives); `waveUnits` is the number of Drones it reaches when used on a wave.
 * Drones do not dodge, so their part carries no reliability factor.
 */
export function deliver(pr: Pricer, n: CNode, env: PriceEnv, reachValue: number, safe: number, units: number, waveUnits = 1, maxRange?: number): PriceEnv {
  const s = Math.max(0, Math.min(1, safe));
  const ally = n.p.side === "ally";
  const f = reachValue * units * affectsFactor(pr, n);
  const gated = s < 1 && env.gate < 0 && !ally;
  const baseW = env.w > 0 ? env.w : env.fire;
  const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
  const baseN = env.n > 0 ? env.n : env.fire;
  return {
    w: baseW * f * (ally ? 1 : dodgeWeight(pr, s)),
    wFull: baseWFull * f,
    rel: env.rel * (ally ? 1 : s),
    gate: gated ? n.idx : env.gate,
    self: false,
    every: env.every,
    cast: env.cast,
    n: baseN * units * (ally ? 1 : s),
    units: env.units * Math.max(1, units),
    pve: touchesWaves(n) ? env.pve * Math.min(reachValue, 1.5) * waveUnits : 0,
    // One structure at a time, and it stands where it stands: neither reach nor reliability nor area matter.
    siege: touchesStructures(n) ? env.siege : 0,
    fire: env.fire,
    condScale: env.condScale,
    condKeys: env.condKeys,
    maxRange: maxRange !== undefined ? Math.min(env.maxRange, maxRange) : env.maxRange,
  };
}

/**
 * Achievable fight uptime share (0..1) of a timed self/ally buff or defence with duration `secs`.
 * Accounts for 100%-uptime periodic timers and long-duration active buffs with smooth saturation toward 1.0.
 */
export function buffUptime(pr: Pricer, secs: number, env: PriceEnv): number {
  const effW = env.w > 0 ? env.w : env.fire;
  const wClamp = Math.min(1, effW);
  if (pr.holding) return wClamp;
  const rawSteady = pr.sustained ? secs / 60 : (secs * pr.uses) / 60;
  if (pr.isPeriodic) {
    const pSat = rawSteady <= 0.95 ? rawSteady : 0.95 + (0.05 * (rawSteady - 0.95)) / (rawSteady - 0.95 + 0.25);
    return pSat * wClamp;
  }
  const sat = (x: number): number => (x <= 0.88 ? x : 0.88 + (0.12 * (x - 0.88)) / (x - 0.88 + 2.5));
  const steady = sat(rawSteady);
  const fightTime = 60 * pr.k("fightShare");
  // Scripts time short combat steroids right onto the opening burst of an exchange (like shieldBase for shields),
  // so shrinking a 3.5 s buff to 2.35 s does not lose a third of its realised fight value (run-09 h2-17).
  const appSecs = appliedSeconds(pr, secs, env);
  const effSecs = appSecs + (1.4 * appSecs) / (appSecs + 1.2);
  const app = (Math.min(effSecs, pr.k("fightSeconds")) / fightTime) * pr.k("buffShare");
  const rawFight = app * (pr.sustained ? 1 : pr.g);
  const fight = sat(rawFight);
  return Math.max(fight, steady) * wClamp;
}

/**
 * Seconds of a status that one application really adds. Below one refresh cycle every second counts in full;
 * beyond it, extra duration still lingers after disengaging or switching targets with smooth diminishing returns.
 */
export function appliedSeconds(pr: Pricer, secs: number, env: PriceEnv): number {
  let cap = env.every > 0 ? env.every : Infinity;
  if (!pr.sustained && pr.uses > 0) {
    // On-hit Daemons report raw attack speed (`uses = fireRate * 60`) across all targets while only `g` hits
    // land on Operatives; cap overlap against per-target refresh cadence rather than raw attack speed.
    const refreshRate = pr.g > 0 ? Math.min(pr.uses, Math.max(pr.g * 2, 1)) : pr.uses;
    cap = Math.min(cap, 60 / refreshRate);
  }
  if (secs <= cap) return secs;
  const extra = secs - cap;
  return cap + 0.55 * (Math.sqrt(1 + extra) - 1);
}

/** Smooth mobility speed factor: exact `slowShare + (1 - slowShare) * (speed / 30)` below 30 m/s and strictly increasing above. */
export function speedFactor(speed: number, slowShare: number): number {
  if (speed <= 30) return slowShare + (1 - slowShare) * (speed / 30);
  return 1 + (0.38 * (speed - 30)) / (speed + 10);
}

/** Smooth area coverage ease multiplier so wider areas strictly raise price even in 1v1 when dodge safety hits 1. */
export function areaEase(pr: Pricer, area: number): number {
  return 1 + pr.k("areaEase") * Math.sqrt(Math.max(0, area));
}

/** Homing delivery speed multiplier: instant (`speed === 0`) is 1.0, finite speeds rise smoothly with `speed` below 1.0. */
export function homingSpeedMul(pr: Pricer, speed: number): number {
  if (speed <= 0) return 1;
  const disc = pr.k("homingFlightDiscount");
  return 1 - disc + disc * 0.78 * (speed / (speed + 25));
}

/** C¹-smooth saturation against `cap`: exact `x` up to 85% of `cap`, then strictly increasing toward `cap`. */
export function softCap(x: number, cap: number): number {
  if (x <= 0 || cap <= 0) return 0;
  const knee = 0.85 * cap;
  if (x <= knee) return x;
  const rem = cap - knee;
  const over = x - knee;
  return knee + (rem * over) / (rem + over);
}

/**
 * How much of the follow-up window a control of `secs` covers, 0 to 1. Applied once it must last as long as a
 * skillshot flies; re-applied by a zone on every pulse it only needs to cover until the next pulse.
 */
export function lockShare(pr: Pricer, env: PriceEnv | undefined, secs: number): number {
  const need = env !== undefined && env.every > 0 ? env.every : pr.k("lockSeconds");
  return Math.min(1, secs / need);
}

/** True if Drones or neutrals can stand in front of a line shot carrying hit rule `hit`. */
export function blockable(pr: Pricer, hit: CNode): boolean {
  const a = pr.node(hit.parent).p.affects as string[];
  return a.indexOf("drone") >= 0 || a.indexOf("neutral") >= 0;
}

/** Share of raw damage of `type` that arrives on the reference target, with penetration and the premium for Override. */
export function arrives(pr: Pricer, type: string): number {
  const base = pr.rules.mitigationBase;
  if (type === "kinetic") {
    const pen = Math.min(0.6, Math.max(0, pr.stats.kineticPen / 100));
    return base / (base + pr.k("refTargetPlating") * (1 - pen));
  }
  if (type === "tech") {
    const pen = Math.min(0.6, Math.max(0, pr.stats.techPen / 100));
    return base / (base + pr.k("refTargetFirewall") * (1 - pen));
  }
  return pr.k("overridePremium");
}

/** Cast-aimed ground point clamped to `range` metres from `(c.x, c.y)` when `n.atCast` is set, else `(c.x, c.y)`. */
export function aimPoint(n: CNode, c: FxCtx, range: number): [number, number] {
  if (!n.atCast) return [c.x, c.y];
  const dx = c.ax - c.x;
  const dy = c.ay - c.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (d <= range || d < 1e-6) return [c.ax, c.ay];
  return [c.x + (dx / d) * range, c.y + (dy / d) * range];
}

/** Shared builder for forced-movement control blocks (`cc.fear`, `cc.charm`). */
export function makeForcedControlBlock(cfg: {
  id: "cc.fear" | "cc.charm";
  status: "fear" | "charm";
  coeff: "fearPerSecond" | "charmPerSecond";
  summary: string;
  note: string;
  slowDoc: string;
  slowDef: number;
  lockMul: number;
  holdMul: number;
}): BlockSpec {
  return {
    id: cfg.id,
    axis: "cc",
    tier: 2,
    category: "effect",
    status: "done",
    hostile: true,
    summary: cfg.summary,
    note: cfg.note,
    params: {
      seconds: seconds(0.25, 4, "Duration.", 1.5),
      slowPct: { kind: "number", min: 0, max: 0.75, def: cfg.slowDef, unit: "share", doc: cfg.slowDoc },
    },
    slots: {},
    resolve(rt, n, c, x) {
      const t = liveUnit(rt, c.targetId);
      if (!t || !controllable(t)) return;
      // Pit boss Wrecker (neutral without campId) and Relay (inert) are excluded; camp monsters and marching Wrecker mech are capped at 2 s.
      if (t.kind === "neutral" && t.campId < 0) return;
      let ticks = hardControlTicks(rt, x, n, t, ccTicks(t, ticksOf(rt, n.p.seconds as number)));
      if (t.kind === "neutral" || (t.kind === "drone" && t.subtype === "wrecker")) {
        ticks = Math.min(ticks, ticksOf(rt, 2));
      }
      addStatus(rt, x, n, t, cfg.status, { value: n.p.slowPct as number, ticks, anchorId: x.ownerId });
    },
    value(pr, n, env) {
      return pr.k(cfg.coeff) * (1 + 0.25 * (n.p.slowPct as number)) * appliedSeconds(pr, n.p.seconds as number, env);
    },
    lock(pr, n, env) {
      return cfg.lockMul * lockShare(pr, env, n.p.seconds as number);
    },
    hold(pr, n, env) {
      return cfg.holdMul * appliedSeconds(pr, n.p.seconds as number, env);
    },
  };
}

/** Shared builder for basic-attack denial control blocks (`cc.blind`, `cc.disarm`). */
export function makeAttackLockBlock(cfg: {
  id: "cc.blind" | "cc.disarm";
  status: "blind" | "disarm";
  coeff: "blindPerSecond" | "disarmPerSecond";
  summary: string;
  note: string;
}): BlockSpec {
  return {
    id: cfg.id,
    axis: "cc",
    tier: 2,
    category: "effect",
    status: "done",
    hostile: true,
    summary: cfg.summary,
    note: cfg.note,
    params: {
      seconds: seconds(0.5, 6, "Duration.", 2),
    },
    slots: {},
    resolve(rt, n, c, x) {
      const t = liveUnit(rt, c.targetId);
      if (!t || !controllable(t)) return;
      addStatus(rt, x, n, t, cfg.status, { value: 1, ticks: ccTicks(t, ticksOf(rt, n.p.seconds as number)) });
    },
    value(pr, n, env) {
      return pr.k(cfg.coeff) * appliedSeconds(pr, n.p.seconds as number, env);
    },
  };
}
