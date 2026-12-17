// What a number of Augment levels is worth. Levels have no cap (a player may keep buying only fire rate for
// good; that it gets more and more expensive is the bound): every level adds `perLevel`,
// and the price of the build follows the stat as before. A few stats have a limit the simulation or a rule sets
// (an attack interval of whole ticks, a share of 100 %, a body that still fits through the map's narrowest
// passage). Those do not refuse levels either: near the limit the value saturates smoothly towards it.
//
// `maxLevel` in the balance data is no cap any more. It is the reference level of a stat: the range the balance
// was measured on, up to which a level always gives its full step.
import type { AugmentData, AugmentStat } from "./data.ts";
import type { Rules } from "./rules.ts";

/** Engineering limit of a level (the wire format's as well, protocol/validate.ts): numbers stay small integers. */
export const MAX_AUGMENT_LEVEL = 999;

/**
 * `x` up to `knee` unchanged, beyond it rising ever more slowly towards `limit` without reaching it. Smooth at
 * the knee (slope 1 on both sides). A rational curve: the rules core uses no transcendental functions, so that
 * replays agree on every machine.
 */
export function saturate(x: number, knee: number, limit: number): number {
  if (x <= knee) return x;
  const span = limit - knee;
  if (span <= 0) return knee;
  const over = x - knee;
  return knee + (span * over) / (span + over);
}

/** The largest value each limited stat can come close to (totals, in the unit of the stat), or undefined. */
function limitOf(rules: Rules, stat: AugmentStat): { limit: number; base: number } | undefined {
  switch (stat) {
    // An attack every second tick at the most: the attack interval is whole ticks, and one tick is its floor.
    case "attacksPerSecond": return { limit: rules.tickRate / 2, base: rules.operativeAttacksPerSecond };
    // Half a metre a tick: bodies and walls are checked once per tick.
    case "moveSpeed": return { limit: rules.tickRate / 2, base: rules.operativeSpeedPerSecond };
    case "attackRange": return { limit: 30, base: rules.operative.attack.range };
    // Vision sizes the search radius of every sight check in the match.
    case "visionRange": return { limit: 30, base: rules.operative.vision };
    // The widest body that still passes District's narrowest passage (spec v3 section 6).
    case "radius": return { limit: 1.25, base: rules.operative.radius };
    case "critChance": return { limit: 100, base: 0 };
    case "lifesteal": return { limit: 80, base: 0 };
    case "kineticPen": return { limit: 60, base: 0 };
    case "techPen": return { limit: 60, base: 0 };
    case "resilience": return { limit: 80, base: 0 };
    case "healPower": return { limit: 200, base: 0 };
    case "rechargeHaste": return { limit: 200, base: 0 };
    default: return undefined;
  }
}

/**
 * What `level` levels of an Augment add to its stat. Full steps up to the reference level and at least up to
 * half of the room a limit leaves; from there the bonus saturates towards the limit. Stats without a limit grow
 * by full steps for good.
 */
export function augmentBonus(rules: Rules, a: AugmentData, level: number): number {
  const nominal = level * a.perLevel;
  const l = limitOf(rules, a.stat);
  if (!l) return nominal;
  const room = Math.max(0, l.limit - l.base);
  const knee = Math.min(room, Math.max(a.maxLevel * a.perLevel, room / 2));
  return saturate(nominal, knee, room);
}

/**
 * How many full steps a bonus amounts to: what a second number that comes with each level (the Integrity of a
 * chassis level) is counted by, so that it saturates together with the stat itself.
 */
export function fullSteps(a: AugmentData, level: number, bonus: number): number {
  if (a.perLevel <= 0 || bonus === level * a.perLevel) return level;
  return Math.round((bonus / a.perLevel) * 1e6) / 1e6;
}

/** The largest value a limited stat can come close to at any level, or undefined for a stat without a limit. */
export function statLimit(rules: Rules, stat: AugmentStat): number | undefined {
  return limitOf(rules, stat)?.limit;
}
