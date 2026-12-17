// World state of the rules core. Everything mutable in a match hangs off `World`.
import type { DamageType } from "./content/data.ts";
import type { PathScratch } from "./world/pathfind.ts";
import type { SpatialIndex } from "./world/spatial.ts";
import type { SimEvent, ViewEvent } from "./systems/events.ts";
import type { CommandEnvelope } from "./systems/commands.ts";
import type { CastState, ChannelState, CompiledProgram, Exec, FxEvent, ProgObject, ProgramDef, ProgramState, Status } from "./programs/types.ts";
import type { UptimeBucket } from "./programs/uptime.ts";

export const TEAM_A = 0;
export const TEAM_B = 1;
export const TEAM_NEUTRAL = 2;
/** 0 = team A, 1 = team B, 2 = neutral. */
export type Team = 0 | 1 | 2;

export type EntityKind = "operative" | "drone" | "structure" | "neutral" | "projectile" | "pickup" | "zone" | "sensor";

// Control flags of a unit, derived from its statuses (programs/status.ts).
export const CC_STUN = 1;
export const CC_ROOT = 2;
export const CC_AIRBORNE = 4;
export const CC_TAUNT = 32;
export const CC_FEAR = 64;
export const CC_CHARM = 128;
export const CC_BLIND = 256;
export const CC_DISARM = 512;
export const CC_SLEEP = 1024;
export const CC_SUPPRESS = 2048;
export const CC_GROUND = 4096;
export const CC_POLYMORPH = 8192;
export const CC_BREAK = 16384;
/** Any of these keeps a unit from acting at all. */
export const CC_HARD = CC_STUN | CC_AIRBORNE | CC_SLEEP | CC_SUPPRESS;
/** Any of these stops basic attacks (taunt still forces attacks on the taunter). */
export const CC_NO_ATTACK = CC_HARD | CC_DISARM | CC_FEAR | CC_CHARM | CC_POLYMORPH;
/** Any of these prevents casting normal Programs. */
export const CC_NO_CAST = CC_HARD | CC_TAUNT | CC_FEAR | CC_CHARM | CC_POLYMORPH;
/** Forced-movement controls that override player orders. */
export const CC_FORCED = CC_TAUNT | CC_FEAR | CC_CHARM;

// Protective flags of a unit, derived from its statuses (programs/status.ts).
export const PROT_SPELL_SHIELD = 1;
export const PROT_STASIS = 2;
export const PROT_INVULNERABLE = 4;
export const PROT_UNTARGETABLE = 8;
export const PROT_EVASION = 16;
export const PROT_HEALTH_FLOOR = 32;
export const PROT_CC_IMMUNE = 64;

// Kinds of displacement. A dash and a push stop at walls, a leap passes them.
export const DISP_NONE = 0;
export const DISP_DASH = 1;
export const DISP_LEAP = 2;
export const DISP_PUSH = 3;

/** What produced a damage instance; kept apart from the damage type (v2 section 11). */
export type SourceKind =
  | "basicAttack"
  | "program"
  | "daemon"
  | "dot"
  | "summon"
  | "reflect"
  | "world"
  | "structure"
  | "drone"
  | "neutral";

export const ORDER_NONE = 0;
export const ORDER_MOVE = 1;
export const ORDER_ATTACK = 2;

/**
 * One flat record for every entity kind, so that all entities share a shape. Fields that do not apply to a kind
 * keep their neutral value. Distances are metres, durations ticks, speeds metres per tick.
 */
export interface Entity {
  id: number;
  kind: EntityKind;
  /** drone: melee|ranged|siege; structure: outer|middle|gate|core; neutral: camp type or objective; pickup: buff. */
  subtype: string;
  team: Team;
  x: number;
  y: number;
  radius: number;
  /** False while dead, down or waiting to respawn. */
  alive: boolean;
  /** Dropped from the entity list at the end of the tick. */
  removed: boolean;
  /** Per-team handle under which this entity appears in views; 0 until that team has seen it. */
  alias: [number, number];
  /** Dedicated per-team handle shown to enemies while vis.disguise hides the entity's true identity; 0 when inactive. */
  disguiseAlias: [number, number];
  /** Bit t is set while team t sees this entity (own entities are always seen by their team). */
  seenBy: number;
  /** Cover patch the entity stands in, or -1. */
  coverId: number;

  hp: number;
  maxHp: number;
  regen: number;
  plating: number;
  firewall: number;
  /** Control resilience in percentage points (0..50): shortens reducible CC durations. */
  resilience: number;
  /** Structures: may currently be damaged. Always true for other kinds. */
  vulnerable: boolean;
  /** Cannot be attacked or affected: the Relay (it is held, not fought), and objectives switched off in the data. */
  inert: boolean;

  speed: number;
  /** Remaining path as flat x, y pairs; pathIdx points at the next pair. */
  path: number[];
  pathIdx: number;
  goalX: number;
  goalY: number;
  stuck: number;
  prevX: number;
  prevY: number;
  /** Scratch of the separation step; zero outside it. */
  pushX: number;
  pushY: number;
  /** Unit facing direction (unit vector), updated on movement, attacks and casts. */
  facingX: number;
  facingY: number;

  atkDamage: number;
  atkType: DamageType;
  atkRange: number;
  atkCooldown: number;
  atkReadyTick: number;
  /** Operatives: the target of the basic attack that has started and is released at `atkReadyTick` (systems/swing.ts), or 0. */
  swingTarget: number;
  projSpeed: number;
  targetId: number;
  vision: number;
  /** Next tick at which the unit looks for a target. */
  thinkTick: number;

  // operative
  seat: number;
  order: number;
  allowOwn: boolean;
  /** The attack order came with `keep`: when its target is gone the Operative stays in attack mode (orders.ts). */
  keepAttacking: boolean;
  /**
   * Attack-move in progress: walk to (amX, amY), attack enemies that come into attack range on the way, and walk
   * on when the target is gone. `order` says which of the two it is doing right now.
   */
  amActive: boolean;
  amX: number;
  amY: number;
  /** The player ordered `stop`: the Operative takes no target by itself until its next movement or attack order (orders.ts). */
  hold: boolean;
  /** The attack order's target was taken by the Operative itself (standing guard or attack mode), not named by a command. */
  selfTarget: boolean;
  /**
   * Standing guard (orders.ts): the place the Operative stands at since its last order ended. A target it takes by
   * itself is followed only GUARD_LEASH metres from there. `guardPlaced` is false until the place is noted.
   */
  guardPlaced: boolean;
  guardX: number;
  guardY: number;
  /** The Operative takes no target by itself before this tick (after a gap closer of its own, programs/move.ts). */
  guardTick: number;
  /** Sequence numbers of the command that gave the standing order and of the latest accepted cast (programs/move.ts). */
  orderSeq: number;
  castSeq: number;
  respawnTick: number;
  chaseTick: number;
  /** Where the attack target stood when the chase route was last planned. */
  chaseX: number;
  chaseY: number;

  // drone
  lane: number;
  routeIdx: number;
  prefersStructures: boolean;
  reward: number;

  // structure
  tier: number;
  /** Tick at which a downed Gate comes back, or -1. */
  restoreTick: number;
  /**
   * Towers: an enemy Operative that attacked an allied one in range. Lane Drones: the same, until `aggroUntil`
   * (droneAggro.ts). Operatives: the enemy unit that damaged it last, answered until `aggroUntil` (orders.ts).
   */
  aggroId: number;
  aggroUntil: number;

  // neutral
  campId: number;
  homeX: number;
  homeY: number;

  // projectile: the entity that fired it and the damage it carries
  srcId: number;
  payload: DamageInstance | null;
  // pickup: the tick it disappears, the tick its buff ends (0 = a fresh drop that grants the full duration),
  // and the team it came from (camp: the team that cleared it; drop: the team of the dead holder; -1 unknown).
  expireTick: number;
  buffUntil: number;
  originTeam: number;

  /** Set when Integrity reaches zero within a tick; resolved in the death step. */
  killer: DamageInstance | null;

  // ---- Programs (M3). The fields above that statuses can change (speed, atkDamage, atkCooldown, plating,
  // firewall, regen) hold the current value; the base* fields hold the value without statuses.
  baseSpeed: number;
  baseAtkDamage: number;
  /** Attacks per second without statuses. */
  baseAps: number;
  basePlating: number;
  baseFirewall: number;
  baseRegen: number;
  baseCompute: number;
  /** Scaling stat of Programs, current value. */
  compute: number;
  /** Bandwidth and Energy: current, maximum, regeneration per tick. */
  bw: number;
  bwMax: number;
  bwRegen: number;
  en: number;
  enMax: number;
  enRegen: number;
  /** CC_* flags from the unit's statuses. */
  cc: number;
  /** PROT_* flags from the unit's protective statuses. */
  prot: number;
  /** Post-mitigation Kinetic/Tech damage reduction share (0..0.8) and flat reduction per hit. */
  dmgRedPct: number;
  dmgRedFlat: number;
  /** Minimum Integrity fraction (0..0.5) enforced while PROT_HEALTH_FLOOR is set. */
  hpFloor: number;
  /** Healing reduction share (0..0.85) from st.heal_reduction statuses. */
  healCut: number;
  /** Stealth state: 0 = visible, 1 = camouflage (detected within stealthRadius), 2 = full stealth (true sight only). */
  stealth: number;
  /** Camouflage detection radius in metres. */
  stealthRadius: number;
  /** True-sight radius in metres from vis.true_sight (0 = none). */
  trueSight: number;
  /** Disguised Drone subtype shown to enemies while vis.disguise is active ("" = none). */
  disguise: string;
  /** True for Program-created summons (decoy, turret, pet, clone). */
  isSummon: boolean;
  /** True while mob.terrain_pass lets the unit walk through walls and bodies. */
  terrainPass: boolean;
  /** Rolling-window uptime intervals (flat [start, end, ...] tick pairs) per protected bucket. */
  uptime: Partial<Record<UptimeBucket, number[]>>;
  /** Operatives: recent (tick, x, y, hp) ring buffer recorded every 0.5 s for def.rewind (flat quadruples). */
  history: number[];
  /** Sum of the unit's shields. */
  shield: number;
  /** Number of statuses on the unit. */
  statusCount: number;
  /** Bit t: revealed to team t by a status, whatever the fog says. */
  revealed: number;
  /**
   * Operatives: the tick until which cover does not hide the unit, because it attacked or cast (spec v3 section 7,
   * concealment), inclusive. -1 when it never acted.
   */
  exposedUntil: number;
  /** A vision source that also sees into cover and reveals hidden traps within its radius (Sensors of ESCORT). */
  detects: boolean;
  /** Shares added by statuses (st.boost): to Bandwidth and Energy regeneration, and to every recharge gain. */
  resBoost: number;
  rechargeBoost: number;
  /** Post-mitigation lifesteal shares derived from def.lifesteal statuses, by damage source kind. */
  lifestealAtk: number;
  lifestealProg: number;
  lifestealDaemon: number;
  lifestealDot: number;
  /** Body-stat lifesteal share (0..0.30), before per-source and Drone factors. */
  baseLifesteal: number;
  /** Deterministic basic-attack critical strike chance (0..1) and cadence accumulator. */
  critChance: number;
  critAcc: number;
  /** Fraction of enemy Plating ignored by Kinetic damage (0..0.45). */
  kineticPen: number;
  /** Fraction of enemy Firewall ignored by Tech damage (0..0.45). */
  techPen: number;
  /** Outgoing def.heal and def.shield amplification share (0..0.60). */
  healPower: number;
  /** Body-stat Program recharge speed bonus share (0..0.60), added to rechargeBoost. */
  baseRechargeHaste: number;
  /** The unit neither moves nor attacks before this tick (wind-up of a cast, a channel). */
  busyUntil: number;
  /** Displacement in progress: ticks left, metres per tick, DISP_* kind. */
  dispTicks: number;
  dispVX: number;
  dispVY: number;
  dispKind: number;
  /** Metres walked on its own feet in the current tick. */
  walked: number;
  /** Tick of the last damage taken (-1 = never) and the tick since which the unit has not moved. */
  hurtTick: number;
  stillSince: number;
  /** Operatives: tick until which the sortie out of the own base makes them faster (0 = not on a sortie). */
  sortieUntil: number;
  /** Tick of the last (re)spawn, and the tick since which the unit has been in its current cover patch. */
  aliveSince: number;
  coverSince: number;
  /** Program projectile or zone carried by this entity, else null. */
  obj: ProgObject | null;
}

/** One instance of damage on its way to a target. Carries its origin for rewards, triggers and the death recap. */
export interface DamageInstance {
  targetId: number;
  amount: number;
  type: DamageType;
  sourceKind: SourceKind;
  /** Entity that caused the damage (the attacker, not the projectile). */
  attackerId: number;
  attackerTeam: Team;
  /** Seat of the owning player, or -1. */
  attackerSeat: number;
  /** Program that produced the damage; null for basic attacks. */
  programId: string | null;
  tick: number;
  /**
   * Lineage of Program damage: the execution it belongs to and the node that dealt it. Together with
   * `attackerSeat` and `programId` this names owner, Program and the chain of blocks (programs/lineage.ts).
   */
  exec?: Exec | null;
  node?: number;
  /** A direct hit (not a tick of damage over time): counts for recharge sources and on-hit Daemons. */
  directHit?: boolean;
  /** True for detonation damage from dmg.echo so it never recursively feeds another echo mark. */
  fromEcho?: boolean;
  /** True for basic attacks forced onto an ally by cc.forced_attack (no lifesteal or on-hit Daemons; kill credit goes to caster). */
  forcedRedirect?: boolean;
  /** This basic attack consumed a critical strike from the attacker's cadence. */
  critical?: boolean;
  /** Effects that ride on a basic attack (del.attack) and resolve on its target when it lands. */
  riders?: { exec: Exec; node: number }[];
}

export interface Build {
  /** Augment id to purchased level. */
  augments: Record<string, number>;
  /** Program definitions, in the player's order. Ids are unique within the build. */
  programs: ProgramDef[];
}

export interface Player {
  seat: number;
  team: 0 | 1;
  /** Index within the team; picks the spawn point. */
  slot: number;
  entityId: number;
  credits: number;
  earned: number;
  spent: number;
  build: Build;
  kills: number;
  deaths: number;
  assists: number;
  lastHits: number;
  denies: number;
  campKills: number;
  /** Credits the Relay has paid this player (M5), for summaries. */
  relayCredits: number;
  /** Tick of the last damage dealt to this player's Operative, by enemy seat; -1 when none this life. */
  damagedAt: number[];
  nextSeq: number;

  // ---- Programs (M3)
  /** Run-time state of the equipped Programs, in build order. */
  programs: ProgramState[];
  /** Counts the player's transactions. A quote names the revision it was made for. */
  revision: number;
  /** P(E) of the equipped build without reservations: the public standing price. Updated by every transaction. */
  price: number;
  /** Wind-up in progress, or null. */
  casting: CastState | null;
  /** Channel in progress, or null. */
  channel: ChannelState | null;
  /** Recently used Programs held under `credits.usedProgramLockSeconds` (empty when lock is 0). */
  usedLocks: { prog: CompiledProgram; until: number; augments: Record<string, number> }[];
  /** Last eligible Program release of this player actually seen by each opposing team (fog-safe for frm.copy). */
  lastSeenCast: [CompiledProgram | undefined, CompiledProgram | undefined];
  copy?: { source: CompiledProgram; rawProg: CompiledProgram; budget: number; state: ProgramState; until: number };
  /** Per-team roster alias exposed in PlayerInfo.entityId (held steady across decoy/clone alias swaps so illusions cannot be trivially filtered). */
  rosterAlias: [number, number];
  /** Rolling 60 s window of [tick, actualHpLost, ...] credited toward rch.damage_taken (Structural Rule 1: Feedback). */
  dmgRchHist: number[];

  // ---- Objectives (M5)
  /** Buffs held, in the order they were collected. */
  buffs: HeldBuff[];
  /** Run-time state of the Programs the buffs grant, in the order of `buffs`. Not part of the build or its price. */
  granted: ProgramState[];
}

/** A camp buff on an Operative: until when, and the Programs it grants. */
export interface HeldBuff {
  name: string;
  /** Tick at which it ends. */
  until: number;
  states: ProgramState[];
}

/** The Relay (M5). `owner` and `lockedUntil` are public; the capture in progress is seen only at the Relay. */
export interface RelayState {
  /** Entity of the mast, or 0 on a map without one. */
  entityId: number;
  /** -1 while nobody holds it. */
  owner: number;
  lockedUntil: number;
  /** Team whose capture is in progress (-1: none) and its progress in ticks. */
  capTeam: number;
  capTicks: number;
}

/** The Wrecker (M5). Everything here but `hitAt` and the target follows from public announcements. */
export interface WreckerState {
  /** Entity of the neutral machine, or 0 on a map without one. */
  entityId: number;
  /** Tick at which the neutral machine stands in its pit (again), or -1 while it is up. */
  respawnTick: number;
  /** Team of the last take (-1: never), the lane its mech was sent to, the tick the mech sets off (-1: none pending). */
  takenBy: number;
  lane: number;
  joinTick: number;
  /** Per seat: tick of that player's last damage to the neutral machine, -1 when none in this fight. */
  hitAt: number[];
  /** Next tick at which it looks for a new target. */
  retargetTick: number;
}

export interface TeamState {
  nextAlias: number;
  /** Alias to entity id, for resolving command targets. */
  entityOfAlias: Map<number, number>;
}

export interface LaneState {
  wavesSpawned: number;
}

export interface CampState {
  /** Index into map.camps. */
  def: number;
  members: number[];
  /** Tick at which the camp (re)spawns, or -1 while it is up. */
  respawnTick: number;
}

export const WINNER_NONE = -1;
export const WINNER_DRAW = 2;

export interface World {
  tick: number;
  seed: number;
  nextId: number;
  entities: Entity[];
  byId: Map<number, Entity>;
  /** Structure entities in map order. */
  structures: Entity[];
  players: Player[];
  teams: [TeamState, TeamState];
  lanes: LaneState[];
  camps: CampState[];
  relay: RelayState;
  wrecker: WreckerState;
  /** -1 while running, 0 or 1 for the winning team, 2 for a draw. */
  winner: number;
  endTick: number;

  commandBuffer: CommandEnvelope[];
  damageQueue: DamageInstance[];
  dying: Entity[];

  // ---- Programs (M3)
  nextExecId: number;
  nextStatusId: number;
  /** Effects waiting to resolve in this tick, in order. Triggers append here; nothing recurses. */
  fxQueue: FxEvent[];
  /** Effects scheduled for a later tick, ordered by tick and then by sequence number. */
  fxDelayed: FxEvent[];
  fxSeq: number;
  /** All statuses of all units, in creation order. */
  statuses: Status[];
  /** Ids of units whose statuses changed since their stats were last derived. */
  statusDirty: number[];

  /** Authoritative events of the current window (server side: summaries, later the death recap). */
  events: SimEvent[];
  /** What each team may perceive of the current window. */
  teamEvents: [ViewEvent[], ViewEvent[]];
  /** Private events per seat (own Credits, rejected commands). */
  seatEvents: ViewEvent[][];

  /** Derived data and scratch buffers; never hashed, rebuilt from the state above. */
  spatial: SpatialIndex;
  pathScratch: PathScratch;
  queryScratch: Entity[];
  /** Live special-zone indices maintained on spawn/sweep so hot paths skip O(E) scans when empty. */
  barriers: Entity[];
  tempWalls: Entity[];
  smokes: Entity[];
  brushes: Entity[];
  /** Immediate effect count enqueued per seat since the last drain (enforces per-seat tick budget). */
  seatFxQueued: number[];
}
