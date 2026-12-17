// Standing-stat pricing terms, price context, and shared pricing math helpers.
import type { PricingData } from "../content/data.ts";
import type { Rules } from "../content/rules.ts";
import { augmentBonus, fullSteps } from "../content/statLimits.ts";
import type { CompiledProgram, Standing } from "../programs/types.ts";

export interface PriceContext {
  rules: Rules;
  coefficients: Record<string, number>;
  /** Reference reaction time in seconds: reactionWindows command windows of this mode. */
  reaction: number;
  /**
   * Allies per player in this mode (team size minus one). Control is worth what it enables, and in a team that
   * includes what the allies land on a held target; without a team size the price is that of a duel.
   */
  allies: number;
  /** Cached stat terms of the unaugmented regulation Operative. */
  baseTerms?: StatTerms;
}

export interface PriceLine {
  /** Program id, or "" for lines of the build as a whole. */
  program: string;
  /** Place in the Program's tree (root.do[0].onHit[1]), or the name of a build-level term. */
  path: string;
  block: string;
  term: string;
  credits: number;
}

export interface ProgramPrice {
  id: string;
  name: string;
  /** Kept only because a sustained effect of it is still alive (v2 section 6). */
  retained: boolean;
  credits: number;
  /** Highest recharge rate reachable in play, uses per minute, and the uses per minute that matter. */
  usesPerMinute: number;
  g: number;
  lines: PriceLine[];
}

export interface PriceBreakdown {
  /** P(E) in whole Credits. */
  total: number;
  /** Share of the Augments and always-on stat bonuses. */
  augments: number;
  programs: ProgramPrice[];
  /** Build-level lines: the stat terms and the synergies. */
  lines: PriceLine[];
  standing: Standing;
}

export interface StatTerms {
  attack: number;
  siege: number;
  attackRange: number;
  projectileSpeed: number;
  lifesteal: number;
  penetration: number;
  defence: number;
  chassis: number;
  resilience: number;
  healPower: number;
  mobility: number;
  vision: number;
  compute: number;
  resources: number;
  rechargeHaste: number;
  regeneration: number;
  /**
   * What attack and effective Integrity are worth together beyond their sum: an even exchange is decided by
   * their product, so a body that raises both gains more than the two terms say (balance round 3).
   */
  exchange: number;
}

export const STAT_TERMS: (keyof StatTerms)[] = [
  "attack",
  "siege",
  "attackRange",
  "projectileSpeed",
  "lifesteal",
  "penetration",
  "defence",
  "chassis",
  "resilience",
  "healPower",
  "mobility",
  "vision",
  "compute",
  "resources",
  "rechargeHaste",
  "regeneration",
  "exchange",
];

export const TIMED_STAT_CAP: Record<string, number> = { weaponPower: 1500, compute: 1500, plating: 750, firewall: 750, fireRate: 4.5, regen: 150 };

/** Sorted list of coefficient names marked `"provisional": true` in `pricing`, for balancing tools to inspect. */
export function provisionalCoefficients(pricing: PricingData): string[] {
  const out: string[] = [];
  for (const name of Object.keys(pricing.coefficients)) {
    if (pricing.coefficients[name].provisional === true) out.push(name);
  }
  return out.sort();
}

export function createPriceContext(rules: Rules, pricing: PricingData, windowTicks: number, teamSize = 1): PriceContext {
  const coefficients: Record<string, number> = {};
  for (const name of Object.keys(pricing.coefficients)) {
    const v = pricing.coefficients[name].value;
    if (typeof v !== "number" || v !== v || v === Infinity || v === -Infinity) throw new Error(`pricing: coefficient "${name}" is not a finite number`);
    coefficients[name] = v;
  }
  const windows = coefficients.reactionWindows;
  if (windows === undefined) throw new Error('pricing: coefficient "reactionWindows" is missing');
  const pc: PriceContext = { rules, coefficients, reaction: (windows * windowTicks) / rules.tickRate, allies: Math.max(0, teamSize - 1) };
  pc.baseTerms = statTerms(pc, standingStats(rules, {}));
  return pc;
}

export function coefficient(pc: PriceContext, name: string): number {
  const v = pc.coefficients[name];
  if (v === undefined) throw new Error(`pricing: content/pricing.json has no coefficient "${name}"`);
  return v;
}

export function sameStanding(a: Standing, b: Standing): boolean {
  return (
    a === b ||
    (a.weaponPower === b.weaponPower &&
      a.fireRate === b.fireRate &&
      a.integrity === b.integrity &&
      a.plating === b.plating &&
      a.firewall === b.firewall &&
      a.moveSpeed === b.moveSpeed &&
      a.compute === b.compute &&
      a.bandwidth === b.bandwidth &&
      a.bandwidthRegen === b.bandwidthRegen &&
      a.energy === b.energy &&
      a.energyRegen === b.energyRegen &&
      a.regen === b.regen &&
      a.attackRange === b.attackRange &&
      a.projectileSpeed === b.projectileSpeed &&
      a.visionRange === b.visionRange &&
      a.radius === b.radius &&
      a.resilience === b.resilience &&
      a.critChance === b.critChance &&
      a.lifesteal === b.lifesteal &&
      a.kineticPen === b.kineticPen &&
      a.techPen === b.techPen &&
      a.healPower === b.healPower &&
      a.rechargeHaste === b.rechargeHaste)
  );
}

/** Stats of the regulation Operative plus the given Augment levels. */
export function standingStats(rules: Rules, augments: Record<string, number>): Standing {
  const s: Standing = {
    weaponPower: rules.operative.attack.damage,
    fireRate: rules.operativeAttacksPerSecond,
    integrity: rules.operative.maxHp,
    plating: rules.operative.plating,
    firewall: rules.operative.firewall,
    moveSpeed: rules.operativeSpeedPerSecond,
    compute: rules.operativeCompute,
    bandwidth: rules.bandwidth.max,
    bandwidthRegen: rules.bandwidth.regen * rules.tickRate,
    energy: rules.energy.max,
    energyRegen: rules.energy.regen * rules.tickRate,
    regen: rules.operative.regen * rules.tickRate,
    attackRange: rules.operative.attack.range,
    projectileSpeed: rules.operative.attack.projSpeed * rules.tickRate,
    visionRange: rules.operative.vision,
    radius: rules.operative.radius,
    resilience: 0,
    critChance: 0,
    lifesteal: 0,
    kineticPen: 0,
    techPen: 0,
    healPower: 0,
    rechargeHaste: 0,
  };
  for (const id of rules.augmentIds) {
    const a = rules.augments[id];
    const level = augments[id] ?? 0;
    const bonus = augmentBonus(rules, a, level);
    const regen = level * (a.regenPerLevel ?? 0);
    if (a.stat === "attackDamage") s.weaponPower += bonus;
    else if (a.stat === "attacksPerSecond") s.fireRate += bonus;
    else if (a.stat === "attackRange") s.attackRange += bonus;
    else if (a.stat === "projectileSpeed") s.projectileSpeed += bonus;
    else if (a.stat === "critChance") s.critChance += bonus;
    else if (a.stat === "lifesteal") s.lifesteal += bonus;
    else if (a.stat === "kineticPen") s.kineticPen += bonus;
    else if (a.stat === "techPen") s.techPen += bonus;
    else if (a.stat === "healPower") s.healPower += bonus;
    else if (a.stat === "rechargeHaste") s.rechargeHaste += bonus;
    else if (a.stat === "integrity") s.integrity += bonus;
    else if (a.stat === "regen") s.regen += bonus;
    else if (a.stat === "plating") s.plating += bonus;
    else if (a.stat === "firewall") s.firewall += bonus;
    else if (a.stat === "radius") {
      s.radius += bonus;
      s.integrity += fullSteps(a, level, bonus) * (a.integrityPerLevel ?? 0);
    } else if (a.stat === "resilience") s.resilience += bonus;
    else if (a.stat === "moveSpeed") s.moveSpeed += bonus;
    else if (a.stat === "visionRange") s.visionRange += bonus;
    else if (a.stat === "compute") s.compute += bonus;
    else if (a.stat === "bandwidth") {
      s.bandwidth += bonus;
      s.bandwidthRegen += regen;
    } else if (a.stat === "bandwidthRegen") s.bandwidthRegen += bonus;
    else if (a.stat === "energy") {
      s.energy += bonus;
      s.energyRegen += regen;
    } else if (a.stat === "energyRegen") s.energyRegen += bonus;
  }
  return s;
}

export function addStat(s: Standing, stat: string, amount: number): void {
  if (stat === "weaponPower") s.weaponPower = Math.max(0, s.weaponPower + amount);
  else if (stat === "fireRate") s.fireRate = Math.max(0.1, s.fireRate + amount);
  else if (stat === "plating") s.plating += amount;
  else if (stat === "firewall") s.firewall += amount;
  else if (stat === "compute") s.compute = Math.max(0, s.compute + amount);
  else if (stat === "regen") s.regen = Math.max(0, s.regen + amount);
  else if (stat === "moveSpeedPct") s.moveSpeed *= 1 + Math.max(-0.9, amount);
}

export function statOf(s: Standing, stat: string): number {
  if (stat === "weaponPower") return s.weaponPower;
  if (stat === "fireRate") return s.fireRate;
  if (stat === "plating") return s.plating;
  if (stat === "firewall") return s.firewall;
  if (stat === "compute") return s.compute;
  if (stat === "regen") return s.regen;
  return 0;
}

export function statValueAt(pc: PriceContext, base: Standing, stat: string, delta: number, part?: "fight" | "siege"): number {
  const more: Standing = { ...base };
  addStat(more, stat, delta);
  const after = statTerms(pc, more);
  const before = statTerms(pc, base);
  const siege = after.siege - before.siege;
  if (part === "siege") return siege;
  const all = sumTerms(after) - sumTerms(before);
  return part === "fight" ? all - siege : all;
}

export function gOf(uses: number, maxCharges: number, F: number, fightShare: number): number {
  return Math.min(uses, F * maxCharges) + fightShare * uses;
}

/** Value of a set of standing stats in value units per minute, term by term. */
export function statTerms(pc: PriceContext, s: Standing): StatTerms {
  const k = (name: string): number => coefficient(pc, name);
  const base = pc.rules.mitigationBase;
  const regulation = pc.rules.operativeAttacksPerSecond;
  const rate = regulation + k("fireRateShare") * (s.fireRate - regulation);
  const perMinute = s.weaponPower * rate * 60;
  const critMul = 1 + (Math.min(100, Math.max(0, s.critChance)) / 100) * Math.max(0, pc.rules.critMultiplier - 1);
  const pricedCritMul = 1 + (critMul - 1) * k("critCombatFactor");
  const kPen = Math.min(0.6, Math.max(0, s.kineticPen / 100));
  const attack = (perMinute * pricedCritMul * k("attackOnOperatives") * base) / (base + k("refTargetPlating") * (1 - kPen));
  const siege = perMinute * (pricedCritMul * k("attackOnDrones") * k("attackDroneValue") + k("attackOnStructures") * k("structureValue"));
  const baseRange = pc.rules.operative.attack.range;
  const rangeRel = Math.max(-0.5, (s.attackRange - baseRange) / baseRange);
  const attackRange = (attack + siege) * k("attackRangeShare") * rangeRel * (1 + k("attackRangeCurve") * Math.max(0, rangeRel));
  const baseProj = pc.rules.operative.attack.projSpeed * pc.rules.tickRate;
  const speedSaved = baseProj > 0 && s.projectileSpeed > 0 ? Math.max(0, 1 - baseProj / s.projectileSpeed) : 0;
  const projectileSpeed = (attack + siege) * (s.attackRange / baseRange) * k("projectileSpeedShare") * speedSaved;
  const regPlating = pc.rules.operative.plating;
  const regFirewall = pc.rules.operative.firewall;
  const pStat = Math.max(0, s.plating);
  const fStat = Math.max(0, s.firewall);
  const defenceStat = k("kineticShare") * pStat + (1 - k("kineticShare")) * fStat;
  const regDefence = k("kineticShare") * regPlating + (1 - k("kineticShare")) * regFirewall;
  const armour = (base + defenceStat) / (base + regDefence);
  const resFactor = k("resistanceFactor");
  const effPlating = Math.min(pStat, regPlating) + resFactor * Math.max(0, pStat - regPlating);
  const effFirewall = Math.min(fStat, regFirewall) + resFactor * Math.max(0, fStat - regFirewall);
  const pricedDefence = k("kineticShare") * effPlating + (1 - k("kineticShare")) * effFirewall;
  const lsFrac = Math.min(0.8, Math.max(0, s.lifesteal / 100));
  const droneLsDmg = perMinute * critMul * k("attackOnDrones") * pc.rules.lifesteal.droneFactor * k("lifestealDroneShare");
  const lifesteal = lsFrac * pc.rules.lifesteal.basicAttack * (attack + droneLsDmg) * k("healValue") * k("lifestealCombatFactor") * armour;
  const penetration = Math.max(0, s.kineticPen) * k("kineticPenBase") + Math.max(0, s.techPen) * k("techPenBase");
  const ehp = s.integrity * (1 + pricedDefence / base) * k("ehpUsesPerMinute");
  const baseRadius = pc.rules.operative.radius;
  const sizeRel = baseRadius > 0 ? Math.max(0, (s.radius - baseRadius) / baseRadius) : 0;
  const chassis = (k("chassisBodyShare") - k("chassisLiabilityShare")) * sizeRel * ehp;
  const resFrac = Math.min(0.8, Math.max(0, s.resilience / 100));
  const resilience = k("resilienceShare") * resFrac * (1 + k("resilienceCurve") * resFrac) * ehp;
  const healPower = Math.max(0, s.healPower) * k("healPowerBase");
  const rel = Math.max(-0.5, (s.moveSpeed - pc.rules.operativeSpeedPerSecond) / pc.rules.operativeSpeedPerSecond);
  const mobility = k("moveShare") * rel * (1 + rel) * ehp;
  const baseVision = pc.rules.operative.vision;
  const visionExcess = Math.max(0, s.visionRange - baseVision);
  const vision = k("visionPerMetre") * visionExcess * (1 + (k("visionCurve") * visionExcess) / baseVision);
  const compute = k("computeHolding") * s.compute;
  const resources =
    (s.bandwidthRegen * 60 * k("resourceRegenShare") + s.bandwidth * k("poolUsesPerMinute")) * k("bandwidthValue") +
    (s.energyRegen * 60 * k("resourceRegenShare") + s.energy * k("poolUsesPerMinute")) * k("energyValue");
  const rechargeHaste = Math.max(0, s.rechargeHaste) * k("rechargeHasteBase");
  // Regenerated Integrity takes damage after Plating and Firewall, matching def.heal, def.shield and lifesteal.
  const regeneration = s.regen * k("regenPerPoint") * armour;
  // The regulation body's attack and effective Integrity: the exchange term prices only what both gained.
  const attack0 = (pc.rules.operative.attack.damage * regulation * 60 * k("attackOnOperatives") * base) / (base + k("refTargetPlating"));
  const ehp0 = pc.rules.operative.maxHp * (1 + regDefence / base) * k("ehpUsesPerMinute");
  const exchange = attack0 > 0 ? k("exchangeShare") * Math.max(0, attack / attack0 - 1) * Math.max(0, ehp - ehp0) : 0;
  return {
    attack,
    siege,
    attackRange,
    projectileSpeed,
    lifesteal,
    penetration,
    defence: ehp,
    chassis,
    resilience,
    healPower,
    mobility,
    vision,
    compute,
    resources,
    rechargeHaste,
    regeneration,
    exchange,
  };
}

export function sumTerms(t: StatTerms): number {
  return (
    t.attack +
    t.siege +
    t.attackRange +
    t.projectileSpeed +
    t.lifesteal +
    t.penetration +
    t.defence +
    t.chassis +
    t.resilience +
    t.healPower +
    t.mobility +
    t.vision +
    t.compute +
    t.resources +
    t.rechargeHaste +
    t.regeneration +
    t.exchange
  );
}

/** Smooth harmonic minimum `a * b / (a + b)`: strictly increasing in both arguments without a flat cliff. */
export function softMin(a: number, b: number): number {
  if (a <= 0 || b <= 0) return 0;
  return (a * b) / (a + b);
}

/** C¹-smooth bounded discount: exact `asked` up to 65% of `cap`, then strictly increasing asymptotically toward `cap`. */
export function boundedDiscount(asked: number, cap: number): number {
  if (asked <= 0 || cap <= 0) return 0;
  const knee = 0.65 * cap;
  if (asked <= knee) return asked;
  const rem = cap - knee;
  const over = asked - knee;
  return knee + (rem * over) / (rem + over);
}

export function timeSeconds(prog: CompiledProgram): number {
  for (const src of prog.sources) if (src.block === "rch.time") return src.p.seconds as number;
  return 0;
}
