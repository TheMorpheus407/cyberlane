// Types for the unified shop catalogue: data loaded from content/catalogue.json and pure step structures
// shared by the browser client, bots, and Lua scripts.
import type { AugmentStat } from "../content/data.ts";
import type { BodyScaleKey, ProgramDef, ProgramKind, ScaleKey, Standing } from "../programs/types.ts";
import type { BuildRequest } from "../systems/commands.ts";

export type StatGroup = "offence" | "defence" | "utility" | "resources";
export type CatalogueFamily =
  | "damage"
  | "control"
  | "protection"
  | "mobility"
  | "vision"
  | "summons"
  | "signature"
  | "conditions";

export interface StatMeta {
  label: string;
  unit: string;
  group: StatGroup;
  description?: string;
  counterplay?: string;
  tradeOff?: string;
}

export interface AmountStepMeta {
  step: number;
  /** Optional smaller step for per-second amounts (dmg.dot). */
  dotStep?: number;
  label: string;
}

export interface ParamStepRule {
  step: number;
  /** True when a lower numeric value makes the Program stronger (e.g. recharge seconds, cast time, every-Nth). */
  invert?: boolean;
  /** True when `0` is a special maximum (e.g. 0 = Instant projectile or 0 = Indestructible object). */
  zeroIsMax?: boolean;
  /** True when `0` is the weakest state and smaller positive values are stronger (e.g. wld.trap.revealRange: 0 = Visible -> max -> ... -> min). */
  zeroIsMin?: boolean;
  /** Display label for `0` when `zeroIsMax` or `zeroIsMin` is true (e.g. "Instant", "Indestructible", "Visible"). */
  zeroLabel?: string;
  label: string;
}

export interface PlainNode {
  block: string;
  [key: string]: unknown;
}

export interface BlockAdditionRule {
  id: string;
  label: string;
  slots: string[];
  value: string;
  hostile?: boolean;
  helpful?: boolean;
  family?: CatalogueFamily;
  description?: string;
  counterplay?: string;
  node: PlainNode;
}

export interface CatalogueProgramEntry {
  id: string;
  name: string;
  kind: "active" | "passive";
  summary: string;
  family?: CatalogueFamily;
  description?: string;
  counterplay?: string;
  def: ProgramDef;
}

export interface CatalogueData {
  version: number;
  stats: Record<string, StatMeta>;
  amountSteps: Record<string, AmountStepMeta>;
  statParamSteps: Record<string, number>;
  procStep: number;
  paramSteps: Record<string, ParamStepRule>;
  additions: BlockAdditionRule[];
  programs: CatalogueProgramEntry[];
}

export type AmountScaleKey = ScaleKey;
export type { BodyScaleKey, ScaleKey };

export interface AmountTermView {
  key: AmountScaleKey;
  label: string;
  coefficient: number;
  /** True for same-dimension stat ratios shown as percentages (e.g. Weapon power, Compute, Max integrity, Bandwidth). */
  ratio: boolean;
  /** Formatted term expression such as "50% Weapon power" or "2 per /s Fire rate". */
  unitText?: string;
  statValue: number;
  contribution: number;
}

export interface AmountBreakdown {
  flat: number;
  terms: AmountTermView[];
  /** Resolved total at the character's standing stats (flat + sum of stat scaling contributions). */
  total: number;
  hasScaling: boolean;
  /** Plain readout such as "20 + 50% Weapon power = 45", or "20" when unscaled. */
  text: string;
}

export interface ProgramAmountView {
  path: string;
  block: string;
  param: string;
  breakdown: AmountBreakdown;
}

/** One stat scaling term on any valued parameter (Amount or scaled numeric parameter). */
export interface ValueTermView {
  key: ScaleKey;
  label: string;
  coefficient: number;
  /** Human-readable coefficient expression, e.g. "20% Weapon power", "0.05 s per m Attack range", "2 per /s Fire rate". */
  unitText: string;
  statValue: number;
  statUnit: string;
  contribution: number;
}

/** Complete resolved readout for any valued parameter (Amount or scaled numeric parameter) at standing stats. */
export interface ValueBreakdown {
  base: number;
  unit: string;
  terms: ValueTermView[];
  /** Unclamped sum (base + sum of standing stat contributions). */
  unclamped: number;
  /** Clamped total within `[min, max]`. */
  total: number;
  max: number;
  /** True when `unclamped > max` and the natural bound clamps the live value. */
  capped: boolean;
  hasScaling: boolean;
  /** Plain readout such as "12/s + 2 per /s Fire rate + 0.5 per m Attack range = 17/s" or "3 s + 0.05 s per m Attack range = 3.3 s". */
  text: string;
}

export interface ProgramValueView {
  path: string;
  block: string;
  param: string;
  label: string;
  breakdown: ValueBreakdown;
}

export type StepKind =
  | "stat"
  | "param"
  | "mode"
  | "scaling"
  | "proc"
  | "blockAdd"
  | "blockRemove"
  | "programAdd"
  | "programRemove"
  | "shape"
  | "activation"
  | "hitRule"
  | "sourceAdd"
  | "conditionWrap";
export type StepDirection = "up" | "down";

export interface CatalogueStep {
  /** Stable identifier within the build (e.g. "stat:weapon:up", "prog:needle:root.do[0].onHit[0]:amount.compute:up"). */
  id: string;
  kind: StepKind;
  direction: StepDirection;
  label: string;
  /** Augment id for stats; Program id (or template id for programAdd) for Programs and Daemons. */
  targetId: string;
  /** Tree path inside the Program ("root.do[0].onHit[0]"), or "" for stats and whole-Program steps. */
  path: string;
  /** Parameter or amount-part key (e.g. "range", "amount.weaponPower"), or block id for additions/removals. */
  field: string;
  /** Block id at `path`, or block id being added/removed; "" for stats and whole-Program steps. */
  block: string;
  before: string;
  after: string;
  /** Full resolved scaling readout before/after for amount and scaled parameter steps (e.g. "3 s + 0.05 s per m Attack range = 3.3 s"). */
  resolvedBefore?: string;
  resolvedAfter?: string;
  /** Present on `scaling` steps: parameter key being scaled (e.g. "amount", "seconds", "pct", "radius"). */
  scalesParam?: string;
  /** Present on `scaling` steps: stat or contextual key scaling the parameter (e.g. "fireRate", "attackRange", "lifesteal"). */
  scaleStat?: ScaleKey;
  /** Credits needed when P(after) > P(before); 0 otherwise. */
  cost: number;
  /** Credits refunded when P(after) < P(before), using rules.credits.sellRefund; 0 otherwise. */
  refund: number;
  /** Whole-build price P(after) in Credits. */
  price: number;
  /** Validated build ready to pass to `quote` or `commit`. */
  build: BuildRequest;
  /** Seconds remaining while this sell/downgrade step is locked after recent use, if sell-lock context was supplied. */
  lockedSeconds?: number;
  /** Human-readable explanation when `lockedSeconds > 0` (e.g. "Locked for 38s after use"). */
  lockedReason?: string;
  /** New Program definition (with unique id) for `programAdd`. */
  program?: ProgramDef;
  entryKind?: "active" | "passive";
  entrySummary?: string;
  entryFamily?: CatalogueFamily;
  entryDescription?: string;
  entryCounterplay?: string;
}

/** Optional live-match state passed to `buildCatalogue` / `programCatalogue` / `findStep` so sell/downgrade steps reflect post-use locks. */
export interface CatalogueOptions {
  /** Remaining post-use sell-lock seconds (> 0) per equipped Program id. */
  sellLockSeconds?: Record<string, number>;
  /** Remaining post-use sell-lock seconds (> 0) per Augment id locked by a recently used dependent Program. */
  sellLockAugmentSeconds?: Record<string, number>;
}

export interface StatEntry {
  id: string;
  stat: AugmentStat;
  label: string;
  unit: string;
  group: StatGroup;
  description?: string;
  counterplay?: string;
  tradeOff?: string;
  level: number;
  /** The stat's reference level (the range the balance was measured on). No cap: levels go on beyond it. */
  maxLevel: number;
  value: number;
  perLevel: number;
  up: CatalogueStep | null;
  down: CatalogueStep | null;
}

export interface ProgramCatalogue {
  id: string;
  name: string;
  kind: ProgramKind;
  price: number;
  amounts: ProgramAmountView[];
  /** Resolved value breakdowns for every valued parameter (amounts and scalable numeric parameters) in this Program. */
  values: ProgramValueView[];
  steps: CatalogueStep[];
  remove: CatalogueStep | null;
  /** Seconds remaining on this Program's post-use sell lock when lock context was supplied (0 or omitted when unlocked). */
  sellLockSeconds?: number;
}

export interface BuildCatalogue {
  price: number;
  standing: Standing;
  stats: StatEntry[];
  programs: ProgramCatalogue[];
  additions: CatalogueStep[];
  steps: CatalogueStep[];
}
