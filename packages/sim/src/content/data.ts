// Shapes of the JSON files in content/. Units here are metres and seconds; rules.ts converts them to ticks.

export type TeamName = "A" | "B";
export type DamageType = "kinetic" | "tech" | "override";
export type StructureKind = "outer" | "middle" | "gate" | "core";
export type DroneType = "melee" | "ranged" | "siege";

export interface Point {
  x: number;
  y: number;
}

export interface CapsuleShape {
  shape: "capsule";
  tag: string;
  ax: number;
  ay: number;
  bx: number;
  by: number;
  r: number;
}

export interface DiscShape {
  shape: "disc";
  tag: string;
  x: number;
  y: number;
  r: number;
}

export type WalkShape = CapsuleShape | DiscShape;

/** The home area of a base: where its Operatives heal fast, shop and arm the sortie. */
export interface MapBaseHome {
  x: number;
  y: number;
  r: number;
}

export interface MapBase {
  team: TeamName;
  /** The plaza: the base's walkable disc, as the world draws it. */
  x: number;
  y: number;
  r: number;
  /** Left out, the whole plaza is the home area (test maps). On the played maps it lies behind the Core. */
  home?: MapBaseHome;
  spawns: Point[];
}

export interface MapLane {
  id: string;
  /** From team A's base to team B's base. */
  waypoints: Point[];
  /**
   * The Drones' way along the lane, from team A's end to team B's, where it is not the drawn lane's own waypoints:
   * on Backstreet the Cores stand on the lane's axis, and the Drones start and end in front of them.
   */
  route?: Point[];
}

export interface MapStructure {
  id: string;
  team: TeamName;
  lane: string | null;
  kind: StructureKind;
  x: number;
  y: number;
}

export interface MapCamp {
  id: string;
  type: string;
  side: TeamName;
  half: string;
  buff: string | null;
  x: number;
  y: number;
}

export interface MapObjective {
  id: string;
  type: string;
  x: number;
  y: number;
}

export interface MapCover {
  id: number;
  x: number;
  y: number;
  w: number;
  h: number;
}

export interface MapData {
  id: string;
  name: string;
  layout: string;
  metresPerPixel: number;
  width: number;
  height: number;
  walkable: WalkShape[];
  bases: MapBase[];
  lanes: MapLane[];
  structures: MapStructure[];
  camps: MapCamp[];
  objectives: MapObjective[];
  cover: MapCover[];
}

export interface AttackData {
  damage: number;
  type: DamageType;
  range: number;
  attacksPerSecond: number;
  /** Metres per second; 0 means the hit lands in the tick of the attack. */
  projectileSpeed: number;
}

export interface DroneTypeData {
  integrity: number;
  radius: number;
  plating: number;
  firewall: number;
  prefersStructures: boolean;
  lastHitCredits: number;
  attack: AttackData;
}

export interface StructureData {
  integrity: number;
  radius: number;
  plating: number;
  firewall: number;
  credits: number;
  attack: AttackData;
}

export interface GateData extends StructureData {
  downSeconds: number;
  returnIntegrityFraction: number;
  reinforcementSiegeDrones: number;
}

export interface CoreData extends StructureData {
  allGatesDownAttackRateFactor: number;
}

export type AugmentStat =
  | "attackDamage"
  | "integrity"
  | "regen"
  | "plating"
  | "firewall"
  | "radius"
  | "resilience"
  | "attacksPerSecond"
  | "attackRange"
  | "projectileSpeed"
  | "critChance"
  | "lifesteal"
  | "kineticPen"
  | "techPen"
  | "healPower"
  | "moveSpeed"
  | "visionRange"
  | "compute"
  | "bandwidth"
  | "bandwidthRegen"
  | "energy"
  | "energyRegen"
  | "rechargeHaste";

export interface LifestealRatesData {
  basicAttack: number;
  program: number;
  daemon: number;
  dot: number;
  droneFactor: number;
}

/**
 * One purchasable stat step. Augments carry no price of their own: the price of a build is P(E) over the whole
 * build (pricing/price.ts), in which every stat has its term.
 */
export interface AugmentData {
  stat: AugmentStat;
  perLevel: number;
  /** Resource Augments (bandwidth, energy): regeneration per second gained per level. */
  regenPerLevel?: number;
  /** Physical chassis Augment (chassis): maximum Integrity gained per level alongside hit radius. */
  integrityPerLevel?: number;
  /**
   * The reference level: the range the balance was measured on, up to which a level always gives its full
   * step. It is no cap; what levels beyond it are worth is in statLimits.ts.
   */
  maxLevel: number;
}

/** Engineering limits and shared numbers of the Program runtime. */
export interface ProgramSettings {
  /** Program damage against structures is multiplied by this (v2 section 38). */
  structureDamageFactor: number;
  maxProgramsPerBuild: number;
  maxNodesPerProgram: number;
  /** Largest number of effect resolutions one activation may expand to (server safety, v2 section 32). */
  expansionLimit: number;
  /**
   * Control fatigue (docs/design/programs.md, chapter 9): a stun or knock-up on an Operative that is still held,
   * or was released less than `controlFatigueSeconds` ago, lasts `controlFatigueFactor` times as long as the
   * one before it. Left out or 0 seconds, the rule is off.
   */
  controlFatigueSeconds?: number;
  controlFatigueFactor?: number;
}

/**
 * Rule variants for the case "a cleared wave pushes the lane" (balance round 1). Every one of them is
 * a switch: with the values marked "off" the rules are exactly those without the block.
 */
export interface WaveRulesData {
  /** Program damage on Drones is multiplied by this, like `structureDamageFactor` on structures. Off: 1. */
  programDroneDamageFactor: number;
  /**
   * One hit of an area (a circle, a nova, a cone, a line area, a pulse of a zone) deals at most this many Drones'
   * worth of its damage to Drones: if it touches more, they share that amount equally. 1 = the damage is split
   * among the Drones touched. Off: 0.
   */
  areaDroneHits: number;
  /**
   * A structure's shot that hits a Drone also damages the other enemy Drones within this many metres of it, for
   * `structureSplashShare` of its damage. Off: radius 0.
   */
  structureSplashRadius: number;
  structureSplashShare: number;
  /**
   * Reinforcement for the side that is pushed back: when a wave is created and an enemy Drone of the lane stands
   * further than this share of the lane's length from its own end (0.5 is the middle), the team's wave on that
   * lane comes with the extra Drones of `reinforceDrones`. Off: 0.
   */
  reinforceFrontShare: number;
  reinforceDrones: Record<string, number>;
  /** Damage of Drones on structures is multiplied by this. Off: 1. */
  droneStructureDamageFactor: number;
  /**
   * Damage of lane Drones on Operatives is multiplied by this (balance round 3: in play, Drones
   * felt too strong against Operatives). Drones against Drones and against structures keep their damage. Off: 1;
   * optional, so that patches and fixtures written before it stay valid.
   */
  droneOperativeDamageFactor?: number;
  /**
   * A structure that faces a wave alone fires faster: while no Drone of its own team stands within `guardRange`
   * metres of it (centre to edge), the time between two of its shots at Drones is multiplied by this (0.5 = twice
   * as fast). Its shots at Operatives keep their rate. Off: 1.
   */
  loneStructureCooldownFactor: number;
  guardRange: number;
}

/** The Program every Operative owns without buying it; `definition` is a Program definition (programs/types.ts). */
export interface InnateUplinkData {
  enabled: boolean;
  definition: unknown;
}

/** One coefficient of content/pricing.json with its rationale and whether it is a provisional first estimate. */
export interface PricingCoefficient {
  value: number;
  why: string;
  /** True for new-mechanic coefficients set by first estimate and not yet fitted by a balancing round. */
  provisional?: boolean;
}

/** content/pricing.json: every coefficient of P(E) with its one-line reason. */
export interface PricingData {
  version: number;
  coefficients: Record<string, PricingCoefficient>;
}

export interface CampTypeData {
  count: number;
  /** Seconds until this camp returns after it was cleared; left out, `camps.respawnSeconds`. */
  respawnSeconds?: number;
  integrity: number;
  radius: number;
  moveSpeed: number;
  plating: number;
  firewall: number;
  credits: number;
  attack: AttackData;
}

/**
 * A buff of a neutral camp (M5). Its whole effect is a list of Program definitions that the holder is granted for
 * the duration: the same blocks, runtime and statuses as purchased Programs, outside the build and without a price.
 * Besides the public vocabulary they may use the rule-only blocks of programs/blocks/obj.ts.
 */
export interface BuffData {
  implemented: boolean;
  note: string;
  /** Seconds the buff lasts from the moment a fresh pickup is collected. */
  durationSeconds: number;
  /** Granted while the buff is held. Ids are lower-case like every Program id. */
  programs: unknown[];
}

/** Unit numbers shared by the Wrecker in its pit and the mech on a lane. */
export interface ObjectiveUnitData {
  integrity: number;
  radius: number;
  moveSpeed: number;
  plating: number;
  firewall: number;
  attack: AttackData;
}

/** The Relay: held by standing at it; while held it gives sight of the trench and Credits (M5). */
export interface RelayData {
  implemented: boolean;
  note: string;
  radius: number;
  /** Match time from which it can be captured. */
  firstSeconds: number;
  /** Metres around the mast (centre to centre) within which an Operative counts. */
  captureRadius: number;
  /** Seconds a team must stand there, uncontested, to take it. */
  captureSeconds: number;
  /** Seconds after a capture during which it cannot be taken. */
  lockSeconds: number;
  /** Credits per second to every member of the holding team. */
  incomePerSecond: number;
  /** Tags of the map's walkable shapes the holder sees (the trench and its pits). */
  visionTags: string[];
}

/** The Wrecker: a neutral machine in its pit; the team that destroys it gets a mech on a lane (M5). */
export interface WreckerData {
  implemented: boolean;
  note: string;
  firstSpawnSeconds: number;
  /** Seconds after it was taken until the neutral machine stands in its pit again. */
  respawnSeconds: number;
  leashRange: number;
  /** Fraction of its Integrity it recovers per second while nobody fights it. */
  resetRegenFractionPerSecond: number;
  /** Seconds between two looks for the attacker with the most Integrity. */
  retargetSeconds: number;
  /** Credits to every member of the team that took it. */
  teamCredits: number;
  neutral: ObjectiveUnitData;
  /** Seconds between the take and the mech setting off from the pit. */
  joinDelaySeconds: number;
  mech: ObjectiveUnitData & { visionRange: number; killCredits: number };
}

export interface BalanceData {
  version: number;
  tickRate: number;
  mitigation: { base: number };
  operative: {
    integrity: number;
    regenPerSecond: number;
    moveSpeed: number;
    radius: number;
    visionRange: number;
    plating: number;
    firewall: number;
    /** Scaling stat of Programs (v2 section 8). */
    compute: number;
    bandwidth: number;
    bandwidthRegenPerSecond: number;
    energy: number;
    energyRegenPerSecond: number;
    /** Basic-attack critical strike damage multiplier (default 1.75). */
    critMultiplier?: number;
    /** Seconds an Operative stays visible through cover after it attacks or casts (default 2). */
    revealAfterActSeconds?: number;
    /**
     * Standing guard (systems/orders.ts): an Operative without an order attacks enemies in attack range and answers
     * whoever damages it. It goes at most `leash` metres from its place for that, answers an attacker for
     * `answerSeconds`, and takes nothing by itself for `pauseSeconds` after a gap closer of its own. Absent or a
     * leash of 0: off, and an Operative without an order does nothing.
     */
    guard?: { leash: number; answerSeconds: number; pauseSeconds: number };
    /** Body-stat lifesteal effectiveness by damage source and against Drones. */
    lifesteal?: LifestealRatesData;
    attack: AttackData;
  };
  programs: ProgramSettings;
  /**
   * The Uplink as part of every Operative (balance round 2, a switch): with `enabled` every Operative holds the
   * Program `definition` from the first tick. It is not part of the price P(E), cannot be sold or replaced, and
   * its id is reserved. Left out or not enabled, the Uplink is a Program like any other that a build has to buy.
   */
  innateUplink?: InnateUplinkData;
  /** Optional rule variants for wave clearing; left out, all of them are off. */
  waveRules?: WaveRulesData;
  drones: {
    waveIntervalSeconds: number;
    firstWaveSeconds: number;
    siegeEveryNthWave: number;
    moveSpeed: number;
    acquisitionRange: number;
    visionRange: number;
    /** Optional symmetric escalation: Integrity and damage of new Drones grow by this fraction per minute. */
    growthPerMinute?: number;
    wave: Record<string, number>;
    types: Record<DroneType, DroneTypeData>;
  };
  structures: {
    visionRange: number;
    outer: StructureData;
    middle: StructureData;
    gate: GateData;
    core: CoreData;
  };
  credits: {
    start: number;
    passivePerSecond: number;
    denyShare: number;
    denyRewardRange: number;
    kill: number;
    assistShared: number;
    assistWindowSeconds: number;
    /** Share of P(old) - P(new) paid back when committing a cheaper build (0 to 1, default 1). */
    sellRefund?: number;
    /** Optional seconds after casting or triggering a Program during which it remains reserved (default 0 = off). */
    usedProgramLockSeconds?: number;
  };
  respawn: { baseSeconds: number; perMinuteSeconds: number; maxSeconds: number };
  base: {
    regenFractionPerSecond: number;
    /**
     * The sortie: an Operative that leaves its base (after a respawn, a purchase, an Uplink) walks faster by
     * `haste` (1 = twice as fast) for `seconds`, until it takes damage. Absent or 0 seconds: off.
     */
    sortie?: { haste: number; seconds: number };
  };
  augments: Record<string, AugmentData>;
  camps: {
    firstSpawnSeconds: number;
    respawnSeconds: number;
    leashRange: number;
    resetRegenFractionPerSecond: number;
    pickupSeconds: number;
    types: Record<string, CampTypeData>;
  };
  buffs: Record<string, BuffData>;
  objectives: { relay: RelayData; wrecker: WreckerData };
}

export interface ModeData {
  maps: string[];
  teamSize: number;
  /** Length of a command window in ticks. */
  windowTicks: number;
  automation: string;
  // Optional patch on top of balance.json for this mode (same shape, any subset). Lets a mode set its own pace.
  balanceOverrides?: Record<string, unknown>;
  defaultBots?: { type: string; lane: string }[];
}
