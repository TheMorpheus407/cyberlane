// Converts balance data (metres, seconds) into the tick-based numbers the simulation runs on.
import type { AttackData, AugmentData, BalanceData, DamageType, DroneType, LifestealRatesData, ObjectiveUnitData, ProgramSettings, StructureKind, WaveRulesData } from "./data.ts";

/** The wave rules with every variant off: the rules as they are without the block in content/balance.json. */
export const WAVE_RULES_OFF: WaveRulesData = {
  programDroneDamageFactor: 1,
  areaDroneHits: 0,
  structureSplashRadius: 0,
  structureSplashShare: 1,
  reinforceFrontShare: 0,
  reinforceDrones: {},
  droneStructureDamageFactor: 1,
  droneOperativeDamageFactor: 1,
  loneStructureCooldownFactor: 1,
  guardRange: 12,
};

export interface AttackRules {
  damage: number;
  type: DamageType;
  range: number;
  /** Ticks between two attacks. */
  cooldown: number;
  /** Attacks per second as written in the data; buffs and Augments add to this before it becomes ticks. */
  aps: number;
  /** Metres per tick; 0 = the hit lands in the tick of the attack. */
  projSpeed: number;
}

export interface UnitRules {
  maxHp: number;
  radius: number;
  plating: number;
  firewall: number;
  /** Metres per tick. */
  speed: number;
  vision: number;
  /** Integrity per tick. */
  regen: number;
  attack: AttackRules;
}

export interface DroneRules extends UnitRules {
  prefersStructures: boolean;
  reward: number;
}

export interface StructureRules extends UnitRules {
  credits: number;
}

export interface CampRules extends UnitRules {
  count: number;
  credits: number;
  /** Ticks until the camp returns after it was cleared. */
  respawn: number;
}

/** The Relay in ticks (M5). */
export interface RelayRules {
  on: boolean;
  first: number;
  captureRadius: number;
  captureTicks: number;
  lockTicks: number;
  incomePerSecond: number;
  visionTags: string[];
}

/** The Wrecker in ticks (M5). */
export interface WreckerRules {
  on: boolean;
  firstSpawn: number;
  respawn: number;
  leash: number;
  resetRegenPerTick: number;
  retarget: number;
  teamCredits: number;
  neutral: UnitRules;
  joinDelay: number;
  mech: UnitRules;
  mechReward: number;
}

export interface Rules {
  tickRate: number;
  mitigationBase: number;
  operative: UnitRules;
  /** Unmodified attack rate of an Operative, for the fire-rate Augment. */
  operativeAttacksPerSecond: number;
  operativeSpeedPerSecond: number;
  /** Resources and the scaling stat of the regulation Operative. Regeneration is per tick. */
  operativeCompute: number;
  /** Critical strike damage multiplier on Operative basic attacks (default 1.75). */
  critMultiplier: number;
  /** Ticks an Operative stays visible through cover after it attacks or casts (spec v3 section 7, concealment). */
  revealAfterActTicks: number;
  /** Body-stat lifesteal effectiveness rates by source kind and against Drones. */
  lifesteal: LifestealRatesData;
  bandwidth: { max: number; regen: number };
  energy: { max: number; regen: number };
  programs: ProgramSettings;
  /** Definitions of the Programs every Operative holds without buying them (the Uplink, if its switch is on). */
  innate: unknown[];
  /** Rule variants for wave clearing; every one is off unless content/balance.json switches it on. */
  waves: WaveRulesData;
  /** Extra Drones of a reinforced wave, in a fixed order. */
  reinforce: { type: DroneType; count: number }[];
  drones: {
    waveInterval: number;
    firstWave: number;
    siegeEvery: number;
    acquisition: number;
    growthPerMinute: number;
    /** Wave composition in a fixed order. */
    wave: { type: DroneType; count: number }[];
    types: Record<DroneType, DroneRules>;
  };
  structures: Record<StructureKind, StructureRules>;
  gate: { downTicks: number; returnFraction: number; reinforcementSiege: number };
  coreAllGatesDownRateFactor: number;
  credits: {
    start: number;
    passivePerSecond: number;
    denyShare: number;
    denyRange: number;
    kill: number;
    assistShared: number;
    assistWindow: number;
    sellRefund: number;
    usedProgramLockTicks: number;
  };
  respawn: { base: number; perMinute: number; max: number };
  /** Fraction of maximum Integrity per tick. */
  baseRegenPerTick: number;
  /** The sortie out of the own base: share of extra speed and how many ticks it lasts; 0 ticks = off. */
  sortie: { haste: number; ticks: number };
  /** Standing guard of an Operative without an order (systems/orders.ts): the leash in metres (0 = off) and its two times in ticks. */
  guard: { leash: number; answerTicks: number; pauseTicks: number };
  augments: Record<string, AugmentData>;
  /** Augment ids in a fixed (sorted) order. */
  augmentIds: string[];
  camps: {
    firstSpawn: number;
    respawn: number;
    leash: number;
    resetRegenPerTick: number;
    pickupTicks: number;
    types: Record<string, CampRules>;
  };
  /** Buff name to its length in ticks; only buffs that are implemented. */
  buffTicks: Record<string, number>;
  relay: RelayRules;
  wrecker: WreckerRules;
}

/** Whole ticks between attacks for a rate in attacks per second; at least one tick. */
export function cooldownTicks(tickRate: number, attacksPerSecond: number): number {
  return Math.max(1, Math.round(tickRate / attacksPerSecond));
}

function attackRules(tickRate: number, a: AttackData): AttackRules {
  return {
    damage: a.damage,
    type: a.type,
    range: a.range,
    cooldown: cooldownTicks(tickRate, a.attacksPerSecond),
    aps: a.attacksPerSecond,
    projSpeed: a.projectileSpeed / tickRate,
  };
}

// Returns a copy of `base` with `patch` laid over it: objects merge key by key, everything else is replaced.
// Used for the per-mode balance overrides. Keys that the base does not have are rejected, to catch typos.
export function mergeBalance<T>(base: T, patch: unknown, path = "balance"): T {
  if (patch === undefined) return base;
  const isObject = (v: unknown): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v);
  if (!isObject(base) || !isObject(patch)) return patch as T;
  const out: Record<string, unknown> = { ...base };
  for (const key of Object.keys(patch).sort()) {
    if (!Object.prototype.hasOwnProperty.call(base, key)) throw new Error(`override of unknown value ${path}.${key}`);
    out[key] = mergeBalance(base[key], patch[key], `${path}.${key}`);
  }
  return out as T;
}

export function compileRules(b: BalanceData): Rules {
  const hz = b.tickRate;
  const ticks = (seconds: number): number => Math.round(seconds * hz);
  const droneType = (t: DroneType): DroneRules => {
    const d = b.drones.types[t];
    return {
      maxHp: d.integrity,
      radius: d.radius,
      plating: d.plating,
      firewall: d.firewall,
      speed: b.drones.moveSpeed / hz,
      vision: b.drones.visionRange,
      regen: 0,
      attack: attackRules(hz, d.attack),
      prefersStructures: d.prefersStructures,
      reward: d.lastHitCredits,
    };
  };
  const structure = (k: StructureKind): StructureRules => {
    const s = b.structures[k];
    return {
      maxHp: s.integrity,
      radius: s.radius,
      plating: s.plating,
      firewall: s.firewall,
      speed: 0,
      vision: b.structures.visionRange,
      regen: 0,
      attack: attackRules(hz, s.attack),
      credits: s.credits,
    };
  };
  const campTypes: Record<string, CampRules> = {};
  for (const id of Object.keys(b.camps.types).sort()) {
    const c = b.camps.types[id];
    campTypes[id] = {
      maxHp: c.integrity,
      radius: c.radius,
      plating: c.plating,
      firewall: c.firewall,
      speed: c.moveSpeed / hz,
      vision: 0,
      regen: 0,
      attack: attackRules(hz, c.attack),
      count: c.count,
      credits: c.credits,
      respawn: ticks(c.respawnSeconds ?? b.camps.respawnSeconds),
    };
  }
  const unit = (u: ObjectiveUnitData, vision: number): UnitRules => ({
    maxHp: u.integrity,
    radius: u.radius,
    plating: u.plating,
    firewall: u.firewall,
    speed: u.moveSpeed / hz,
    vision,
    regen: 0,
    attack: attackRules(hz, u.attack),
  });
  const buffTicks: Record<string, number> = {};
  for (const id of Object.keys(b.buffs).sort()) {
    if (b.buffs[id].implemented) buffTicks[id] = ticks(b.buffs[id].durationSeconds);
  }
  const relay = b.objectives.relay;
  const wrecker = b.objectives.wrecker;
  const waves: WaveRulesData = { ...WAVE_RULES_OFF, ...(b.waveRules ?? {}) };
  waves.reinforceDrones = { ...waves.reinforceDrones };
  const reinforce: { type: DroneType; count: number }[] = [];
  for (const t of ["melee", "ranged", "siege"] as DroneType[]) {
    const count = waves.reinforceDrones[t] ?? 0;
    if (count > 0) reinforce.push({ type: t, count });
  }
  const wave: { type: DroneType; count: number }[] = [];
  for (const t of ["melee", "ranged", "siege"] as DroneType[]) {
    const count = b.drones.wave[t] ?? 0;
    if (count > 0) wave.push({ type: t, count });
  }
  return {
    tickRate: hz,
    mitigationBase: b.mitigation.base,
    operative: {
      maxHp: b.operative.integrity,
      radius: b.operative.radius,
      plating: b.operative.plating,
      firewall: b.operative.firewall,
      speed: b.operative.moveSpeed / hz,
      vision: b.operative.visionRange,
      regen: b.operative.regenPerSecond / hz,
      attack: attackRules(hz, b.operative.attack),
    },
    operativeAttacksPerSecond: b.operative.attack.attacksPerSecond,
    operativeSpeedPerSecond: b.operative.moveSpeed,
    operativeCompute: b.operative.compute,
    critMultiplier: b.operative.critMultiplier ?? 1.75,
    revealAfterActTicks: Math.round((b.operative.revealAfterActSeconds ?? 2) * hz),
    lifesteal: {
      basicAttack: b.operative.lifesteal?.basicAttack ?? 1,
      program: b.operative.lifesteal?.program ?? 0.5,
      daemon: b.operative.lifesteal?.daemon ?? 0.5,
      dot: b.operative.lifesteal?.dot ?? 0.33,
      droneFactor: b.operative.lifesteal?.droneFactor ?? 0.5,
    },
    bandwidth: { max: b.operative.bandwidth, regen: b.operative.bandwidthRegenPerSecond / hz },
    energy: { max: b.operative.energy, regen: b.operative.energyRegenPerSecond / hz },
    programs: b.programs,
    innate: b.innateUplink !== undefined && b.innateUplink.enabled ? [b.innateUplink.definition] : [],
    waves,
    reinforce,
    drones: {
      waveInterval: ticks(b.drones.waveIntervalSeconds),
      firstWave: ticks(b.drones.firstWaveSeconds),
      siegeEvery: b.drones.siegeEveryNthWave,
      acquisition: b.drones.acquisitionRange,
      growthPerMinute: b.drones.growthPerMinute ?? 0,
      wave,
      types: { melee: droneType("melee"), ranged: droneType("ranged"), siege: droneType("siege") },
    },
    structures: {
      outer: structure("outer"),
      middle: structure("middle"),
      gate: structure("gate"),
      core: structure("core"),
    },
    gate: {
      downTicks: ticks(b.structures.gate.downSeconds),
      returnFraction: b.structures.gate.returnIntegrityFraction,
      reinforcementSiege: b.structures.gate.reinforcementSiegeDrones,
    },
    coreAllGatesDownRateFactor: b.structures.core.allGatesDownAttackRateFactor,
    credits: {
      start: b.credits.start,
      passivePerSecond: b.credits.passivePerSecond,
      denyShare: b.credits.denyShare,
      denyRange: b.credits.denyRewardRange,
      kill: b.credits.kill,
      assistShared: b.credits.assistShared,
      assistWindow: ticks(b.credits.assistWindowSeconds),
      sellRefund: Math.max(0, Math.min(1, b.credits.sellRefund ?? 1)),
      usedProgramLockTicks: Math.max(0, ticks(b.credits.usedProgramLockSeconds ?? 0)),
    },
    respawn: {
      base: ticks(b.respawn.baseSeconds),
      perMinute: ticks(b.respawn.perMinuteSeconds),
      max: ticks(b.respawn.maxSeconds),
    },
    baseRegenPerTick: b.base.regenFractionPerSecond / hz,
    sortie: { haste: b.base.sortie?.haste ?? 0, ticks: ticks(b.base.sortie?.seconds ?? 0) },
    guard: {
      leash: b.operative.guard?.leash ?? 0,
      answerTicks: ticks(b.operative.guard?.answerSeconds ?? 0),
      pauseTicks: ticks(b.operative.guard?.pauseSeconds ?? 0),
    },
    augments: b.augments,
    augmentIds: Object.keys(b.augments).sort(),
    camps: {
      firstSpawn: ticks(b.camps.firstSpawnSeconds),
      respawn: ticks(b.camps.respawnSeconds),
      leash: b.camps.leashRange,
      resetRegenPerTick: b.camps.resetRegenFractionPerSecond / hz,
      pickupTicks: ticks(b.camps.pickupSeconds),
      types: campTypes,
    },
    buffTicks,
    relay: {
      on: relay.implemented,
      first: ticks(relay.firstSeconds),
      captureRadius: relay.captureRadius,
      captureTicks: Math.max(1, ticks(relay.captureSeconds)),
      lockTicks: ticks(relay.lockSeconds),
      incomePerSecond: relay.incomePerSecond,
      visionTags: relay.visionTags.slice(),
    },
    wrecker: {
      on: wrecker.implemented,
      firstSpawn: ticks(wrecker.firstSpawnSeconds),
      respawn: ticks(wrecker.respawnSeconds),
      leash: wrecker.leashRange,
      resetRegenPerTick: wrecker.resetRegenFractionPerSecond / hz,
      retarget: Math.max(1, ticks(wrecker.retargetSeconds)),
      teamCredits: wrecker.teamCredits,
      neutral: unit(wrecker.neutral, 0),
      joinDelay: ticks(wrecker.joinDelaySeconds),
      mech: unit(wrecker.mech, wrecker.mech.visionRange),
      mechReward: wrecker.mech.killCredits,
    },
  };
}
