// Shared shapes of the Program system: definitions, block specs, and compiled Programs.
// Runtime execution, status, world-object, and pricing types live in runtimeTypes.ts and are re-exported here.
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import type { RechargeEvent } from "./charges.ts";
import type { Exec, FxCtx, PriceEnv, Pricer, ProgramState, Status } from "./runtimeTypes.ts";
import type { NodeScaleMap } from "./scaling.ts";

export type { BodyScaleKey, NodeScaleMap, ScaleKey } from "./scaling.ts";

export type {
  Activation,
  CastState,
  ChannelState,
  Exec,
  FxCtx,
  FxEvent,
  HomingObject,
  PriceEnv,
  Pricer,
  ProgObject,
  ProgramState,
  SensorObject,
  ShotObject,
  Standing,
  Status,
  StatusKind,
  SummonObject,
  WardObject,
  ZoneObject,
} from "./runtimeTypes.ts";
export { FOREVER, blankCtx, childCtx } from "./runtimeTypes.ts";

/** The pair every resolver works on: the immutable match context and the mutable world. */
export interface Rt {
  ctx: MatchContext;
  world: World;
}

/** A Program as it is bought: an id that is unique within the build, a display name, the proc coefficient, a tree. */
export interface ProgramDef {
  id: string;
  name?: string;
  /**
   * Proc coefficient, 0 to 1: how strongly this Program's hits trigger the owner's on-hit Daemons. Deterministic:
   * every hit adds the coefficient to a counter and the Daemon fires each time the counter reaches 1, so 0.5
   * means "every second hit". Basic attacks count 1. Default 0.
   */
  proc?: number;
  root: unknown;
}

/** A damage or healing amount: a flat part plus parts read from any of the 23 body stats, stacks, or distance. */
export interface Amount {
  flat: number;
  weaponPower: number;
  compute: number;
  maxIntegrity: number;
  plating: number;
  firewall: number;
  perStack: number;
  perMetre: number;
  fireRate: number;
  attackRange: number;
  projectileSpeed: number;
  critChance: number;
  lifesteal: number;
  kineticPen: number;
  techPen: number;
  regen: number;
  radius: number;
  resilience: number;
  healPower: number;
  moveSpeed: number;
  visionRange: number;
  bandwidth: number;
  bandwidthRegen: number;
  energy: number;
  energyRegen: number;
  rechargeHaste: number;
}

export type ParamSpec =
  | { kind: "number"; min: number; max: number; def?: number; integer?: boolean; optional?: boolean; unit: string; label?: string; doc: string }
  | { kind: "enum"; values: string[]; def?: string; label?: string; doc: string }
  | { kind: "bool"; def: boolean; label?: string; doc: string }
  | { kind: "key"; def?: string; label?: string; doc: string }
  | { kind: "set"; values: string[]; def?: string[]; label?: string; doc: string }
  | { kind: "amount"; max: number; def?: number; label?: string; doc: string };

export type Category =
  | "root"
  | "charges"
  | "source"
  | "cost"
  | "recast"
  | "stage"
  | "hit"
  | "trigger"
  | "delivery"
  | "effect"
  | "action"
  | "condition";

export interface SlotSpec {
  accepts: Category[];
  /** A list of nodes (true) or exactly one node (false). */
  many: boolean;
  required?: boolean;
  /** What the children can rely on: "unit" = each child runs with a unit as target; "none" = no unit; "inherit" = parent's target. */
  target: "unit" | "none" | "inherit";
  label?: string;
  doc: string;
}

/** Where a block stands. Nothing is "done" without tests for its resolver and for its price term. */
export type BlockStatus = "done" | "partial";

export interface BlockSpec {
  id: string;
  axis: string;
  tier: 1 | 2 | 3;
  category: Category;
  status: BlockStatus;
  /** Plain-word player-facing display name (attached for every registered block in BLOCKS). */
  label?: string;
  summary: string;
  /** Structured player-facing counterplay guidance (attached for every registered block in BLOCKS). */
  counterplay?: string;
  note?: string;
  hostile?: boolean;
  helpful?: boolean;
  params: Record<string, ParamSpec>;
  slots: Record<string, SlotSpec>;
  check?(n: CNode, nodes: CNode[], err: (message: string) => void): void;
  checkProgram?(n: CNode, nodes: CNode[], err: (message: string) => void): void;
  multiplicity?(n: CNode, slot: string, nodes: CNode[]): number;
  resolve?(rt: Rt, n: CNode, c: FxCtx, x: Exec): void;
  value?(pr: Pricer, n: CNode, env: PriceEnv): number;
  price?(pr: Pricer, n: CNode, env: PriceEnv): number;
  lock?(pr: Pricer, n: CNode, env?: PriceEnv): number;
  hold?(pr: Pricer, n: CNode, env: PriceEnv): number;
  silences?(n: CNode): number;
  gain?(rt: Rt, n: CNode, ev: RechargeEvent, ps: ProgramState): number;
  rate?(pr: Pricer, n: CNode, prog: CompiledProgram, others: number): number;
  feedback?: boolean;
  pulse?(rt: Rt, n: CNode, s: Status, target: Entity): void;
  sustainable?: boolean;
  keepsAim?: boolean;
  countsAsHit?: boolean;
  pve?: boolean;
  aim?: AimKind;
  groundMobility?: boolean;
  listens?: string;
  rootKind?: ProgramKind;
}

/** One node of a validated Program. Parameters carry their defaults; children are indices into `nodes`. */
export interface CNode {
  idx: number;
  parent: number;
  slot: string;
  block: string;
  spec: BlockSpec;
  p: Record<string, any>;
  /** Optional universal stat scaling coefficients on numeric parameters (`param -> { statKey -> coeff }`). */
  scales?: NodeScaleMap;
  kids: Record<string, number[]>;
  chain: string[];
  path: string;
  hasUnit: boolean;
  atCast: boolean;
}

export type ProgramKind = "active" | "passive" | "channel" | "toggle";
export type AimKind = "none" | "enemy" | "ally" | "point";

export interface CastAim {
  kind: AimKind;
  range: number;
  /** Indices of cast-level targeted nodes whose `range` carries stat scaling (empty/undefined when unscaled). */
  rangeNodes?: number[];
  classes: string[];
  includeSelf: boolean;
  groundMobility: boolean;
  anyMobility?: boolean;
}

export interface RuntimeCost {
  integrity: number;
  bandwidth: number;
  energy: number;
  credits: number;
}

export const CC_SILENCE = 8;
export const CC_VULNERABLE = 16;

export interface CompiledProgram {
  id: string;
  name: string;
  proc: number;
  def: ProgramDef;
  key: string;
  keyHash: number;
  nodes: CNode[];
  kind: ProgramKind;
  maxCharges: number;
  sources: CNode[];
  chargeKey: string;
  skeletonKey: string;
  cost: RuntimeCost;
  upkeep: RuntimeCost;
  castSeconds: number;
  aims: CastAim[];
  group: string;
  recast: CNode | null;
  trigger: CNode | null;
  expansion: number;
  innate?: boolean;
  usableWhileDisabled?: boolean;
  /** True when at least one node in `nodes` carries a non-empty `scales` map. */
  hasScales?: boolean;
  /** Precomputed count of body-stat scaling parts across `nodes` (for O(1) build budget checks). */
  scaleParts?: number;
  /** True when at least one node can contribute Pass 1 standing or timed stat bonuses (`st.buff`, `mob.haste`, `frm.stance`, `st.steal`). */
  hasPass1Stats?: boolean;
}
