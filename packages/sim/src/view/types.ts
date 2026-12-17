// View data types: everything bots and clients receive in a snapshot. Plain data with team-scoped aliases.
import type { TeamName } from "../content/data.ts";
import type { ProgramDef } from "../programs/types.ts";
import type { ViewEvent } from "../systems/events.ts";

export type ViewTeam = TeamName | "N";

/** M3: a status on a visible unit. */
export interface EffectView {
  /** slow, haste, stun, root, airborne, buff, debuff, shield, dot, hot, stack, reveal, empower. */
  kind: string;
  /** buff, debuff: the stat. stack: the stack's name. Otherwise "". */
  name: string;
  /** Slow or haste share, stat amount, shield left, stack count, attacks left. */
  value: number;
  /** Ticks until it ends; null for a status without an end (always-on passives, toggles). */
  ticksLeft: number | null;
  /** True if it was put there by the other team than the unit's own. */
  hostile: boolean;
}

/** M3: a wind-up or a channel in progress on a visible Operative. */
export interface CastingView {
  /** Program id from the caster's public build. */
  program: string;
  kind: "windup" | "channel";
  ticksLeft: number;
  /** Aim point of an aimed cast; null for casts on units (the unit's position is not given away) and unaimed ones. */
  x: number | null;
  y: number | null;
}

/** M5: a camp buff on a visible Operative, or the buff a visible pickup holds. */
export interface BuffView {
  /** ESCORT, BITE or OVERCLOCK. */
  name: string;
  /** Operative: ticks until the buff ends. Pickup: ticks the buff would last on whoever collects it now. */
  ticksLeft: number;
}

/**
 * M5: the Relay or the Wrecker. All objectives of the map are listed for both teams. What the game announces is
 * public and always present; what happens at the objective (a capture in progress) is known only while seen.
 * Integrity and target of the Wrecker are those of its entity in `entities`, while your team sees it.
 */
export interface ObjectiveView {
  /** Id on the map. */
  id: string;
  type: "relay" | "wrecker";
  x: number;
  y: number;
  radius: number;
  /** Handle of its entity (both teams have one from the start: the map is public). Attack commands on the Wrecker name it. */
  entityId: number;
  /** Whether your team sees it right now. */
  visible: boolean;
  /** Public. Relay: the rules are in force (the match time has passed its start). Wrecker: it stands in its pit. */
  up: boolean;
  /** Public. Relay: the team that holds it. Wrecker: the team that took it last. Null: nobody (yet). */
  owner: TeamName | null;
  /** Public, Relay: tick until which it cannot be captured; null when it can. */
  lockedUntilTick: number | null;
  /** Relay: metres around it within which an Operative counts for a capture; 0 for the Wrecker. */
  captureRadius: number;
  /** Relay, only while visible: the team whose capture is in progress, and its progress from 0 to 1. Else null. */
  capturingTeam: TeamName | null;
  captureProgress: number | null;
  /** Public, Wrecker: tick at which it stands in its pit again; null while it is up. */
  respawnTick: number | null;
  /** Public, Wrecker: the lane the mech of the last take was sent to. */
  lane: string | null;
}

export interface EntityView {
  id: number;
  /** M5 adds "sensor": a Sensor of the ESCORT buff or wld.sensor / vis.remote_view. */
  kind: "operative" | "drone" | "neutral" | "projectile" | "pickup" | "sensor";
  subtype: string;
  team: ViewTeam;
  x: number;
  y: number;
  radius: number;
  integrity: number;
  maxIntegrity: number;
  /** Seat of the player for Operatives, otherwise -1. */
  seat: number;
  /** Lane id for Drones, otherwise null. */
  lane: string | null;
  /** What the unit is attacking, if you can see that target. Always null for enemy Operatives. */
  targetId: number | null;
  /** Projectiles: who fired it, if you can see the attacker. Sensors (M5): the Operative they circle, if you see it. */
  sourceId: number | null;
  /** Cannot be attacked or affected: the Relay (it is held by standing at it), or an objective switched off in the data. */
  inert: boolean;
  // ---- M3
  /** Sum of the unit's shields. */
  shield: number;
  /** Current movement speed in metres per second (0 for things that do not walk). */
  moveSpeed: number;
  /** Statuses on the unit. */
  effects: EffectView[];
  /** Cannot act (stunned, knocked up, being pushed) / cannot walk (also rooted). */
  disabled: boolean;
  rooted: boolean;
  /** Operatives: wind-up or channel in progress, else null. */
  casting: CastingView | null;
  /** Projectiles of subtype "program": velocity in metres per second and metres left to fly; else 0. */
  vx: number;
  vy: number;
  rangeLeft: number;
  /** Projectiles and zones: id of the Program behind it, if you can see its owner; else null. */
  program: string | null;
  // ---- M2/M3 merge
  /**
   * Own team's units only: radius in metres within which this unit is a vision source of the team (the core sees
   * from its centre with line of sight over walls; cover is seen only from inside). 0 for every other unit.
   */
  vision: number;
  /**
   * Own team's Operatives only: concealed from the other team right now (in cover, smoke or stealth, not exposed by
   * an attack or cast, and seen by no enemy source). False for every other unit (spec v3 section 7, concealment).
   */
  hidden: boolean;
  // ---- M5
  /** Operatives: the camp buffs it holds. Pickups: the one buff it holds. Otherwise empty. */
  buffs: BuffView[];
  /** Pickups: ticks until it disappears. Otherwise 0. */
  expiresIn: number;
  /**
   * Own team's vision sources only: this source also sees into every cover patch and reveals hidden traps within
   * its whole radius (Sensors). A client that draws the fog passes the target's cover patch as the source's.
   */
  detects: boolean;
  /**
   * Operatives: normalized weapon-charge progress from 0 to 1 for own team, and strictly binary primed state
   * (0 or 1) for visible enemies. Always 0 for non-Operatives and disguised enemies.
   */
  attackCharge: number;
}

/** M3: an area on the ground. `telegraph` is a delayed hit that has not landed yet. */
export interface ZoneView {
  id: number;
  kind: "zone" | "telegraph" | "trap" | "barrier" | "portal" | "wall" | "pickup" | "smoke" | "brush" | "time_stop";
  team: ViewTeam;
  x: number;
  y: number;
  radius: number;
  /** Ticks until it ends (telegraph: until it hits); null for an aura without an end. */
  ticksLeft: number | null;
  /** Follows its owner (an aura). */
  follows: boolean;
  /**
   * Whose movement and whose projectiles the object stops: "none", "all" or "enemy" (the teams other than
   * `team`). Walls and Enclosures carry what their owner bought, a projectile barrier stops enemy projectiles,
   * every other zone stops nothing.
   */
  stopsMove: "none" | "all" | "enemy";
  stopsShots: "none" | "all" | "enemy";
  sourceId: number | null;
  program: string | null;
}

export interface StructureView {
  id: number;
  mapId: string;
  team: TeamName;
  kind: string;
  lane: string | null;
  x: number;
  y: number;
  radius: number;
  attackRange: number;
  /** Public: "up", "down" (a Gate that will recharge) or "destroyed". */
  status: "up" | "down" | "destroyed";
  /** Public: whether it can be damaged right now. */
  vulnerable: boolean;
  /** Public: tick at which a downed Gate comes back, else null. */
  backOnlineTick: number | null;
  /** Whether your team sees it right now. Integrity is known only then. */
  visible: boolean;
  integrity: number | null;
  maxIntegrity: number;
  targetId: number | null;
  /** M2/M3 merge: own team's standing structures only: vision radius as a source of the team; else 0. */
  vision: number;
}

/** A build as views show it. M3 adds `programs`. */
export interface BuildView {
  augments: Record<string, number>;
  /** M3: the Program definitions, normalised (defaults filled in). The objects are frozen. */
  programs: ProgramDef[];
}

/** M3: run-time state of one Program. Known to the owner and to the owner's team. */
export interface ProgramStateView {
  /** Temporary definition in this slot, visible only to its owner. */
  borrowed?: ProgramDef | null;
  /** Exclusive tick when this Program may be sold again, visible only to its owner. */
  sellLockedUntil?: number;
  id: string;
  charges: number;
  maxCharges: number;
  /** Progress toward the next charge, 0 to 1. */
  fill: number;
  /** Recast: number of the stage that can be cast next (0 = none pending) and the ticks left to do it. */
  stage: number;
  stageTicksLeft: number;
  /** Toggle: currently on. */
  on: boolean;
}

export interface PlayerInfo {
  seat: number;
  team: TeamName;
  /** Handle of the player's Operative. */
  entityId: number;
  kills: number;
  deaths: number;
  assists: number;
  /** Purchases are public (v2 section 42). */
  build: BuildView;
  /** Allies only; null for enemies. */
  credits: number | null;
  lastHits: number | null;
  alive: boolean | null;
  respawnTick: number | null;
  // ---- M3
  /** Public: P(E) of the equipped build in Credits, without reservations. */
  buildPrice: number;
  /** Allies only: charges and recast state; null for enemies. */
  programs: ProgramStateView[] | null;
}

export interface SelfView {
  id: number;
  seat: number;
  team: TeamName;
  x: number;
  y: number;
  radius: number;
  alive: boolean;
  integrity: number;
  maxIntegrity: number;
  credits: number;
  build: BuildView;
  attackDamage: number;
  attackRange: number;
  /** Ticks between attacks, and ticks until the next attack is ready. */
  attackCooldown: number;
  attackReadyIn: number;
  /** Metres per second. */
  moveSpeed: number;
  visionRange: number;
  plating: number;
  firewall: number;
  inBase: boolean;
  inCover: boolean;
  /** Concealed from the other team right now (the same rule as `EntityView.hidden`). */
  hidden: boolean;
  /** True if a commit would currently be accepted (in the own base or dead). */
  canShop: boolean;
  /** Ticks until respawn; 0 while alive. */
  respawnIn: number;
  order: "none" | "move" | "attack";
  targetId: number | null;
  moving: boolean;
  // ---- M3
  bandwidth: number;
  maxBandwidth: number;
  energy: number;
  maxEnergy: number;
  compute: number;
  shield: number;
  effects: EffectView[];
  disabled: boolean;
  rooted: boolean;
  casting: CastingView | null;
  programs: ProgramStateView[];
  /** Build revision: a commit can be bound to it (see the `commit` command). */
  revision: number;
  /** P(E) of the equipped build in Credits, without reservations. */
  buildPrice: number;
  // ---- M2/M3 merge
  /** The remaining route of the own Operative as flat x, y pairs, the next waypoint first; empty while it stands. */
  route: number[];
  /** The point an attack-move walks to while one is in progress, else null. */
  attackMove: { x: number; y: number } | null;
  // ---- M5
  /** The camp buffs you hold. */
  buffs: BuffView[];
  /** Integrity regenerated per second. */
  regen: number;
  /** Bandwidth regenerated per second. */
  bandwidthRegen: number;
  /** Energy regenerated per second. */
  energyRegen: number;
  /** Basic-attack projectile speed in metres per second (0 for instant melee hits). */
  projectileSpeed: number;
  /** Control resilience in percentage points (0..50): shortens reducible CC durations. */
  resilience: number;
  /** Deterministic critical strike chance on basic attacks in percentage points (0..100). */
  critChance: number;
  /** Body-stat lifesteal share in percentage points (0..30). */
  lifesteal: number;
  /** Plating penetration for Kinetic damage in percentage points (0..45). */
  kineticPen: number;
  /** Firewall penetration for Tech damage in percentage points (0..45). */
  techPen: number;
  /** Outgoing heal and shield amplification in percentage points (0..60). */
  healPower: number;
  /** Body-stat Program recharge haste in percentage points (0..60). */
  rechargeHaste: number;
}

export interface TeamView {
  tick: number;
  window: number;
  timeSeconds: number;
  team: TeamName;
  /** Null while the match runs. */
  winner: TeamName | "draw" | null;
  players: PlayerInfo[];
  /** Everything except structures and zones that the team sees right now, its own units included. */
  entities: EntityView[];
  /** All structures of the map; their public state is always present. */
  structures: StructureView[];
  /** What the team perceived during the window that just ended. */
  events: ViewEvent[];
  /** M3: zones, telegraphs and traps the team sees right now, its own included. */
  zones: ZoneView[];
  /** M5: the Relay and the Wrecker, in map order; empty on a map without them. */
  objectives: ObjectiveView[];
}

export interface PlayerView extends TeamView {
  seat: number;
  self: SelfView;
}
