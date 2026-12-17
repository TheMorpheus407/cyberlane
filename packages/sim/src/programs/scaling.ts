// Single source of truth for universal stat scaling across all 23 body stats:
// Amount parts, node-level `scale` maps on valued numeric parameters, bounds, live evaluation, and pricing evaluation.
import type { Rules } from "../content/rules.ts";
import type { Entity } from "../types.ts";
import type { Amount, CNode, ParamSpec, Standing } from "./types.ts";

/** Every purchasable body stat that any valued Program parameter can scale from. */
export type BodyScaleKey =
  | "weaponPower"
  | "fireRate"
  | "attackRange"
  | "projectileSpeed"
  | "critChance"
  | "lifesteal"
  | "kineticPen"
  | "techPen"
  | "maxIntegrity"
  | "regen"
  | "plating"
  | "firewall"
  | "radius"
  | "resilience"
  | "healPower"
  | "moveSpeed"
  | "visionRange"
  | "compute"
  | "bandwidth"
  | "bandwidthRegen"
  | "energy"
  | "energyRegen"
  | "rechargeHaste";

export type ScaleKey = BodyScaleKey | "perStack" | "perMetre";
export type StatDimension = "points" | "pct" | "rate" | "length" | "speed";

export interface BodyScaleStatSpec {
  key: BodyScaleKey;
  augmentId: string;
  label: string;
  unit: string;
  dim: StatDimension;
  /** Typical mid-match magnitude, used to derive sensible catalogue step sizes and caps. */
  ref: number;
  /** Value at regulation base plus the reference Augment level (for estimates such as whether a scaled periodic true sight reaches its interval). Levels go beyond it. */
  maxBuild: number;
  /** Default step size when scaling an Amount (damage/heal/shield) parameter. */
  amtStep: number;
  /** Smaller step size when scaling a per-second Amount (dmg.dot). */
  dotStep: number;
  /** Reference coefficient on an Amount parameter: what editors and the search treat as a full investment. No cap. */
  amtCap: number;
  /** True for the five classic Amount keys whose pricing stays untouched when `scale` is absent. */
  classic: boolean;
}

export const BODY_SCALE_STATS: readonly BodyScaleStatSpec[] = [
  { key: "weaponPower", augmentId: "weapon", label: "Weapon power", unit: "", dim: "points", ref: 100, maxBuild: 1500, amtStep: 0.1, dotStep: 0.1, amtCap: 5, classic: true },
  { key: "fireRate", augmentId: "fireRate", label: "Fire rate", unit: "/s", dim: "rate", ref: 1.5, maxBuild: 6, amtStep: 5, dotStep: 2, amtCap: 150, classic: false },
  { key: "attackRange", augmentId: "attackRange", label: "Attack range", unit: "m", dim: "length", ref: 6, maxBuild: 14, amtStep: 1, dotStep: 0.5, amtCap: 40, classic: false },
  { key: "projectileSpeed", augmentId: "projectileSpeed", label: "Projectile speed", unit: "m/s", dim: "speed", ref: 25, maxBuild: 80, amtStep: 0.2, dotStep: 0.1, amtCap: 12, classic: false },
  { key: "critChance", augmentId: "critChance", label: "Critical strike", unit: "%", dim: "pct", ref: 25, maxBuild: 100, amtStep: 0.5, dotStep: 0.2, amtCap: 12, classic: false },
  { key: "lifesteal", augmentId: "lifesteal", label: "Lifesteal", unit: "%", dim: "pct", ref: 10, maxBuild: 80, amtStep: 1, dotStep: 0.5, amtCap: 15, classic: false },
  { key: "kineticPen", augmentId: "kineticPen", label: "Plating penetration", unit: "%", dim: "pct", ref: 15, maxBuild: 60, amtStep: 0.5, dotStep: 0.2, amtCap: 15, classic: false },
  { key: "techPen", augmentId: "techPen", label: "Firewall penetration", unit: "%", dim: "pct", ref: 15, maxBuild: 60, amtStep: 0.5, dotStep: 0.2, amtCap: 15, classic: false },
  { key: "maxIntegrity", augmentId: "integrity", label: "Max integrity", unit: "", dim: "points", ref: 1000, maxBuild: 6000, amtStep: 0.02, dotStep: 0.02, amtCap: 0.6, classic: true },
  { key: "regen", augmentId: "integrityRegen", label: "Integrity regen", unit: "/s", dim: "rate", ref: 5, maxBuild: 150, amtStep: 1, dotStep: 0.5, amtCap: 40, classic: false },
  { key: "plating", augmentId: "plating", label: "Plating", unit: "", dim: "points", ref: 50, maxBuild: 750, amtStep: 0.1, dotStep: 0.1, amtCap: 5, classic: true },
  { key: "firewall", augmentId: "firewall", label: "Firewall", unit: "", dim: "points", ref: 50, maxBuild: 750, amtStep: 0.1, dotStep: 0.1, amtCap: 5, classic: true },
  { key: "radius", augmentId: "chassis", label: "Chassis size", unit: "m", dim: "length", ref: 0.5, maxBuild: 1.5, amtStep: 10, dotStep: 5, amtCap: 300, classic: false },
  { key: "resilience", augmentId: "resilience", label: "Control resilience", unit: "%", dim: "pct", ref: 20, maxBuild: 80, amtStep: 0.5, dotStep: 0.2, amtCap: 15, classic: false },
  { key: "healPower", augmentId: "healPower", label: "Heal & shield power", unit: "%", dim: "pct", ref: 20, maxBuild: 80, amtStep: 0.5, dotStep: 0.2, amtCap: 15, classic: false },
  { key: "moveSpeed", augmentId: "mobility", label: "Move speed", unit: "m/s", dim: "speed", ref: 5, maxBuild: 15, amtStep: 2, dotStep: 1, amtCap: 40, classic: false },
  { key: "visionRange", augmentId: "vision", label: "Vision range", unit: "m", dim: "length", ref: 15, maxBuild: 26, amtStep: 0.5, dotStep: 0.2, amtCap: 20, classic: false },
  { key: "compute", augmentId: "compute", label: "Compute", unit: "", dim: "points", ref: 100, maxBuild: 1500, amtStep: 0.1, dotStep: 0.1, amtCap: 5, classic: true },
  { key: "bandwidth", augmentId: "bandwidth", label: "Bandwidth", unit: "", dim: "points", ref: 500, maxBuild: 1500, amtStep: 0.02, dotStep: 0.01, amtCap: 0.6, classic: false },
  { key: "bandwidthRegen", augmentId: "bandwidthRegen", label: "Bandwidth regen", unit: "/s", dim: "rate", ref: 5, maxBuild: 80, amtStep: 1, dotStep: 0.5, amtCap: 40, classic: false },
  { key: "energy", augmentId: "energy", label: "Energy", unit: "", dim: "points", ref: 100, maxBuild: 500, amtStep: 0.05, dotStep: 0.02, amtCap: 3, classic: false },
  { key: "energyRegen", augmentId: "energyRegen", label: "Energy regen", unit: "/s", dim: "rate", ref: 15, maxBuild: 100, amtStep: 0.5, dotStep: 0.2, amtCap: 20, classic: false },
  { key: "rechargeHaste", augmentId: "rechargeHaste", label: "Recharge haste", unit: "%", dim: "pct", ref: 20, maxBuild: 100, amtStep: 0.5, dotStep: 0.2, amtCap: 15, classic: false },
];

/** Hard build-wide budget of body-stat scaling parts across all Amounts and `node.scale` maps (invariant: Scaling). */
export const MAX_BUILD_SCALE_PARTS = 24;
/** Hard per-parameter limit of distinct body stats scaling one Amount or numeric parameter. */
export const MAX_PARAM_SCALE_PARTS = 3;

export const BODY_SCALE_MAP: Record<BodyScaleKey, BodyScaleStatSpec> = (() => {
  const m = {} as Record<BodyScaleKey, BodyScaleStatSpec>;
  for (const s of BODY_SCALE_STATS) m[s.key] = s;
  return m;
})();

export const BODY_SCALE_KEYS: readonly BodyScaleKey[] = BODY_SCALE_STATS.map((s) => s.key);

/** Canonical key order for Amount JSON objects (preserving the classic 8 keys first, followed by the 18 added body stats). */
export const AMOUNT_KEYS: readonly (keyof Amount)[] = [
  "flat",
  "weaponPower",
  "compute",
  "maxIntegrity",
  "plating",
  "firewall",
  "perStack",
  "perMetre",
  "fireRate",
  "attackRange",
  "projectileSpeed",
  "critChance",
  "lifesteal",
  "kineticPen",
  "techPen",
  "regen",
  "radius",
  "resilience",
  "healPower",
  "moveSpeed",
  "visionRange",
  "bandwidth",
  "bandwidthRegen",
  "energy",
  "energyRegen",
  "rechargeHaste",
];

export const AMOUNT_KEY_SET = new Set<string>(AMOUNT_KEYS);
export const BODY_SCALE_KEY_SET = new Set<string>(BODY_SCALE_KEYS);

/** Node-level parameter scaling map: paramName -> { statKey -> coefficient }. */
export type NodeScaleMap = Record<string, Partial<Record<BodyScaleKey, number>>>;

/** Allocates a fresh zero-initialised Amount carrying all 26 keys (monomorphic shape for V8). */
export function emptyAmount(): Amount {
  return {
    flat: 0,
    weaponPower: 0,
    compute: 0,
    maxIntegrity: 0,
    plating: 0,
    firewall: 0,
    perStack: 0,
    perMetre: 0,
    fireRate: 0,
    attackRange: 0,
    projectileSpeed: 0,
    critChance: 0,
    lifesteal: 0,
    kineticPen: 0,
    techPen: 0,
    regen: 0,
    radius: 0,
    resilience: 0,
    healPower: 0,
    moveSpeed: 0,
    visionRange: 0,
    bandwidth: 0,
    bandwidthRegen: 0,
    energy: 0,
    energyRegen: 0,
    rechargeHaste: 0,
  };
}

/** True if an Amount has any non-zero flat, stat-scaling, or contextual part. */
export function amountHasValue(a: Amount): boolean {
  for (let i = 0; i < AMOUNT_KEYS.length; i++) {
    if (a[AMOUNT_KEYS[i]] > 0) return true;
  }
  return false;
}

/**
 * Engineering limits of an Amount, far above anything a wallet pays for. Bought amounts and their scalings have
 * no rule cap (by decision): the price of the build is what bounds them. The limits only keep the
 * numbers finite and small enough for the wire.
 */
export const AMOUNT_LIMIT = 1_000_000;
export const AMOUNT_COEFFICIENT_LIMIT = 10_000;

/** Compiler upper bound for a single part of an Amount parameter: an engineering limit, not a rule. */
export function amountPartMax(key: keyof Amount): number {
  return key === "flat" || key === "perStack" || key === "perMetre" ? AMOUNT_LIMIT : AMOUNT_COEFFICIENT_LIMIT;
}

/** Reads any of the 23 body stats from a Standing snapshot. */
export function readStandingStat(s: Standing, key: BodyScaleKey): number {
  switch (key) {
    case "weaponPower": return s.weaponPower;
    case "fireRate": return s.fireRate;
    case "attackRange": return s.attackRange;
    case "projectileSpeed": return s.projectileSpeed;
    case "critChance": return s.critChance;
    case "lifesteal": return s.lifesteal;
    case "kineticPen": return s.kineticPen;
    case "techPen": return s.techPen;
    case "maxIntegrity": return s.integrity;
    case "regen": return s.regen;
    case "plating": return s.plating;
    case "firewall": return s.firewall;
    case "radius": return s.radius;
    case "resilience": return s.resilience;
    case "healPower": return s.healPower;
    case "moveSpeed": return s.moveSpeed;
    case "visionRange": return s.visionRange;
    case "compute": return s.compute;
    case "bandwidth": return s.bandwidth;
    case "bandwidthRegen": return s.bandwidthRegen;
    case "energy": return s.energy;
    case "energyRegen": return s.energyRegen;
    case "rechargeHaste": return s.rechargeHaste;
  }
}

/**
 * Reads any of the 23 body stats from an Entity for scaling.
 * Structural rule (Feedback): ALL scaling reads purchased base stats only (regulation Operative + purchased Augments,
 * strictly non-negative), never temporary/standing buffs, debuffs, stances, steals, lifesteal statuses, haste, or boosts.
 */
export function readEntityStat(e: Entity, key: BodyScaleKey, tickRate: number): number {
  switch (key) {
    case "weaponPower": return Math.max(0, e.baseAtkDamage);
    case "fireRate": return Math.max(0, e.baseAps);
    case "attackRange": return Math.max(0, e.atkRange);
    case "projectileSpeed": return Math.max(0, e.projSpeed * tickRate);
    case "critChance": return Math.max(0, e.critChance * 100);
    case "lifesteal": return Math.max(0, e.baseLifesteal * 100);
    case "kineticPen": return Math.max(0, e.kineticPen * 100);
    case "techPen": return Math.max(0, e.techPen * 100);
    case "maxIntegrity": return Math.max(0, e.maxHp);
    case "regen": return Math.max(0, e.baseRegen * tickRate);
    case "plating": return Math.max(0, e.basePlating);
    case "firewall": return Math.max(0, e.baseFirewall);
    case "radius": return Math.max(0, e.radius);
    case "resilience": return Math.max(0, e.resilience);
    case "healPower": return Math.max(0, e.healPower * 100);
    case "moveSpeed": return Math.max(0, e.baseSpeed * tickRate);
    case "visionRange": return Math.max(0, e.vision);
    case "compute": return Math.max(0, e.baseCompute);
    case "bandwidth": return Math.max(0, e.bwMax);
    case "bandwidthRegen": return Math.max(0, e.bwRegen * tickRate);
    case "energy": return Math.max(0, e.enMax);
    case "energyRegen": return Math.max(0, e.enRegen * tickRate);
    case "rechargeHaste": return Math.max(0, e.baseRechargeHaste * 100);
  }
}

/**
 * Upper bound on the body-stat-scaled portion of an Amount relative to its `flat` base: five times the base
 * plus a floor (the parameter's reference `max` for small parameters). Strictly rising in `flat` and without a
 * ceiling of its own, so a small-flat spell cannot explode from scaling alone, and a spell whose base is bought
 * up scales as far as its owner pays.
 */
export function amountScaledCap(flat: number, max: number): number {
  return Math.max(0, flat) * 5 + Math.min(max, 350);
}

/** Clamps the sum of body-stat scaling terms on an Amount to its hard relative cap. */
export function capAmountScaled(a: Amount, scaledPart: number, max: number): number {
  if (scaledPart <= 0) return 0;
  return Math.min(scaledPart, amountScaledCap(a.flat, max));
}

/** Counts body-stat scaling parts on one compiled node (non-zero body-stat Amount parts + `node.scales` entries). */
export function countNodeScaleParts(n: CNode): number {
  let count = 0;
  const amt = n.p.amount;
  if (amt && typeof amt === "object") {
    const rec = amt as Record<string, number>;
    for (let k = 0; k < BODY_SCALE_KEYS.length; k++) {
      if ((rec[BODY_SCALE_KEYS[k]] ?? 0) > 0) count++;
    }
  }
  if (n.scales) {
    for (const pName of Object.keys(n.scales)) {
      const terms = n.scales[pName];
      if (!terms) continue;
      for (const sk of Object.keys(terms) as BodyScaleKey[]) {
        if ((terms[sk] ?? 0) > 0) count++;
      }
    }
  }
  return count;
}

/** Counts body-stat scaling parts on one compiled Program (non-zero body-stat Amount parts + `node.scales` entries). */
export function countProgramScaleParts(nodes: readonly CNode[]): number {
  let count = 0;
  for (let i = 0; i < nodes.length; i++) count += countNodeScaleParts(nodes[i]);
  return count;
}

// ---- Scalable numeric parameters & natural caps -----------------------------------------------------------------

/** Largest sensible change per stat for st.buff, st.debuff, and frm.stance (matches blocks/def.ts; compute is Augment-only). */
export const BUFF_STAT_CAP: Record<string, number> = {
  weaponPower: 1000,
  plating: 500,
  firewall: 500,
  fireRate: 3,
  regen: 100,
};

const NON_SCALABLE_CATEGORIES = new Set(["root", "charges", "source", "cost", "recast", "stage", "trigger", "condition"]);

/** Specific numeric parameters that are structural counts, drawbacks, delays, or caps rather than valued effect magnitudes. */
const NON_SCALABLE_PARAMS = new Set([
  "del.delay.seconds",
  "del.delay.repeat",
  "del.delay.interval",
  "del.circle.delay",
  "del.chain.delay",
  "del.chain.jumps",
  "del.split.count",
  "del.split.speed",
  "del.target_enemy.speed",
  "del.attack.count",
  "hit.pierce.max",
  "hit.bounce.bounces",
  "hit.stick.delay",
  "dmg.direct.pctCap",
  "dmg.dot.pctCap",
  "dmg.dot.interval",
  "cc.stun.perMetre",
  "cc.stun.maxSeconds",
  "cc.knockback.speed",
  "cc.pull.gap",
  "cc.pull.speed",
  "cc.tether.seconds",
  "def.heal.seconds",
  "def.revive.delay",
  "def.evasion.hits",
  "def.spell_shield.charges",
  "st.buff.perStack",
  "st.debuff.perStack",
  "frm.stance.tradeAmount",
  "stk.stack.add",
  "stk.stack.max",
  "stk.stack.threshold",
  "cd.reset.charges",
  "vis.camouflage.detectRadius",
  "vis.remote_view.maxActive",
  "wld.trap.arm",
  "wld.trap.revealRange",
  "wld.trap.maxActive",
  "wld.sensor.count",
  "wld.sensor.orbitSeconds",
  "wld.turret.maxActive",
  "wld.pet.maxActive",
  "wld.clone.damageTakenMul",
  "wld.zone.interval",
  "ter.brush.maxActive",
]);

const ZERO_IS_INDESTRUCTIBLE = new Set([
  "def.projectile_block.integrity",
  "wld.trap.integrity",
  "wld.wall.integrity",
  "wld.enclosure.integrity",
]);

const HELD_SECONDS_SET = new Set([
  "st.buff",
  "st.debuff",
  "st.boost",
  "st.heal_reduction",
  "vis.camouflage",
  "def.lifesteal",
  "def.spell_shield",
  "def.damage_reduction",
  "def.evasion",
  "cc.slow",
  "cc.ground",
  "mob.haste",
  "mob.terrain_pass",
  "frm.stance",
  "stk.stack",
  "wld.zone",
]);

const CAST_RANGE_BLOCKS = new Set([
  "del.circle",
  "wld.trap",
  "def.projectile_block",
  "vis.remote_view",
  "wld.turret",
  "wld.wall",
  "wld.enclosure",
  "wld.pickup",
  "wld.smoke",
  "ter.brush",
  "cc.time_stop",
]);

const PROTECTED_DURATION_BLOCKS = new Set([
  "def.invulnerable",
  "def.stasis",
  "def.untargetable",
  "def.health_floor",
  "def.damage_reduction",
  "def.revive",
  "def.cc_immune",
  "vis.stealth",
  "vis.true_sight",
]);

/** Natural upper cap for a numeric parameter, respecting per-stat caps on st.buff, st.debuff, and frm.stance. */
export function numericParamCap(blockId: string, key: string, ps: Extract<ParamSpec, { kind: "number" }>, p: Record<string, unknown>): number {
  if ((blockId === "st.buff" || blockId === "st.debuff") && key === "amount" && typeof p.stat === "string") {
    return BUFF_STAT_CAP[p.stat] ?? ps.max;
  }
  if (blockId === "frm.stance" && key === "gainAmount" && typeof p.gainStat === "string") {
    return BUFF_STAT_CAP[p.gainStat] ?? ps.max;
  }
  return ps.max;
}

/**
 * Hard upper bound on a scaled numeric parameter relative to its purchased base value (invariant: Scaling).
 * Protected/control durations cap at 1.75x base; percentages/shares/thresholds at 1.8x base; control displacements
 * at 2.0x base; all other valued durations, sizes, ranges, speeds, and buff amounts at 2.5x base.
 */
export function scaledParamCap(
  blockId: string,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  p: Record<string, unknown>,
  baseOverride?: number,
): number {
  const nat = numericParamCap(blockId, key, ps, p);
  const base = baseOverride !== undefined ? baseOverride : typeof p[key] === "number" ? (p[key] as number) : (ps.def ?? ps.min);
  if (base <= 0) return Math.min(nat, Math.max(ps.min, 0));
  let mul = 2.5;
  if (key === "seconds" || ps.unit === "s") {
    mul = blockId.startsWith("cc.") || PROTECTED_DURATION_BLOCKS.has(blockId) ? 1.75 : 2.5;
  } else if (key === "pct" || key === "threshold" || key === "falloff" || ps.unit === "share") {
    mul = 1.8;
  } else if ((blockId === "cc.pull" || blockId === "cc.knockback") && key === "distance") {
    mul = 2.0;
  } else if (blockId === "mob.grapple" && key === "range") {
    mul = 2.0;
  }
  return Math.min(nat, Math.max(ps.min, base * mul));
}

/** True if parameter `key` of `blockId` supports universal stat scaling via `node.scale[key]`. */
export function isScalableNumberParam(
  blockId: string,
  category: string,
  key: string,
  ps: ParamSpec,
  p: Record<string, unknown>,
  atCast: boolean,
  inHeld: boolean,
): boolean {
  if (ps.kind !== "number") return false;
  if (NON_SCALABLE_CATEGORIES.has(category)) return false;
  if (ps.integer && !(blockId === "del.cone" && key === "angle")) return false;
  const full = `${blockId}.${key}`;
  if (NON_SCALABLE_PARAMS.has(full)) return false;
  const base = typeof p[key] === "number" ? (p[key] as number) : (ps.def ?? ps.min);
  if (ZERO_IS_INDESTRUCTIBLE.has(full) && base === 0) return false;
  if (base <= 0) return false;
  if (key === "seconds" && inHeld && HELD_SECONDS_SET.has(blockId)) return false;
  if (blockId === "stk.stack" && key === "seconds" && p.op === "consume") return false;
  if (blockId === "hit.pierce" && key === "falloff" && (typeof p.max === "number" ? (p.max as number) : 5) <= 1) return false;
  if ((blockId === "dmg.direct" || blockId === "dmg.dot") && key === "pct" && (p.pctOf ?? "none") === "none") return false;
  if (key === "range" && CAST_RANGE_BLOCKS.has(blockId)) {
    if (!atCast) return false;
    if (blockId === "def.projectile_block" && p.follow === true) return false;
  }
  return true;
}

/** Legal upper bound for a scaling coefficient on a numeric parameter (bounded by the relative scaling cap). */
export function scaleCoeffMax(blockId: string, key: string, ps: Extract<ParamSpec, { kind: "number" }>, statKey: BodyScaleKey, p: Record<string, unknown>): number {
  const cap = scaledParamCap(blockId, key, ps, p);
  const ref = BODY_SCALE_MAP[statKey].ref;
  const raw = (cap * 2) / Math.max(0.1, ref);
  return Math.max(0.01, Math.round(raw * 1000000) / 1000000);
}

/** Evaluates one numeric parameter with its scaling terms against `read(statKey)` and clamps to `[ps.min, scaledParamCap]`. */
export function evalScaledParam(
  blockId: string,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  p: Record<string, unknown>,
  terms: Partial<Record<BodyScaleKey, number>> | undefined,
  read: (statKey: BodyScaleKey) => number,
): number {
  const base = typeof p[key] === "number" ? (p[key] as number) : (ps.def ?? ps.min);
  if (!terms) return base;
  let total = base;
  for (const statKey of Object.keys(terms) as BodyScaleKey[]) {
    const c = terms[statKey];
    if (c !== undefined && c > 0) total += c * Math.max(0, read(statKey));
  }
  const cap = scaledParamCap(blockId, key, ps, p, base);
  let clamped = Math.min(cap, Math.max(ps.min, total));
  if (ps.integer) clamped = Math.round(clamped);
  return clamped;
}

/** Returns a shallow node copy with scaled numeric parameters resolved strictly against purchased base stats. */
export function resolveScaledNodeForEntity(n: CNode, owner: Entity, tickRate: number): CNode {
  const scales = n.scales;
  if (!scales) return n;
  const nextP: Record<string, unknown> = { ...n.p };
  for (const key of Object.keys(scales)) {
    const ps = n.spec.params[key];
    if (!ps || ps.kind !== "number") continue;
    nextP[key] = evalScaledParam(n.block, key, ps, n.p, scales[key], (k) => readEntityStat(owner, k, tickRate));
  }
  return { ...n, p: nextP };
}

/** Effective stat value used in pricing when a stat starts at 0 at Lv 0 (keeps scaling steps strictly monotonic from Lv 0). */
export function pricingStatValue(stats: Standing, rules: Rules, key: BodyScaleKey): number {
  const val = readStandingStat(stats, key);
  if (val > 0) return val;
  const aug = rules.augments[BODY_SCALE_MAP[key].augmentId];
  return aug ? 0.5 * aug.perLevel : 0;
}

/** Normalized scaling-potential weight of all scaling terms on one node (strictly positive & linear in every coefficient). */
export function nodeScalePotential(n: CNode): number {
  const scales = n.scales;
  if (!scales) return 0;
  let sum = 0;
  for (const key of Object.keys(scales)) {
    const ps = n.spec.params[key];
    if (!ps || ps.kind !== "number") continue;
    const cap = scaledParamCap(n.block, key, ps, n.p);
    const span = Math.max(1e-6, cap - ps.min);
    const terms = scales[key];
    if (!terms) continue;
    for (const sk of Object.keys(terms) as BodyScaleKey[]) {
      const c = terms[sk];
      if (c !== undefined && c > 0) sum += (c * BODY_SCALE_MAP[sk].ref) / span;
    }
  }
  return sum;
}

/** Normalized scaling-potential weight for the 18 non-classic body stat keys on an Amount (leaves classic 5 keys untouched). */
export function amountScalePotential(a: Amount, max: number): number {
  let sum = 0;
  const norm = Math.max(50, Math.min(500, max * 0.1));
  for (let i = 0; i < BODY_SCALE_STATS.length; i++) {
    const s = BODY_SCALE_STATS[i];
    if (s.classic) continue;
    const c = a[s.key];
    if (c > 0) sum += (c * s.ref) / norm;
  }
  return sum;
}

/** Returns a shallow node copy with scaled numeric parameters resolved for pricing against `stats`. */
export function resolveScaledNodeForPricing(n: CNode, stats: Standing, rules: Rules): CNode {
  const scales = n.scales;
  if (!scales) return n;
  const nextP: Record<string, unknown> = { ...n.p };
  for (const key of Object.keys(scales)) {
    const ps = n.spec.params[key];
    if (!ps || ps.kind !== "number") continue;
    nextP[key] = evalScaledParam(n.block, key, ps, n.p, scales[key], (k) => pricingStatValue(stats, rules, k));
  }
  return { ...n, p: nextP };
}
