// Runtime execution, status, world-object, and pricing interfaces for the Program system.
import type { Rules } from "../content/rules.ts";
import type { Stops } from "./blocking.ts";
import type { Amount, CNode, CompiledProgram } from "./types.ts";

/** The causal root of everything one cast or one trigger sets off. Shared by all descendants. */
export interface Activation {
  id: number;
  /** Program id to number of re-entries used inside this causal chain (finite repetition, v2 section 32). */
  used: Record<string, number>;
}

/**
 * Execution context of one activation of one Program: who owns it, which definition was captured, and the
 * repetition counters that were fixed when it was triggered. Everything a Program creates points here, which is
 * how damage stays attributable after the owner died or rebuilt.
 */
export interface Exec {
  id: number;
  seat: number;
  team: 0 | 1;
  ownerId: number;
  prog: CompiledProgram;
  kind: "program" | "daemon";
  /** Created by an always-on passive or a toggle: its statuses and zones live until the Program is switched off. */
  standing: boolean;
  act: Activation;
  /** Augment levels snapshotted at activation time, reserved while any descendant of this execution lives. */
  augments: Record<string, number>;
  /** The Program was granted by a rule (a camp buff), not bought: it is in no build and reserves no price. */
  granted?: boolean;
  /** Fired by trg.on_damage_taken: direct damage uses source kind "reflect" and never triggers damage-taken again. */
  reflect?: boolean;
  /** Hard expiry tick for executions spawned from a temporary borrowed copy (frm.copy); no descendant outlives this tick. */
  expiresAt?: number;
  /** Original frm.copy Program that borrowed this execution, so the copy source stays reserved and sell-locked while descendants live. */
  copySource?: CompiledProgram;
}

/** Where and on whom an effect resolves. Plain numbers, copied when it changes. */
export interface FxCtx {
  /** Unit the effect applies to, or 0. */
  targetId: number;
  /** Where this is happening. */
  x: number;
  y: number;
  /** Where the delivery came from (push and pull directions). */
  sx: number;
  sy: number;
  /** Aim point and unit direction of the cast. */
  ax: number;
  ay: number;
  dx: number;
  dy: number;
  /** Unit named by the cast command, or 0. */
  aimId: number;
  /** Metres the delivering projectile had travelled when it hit. */
  dist: number;
  /** Stacks handed over by a threshold or a consume. */
  stacks: number;
  /** Multiplier from hit rules (falloff of a piercing shot, the way back of a returning one). */
  mul: number;
  /** The definition itself chose the owner as target: self-inflicted drawbacks are legal. */
  self: boolean;
  /** Set for the direct children of an always-on passive or a toggle: what they create lasts until switched off. */
  hold: boolean;
}

export interface FxEvent {
  /** Tick at which it resolves. */
  due: number;
  seq: number;
  exec: Exec;
  node: number;
  c: FxCtx;
}

export type StatusKind =
  | "slow"
  | "haste"
  | "stun"
  | "root"
  | "airborne"
  | "buff"
  | "debuff"
  | "shield"
  | "dot"
  | "hot"
  | "stack"
  | "reveal"
  | "empower"
  | "silence"
  | "vulnerable"
  | "lifesteal"
  | "fatigue"
  | "spell_shield"
  | "stasis"
  | "invulnerable"
  | "untargetable"
  | "damage_reduction"
  | "health_floor"
  | "evasion"
  | "cc_immune"
  | "taunt"
  | "forced_attack"
  | "commandeer"
  | "fear"
  | "charm"
  | "blind"
  | "disarm"
  | "sleep"
  | "suppress"
  | "ground"
  | "tether"
  | "polymorph"
  | "break"
  | "heal_reduction"
  | "echo"
  | "stick"
  | "stealth"
  | "camouflage"
  | "true_sight"
  | "disguise"
  | "terrain_pass"
  | "return_anchor"
  | "portal_cd"
  | "revive"
  | "reviving"
  | "time_stop";

/** Something that sits on a unit for a while. All statuses of a match live in one list in creation order. */
export interface Status {
  id: number;
  kind: StatusKind;
  targetId: number;
  exec: Exec;
  node: number;
  /** Identity for refreshing: a new application with the same key on the same unit replaces the old one. */
  key: string;
  /** buff, debuff: the stat. */
  stat: string;
  /** Magnitude: slow or haste fraction, stat amount, shield left, stack count, attacks left. */
  value: number;
  /** Tick at which it ends. */
  until: number;
  /** dot, hot: next pulse and ticks between pulses. */
  next: number;
  interval: number;
  /** dot: distance and stacks of the hit that applied it, so that scaling parts stay as they were delivered. */
  dist: number;
  stacks: number;
  mul: number;
  /** Optional anchor coordinates for tether / location-bound statuses. */
  ax?: number;
  ay?: number;
  /** Optional linked entity id (taunt/fear/charm source, tether anchor). */
  anchorId?: number;
}

export interface ShotObject {
  type: "shot";
  exec: Exec;
  node: number;
  c: FxCtx;
  /** Metres per tick. */
  vx: number;
  vy: number;
  speed: number;
  /** Metres left until it expires (or turns around). */
  left: number;
  travelled: number;
  /** Ids already hit on this leg. */
  hits: number[];
  hitsLeft: number;
  falloff: number;
  returning: boolean;
  /** hit.return: turns around at the end of its range; hits and multiplier of the way back. */
  returns: boolean;
  backHits: number;
  backMul: number;
  /** hit.bounce: remaining ricochets between targets and max search radius. */
  bouncesLeft?: number;
  bounceRange?: number;
  /** hit.stick: delay in seconds before firing del.line's onEnd at the stuck target's live position. */
  stickDelay?: number;
  stickNode?: number;
  /** mob.grapple: pulls the caster to the hit unit or wall. */
  grapple?: boolean;
  grappleTerrain?: boolean;
  grapplePullSpeed?: number;
}

export interface HomingObject {
  type: "homing";
  exec: Exec;
  node: number;
  c: FxCtx;
  /** Hard expiry tick so homing projectiles cannot live forever. */
  until: number;
}

export interface ZoneObject {
  type: "zone";
  mode: "zone" | "telegraph" | "trap" | "barrier" | "portal" | "wall" | "pickup" | "smoke" | "brush" | "time_stop";
  exec: Exec;
  node: number;
  c: FxCtx;
  until: number;
  next: number;
  interval: number;
  /** Entity the zone follows (an aura), or 0. */
  followId: number;
  /** Traps: enemies see it only from this close; 0 = visible like any zone. */
  revealRange: number;
  /** Barriers: remaining projectile damage absorbed before shattering (0 = indestructible for lifetime). */
  hp?: number;
  /** Portals: linked destination coordinates and whether enemy Operatives may also step through. */
  destX?: number;
  destY?: number;
  bothTeams?: boolean;
  /** Pickups: who may collect ("self" | "ally" | "any"). */
  pickupWho?: "self" | "ally" | "any";
  /** Entity ids whose spell shield blocked this dome activation (cc.time_stop). */
  blocked?: number[];
  /** Walls and barriers: whose movement and whose projectiles the object stops (programs/blocking.ts). */
  stopsMove?: Stops;
  stopsShots?: Stops;
}

/** A Sensor of wld.sensor: a small flying vision source that circles its owner. */
export interface SensorObject {
  type: "sensor";
  exec: Exec;
  node: number;
  phase: number;
  distance: number;
  turn: number;
  speed: number;
}

/** A stationary remote vision eye (vis.remote_view). */
export interface WardObject {
  type: "ward";
  exec: Exec;
  node: number;
  until: number;
}

/** A Program-spawned unit: decoy (Wave 5), turret, pet or clone (Wave 7). */
export interface IllusionSnapshot {
  seat: number;
  maxHp: number;
  hpFrac: number;
  radius: number;
  buffs: { name: string; until: number }[];
}

export interface SummonObject {
  type: "summon";
  role: "decoy" | "turret" | "pet" | "clone";
  exec: Exec;
  node: number;
  c: FxCtx;
  until: number;
  /** Extra damage multiplier taken by illusions (clones). */
  damageTakenMul?: number;
  /** Spawn-time visual snapshot for wld.decoy/wld.clone so enemies never live-read unseen owner state from fog. */
  illusion?: IllusionSnapshot;
}

export type ProgObject = ShotObject | HomingObject | ZoneObject | SensorObject | WardObject | SummonObject;

/** Run-time state of one equipped Program of one player. */
export interface ProgramState {
  prog: CompiledProgram;
  charges: number;
  /** Progress toward the next charge, 0 to 1. All recharge sources feed this one number. */
  fill: number;
  /** Recast: index of the next stage (0 = the first cast) and the tick until which the next stage may be cast. */
  stage: number;
  recastUntil: number;
  /** Toggle or always-on passive: the execution whose statuses and zones are live, or null. */
  live: Exec | null;
  /** Proc counter of an on-hit Daemon, and its "every n-th" counter. */
  procAcc: number;
  nth: number;
  /** Next tick of a periodic trigger. */
  nextPeriodic: number;
  /** Granted by a rule (a camp buff) instead of bought. */
  granted?: boolean;
}

export interface CastState {
  ps: ProgramState;
  endTick: number;
  stage: number;
  c: FxCtx;
  copyUntil?: number;
  copySource?: CompiledProgram;
}

export interface ChannelState {
  ps: ProgramState;
  exec: Exec;
  startTick: number;
  endTick: number;
  nextTick: number;
  c: FxCtx;
}

/** Standing stats of a build: the regulation Operative plus Augments plus always-on passives. */
export interface Standing {
  weaponPower: number;
  fireRate: number;
  integrity: number;
  plating: number;
  firewall: number;
  moveSpeed: number;
  compute: number;
  bandwidth: number;
  bandwidthRegen: number;
  energy: number;
  energyRegen: number;
  regen: number;
  attackRange: number;
  projectileSpeed: number;
  visionRange: number;
  radius: number;
  resilience: number;
  critChance: number;
  lifesteal: number;
  kineticPen: number;
  techPen: number;
  healPower: number;
  rechargeHaste: number;
}

/** What a delivery hands down to the things it delivers. */
export interface PriceEnv {
  w: number;
  wFull: number;
  rel: number;
  gate: number;
  self: boolean;
  every: number;
  cast: number;
  n: number;
  units: number;
  pve: number;
  siege: number;
  fire: number;
  condScale: number;
  condKeys: string[];
  maxRange: number;
}

/** What block modules may ask of the price function while they are being priced. */
export interface Pricer {
  rules: Rules;
  k(name: string): number;
  stats: Standing;
  baseStats: Standing;
  reaction: number;
  foes: number;
  g: number;
  g1: number;
  uses: number;
  isPeriodic: boolean;
  slot(n: CNode, slot: string, env: PriceEnv): number;
  amount(a: Amount, n: CNode): number;
  statValue(stat: string, delta: number, part?: "fight" | "siege"): number;
  timedStatValue(stat: string, amount: number, uptime: number, part?: "fight" | "siege"): number;
  timedBuff(stat: string, amount: number, uptime: number): void;
  standing(stat: string, amount: number): void;
  hits(count: number): void;
  note(n: CNode, term: string, value: number): void;
  sustained: boolean;
  holding: boolean;
  node(idx: number): CNode;
  stacks: number;
  mul: number;
  chargedTrigger: boolean;
  boost(n: CNode, scope: string, secs: number, fill: number, applications: number, needsTarget?: boolean): void;
  rechargeBoost(n: CNode, pct: number, seconds: number, sustained: boolean, weight: number): void;
  lifesteal(n: CNode, pct: number, sources: string[], uptime: number): void;
  addControl(n: CNode, env: PriceEnv, holdSeconds: number, lockWeight: number): void;
  addUptime(bucket: "immune" | "stealth" | "revive" | "summon", amount: number, env: PriceEnv): void;
  echo(n: CNode, pct: number, window: number, arrives: number, env: PriceEnv): void;
}

export function childCtx(c: FxCtx): FxCtx {
  return {
    targetId: c.targetId,
    x: c.x,
    y: c.y,
    sx: c.sx,
    sy: c.sy,
    ax: c.ax,
    ay: c.ay,
    dx: c.dx,
    dy: c.dy,
    aimId: c.aimId,
    dist: c.dist,
    stacks: c.stacks,
    mul: c.mul,
    self: c.self,
    hold: c.hold,
  };
}

export function blankCtx(x: number, y: number): FxCtx {
  return { targetId: 0, x, y, sx: x, sy: y, ax: x, ay: y, dx: 1, dy: 0, aimId: 0, dist: 0, stacks: 0, mul: 1, self: false, hold: false };
}

/** A duration that never ends within a match (standing statuses and zones). */
export const FOREVER = 2000000000;
