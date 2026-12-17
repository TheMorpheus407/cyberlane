// Public surface of the rules core.
export type {
  AttackData,
  AugmentData,
  BalanceData,
  DamageType,
  DroneType,
  MapCamp,
  MapCover,
  MapData,
  MapLane,
  MapStructure,
  ModeData,
  Point,
  StructureKind,
  TeamName,
  WalkShape,
} from "./content/data.ts";
export type { Rules } from "./content/rules.ts";
export { compileRules, cooldownTicks, mergeBalance } from "./content/rules.ts";
export type { MatchContext } from "./context.ts";
export { createContext, teamIndex, teamName, TIER } from "./context.ts";
export type { Build, DamageInstance, Entity, EntityKind, Player, SourceKind, Team, World } from "./types.ts";
export { ORDER_ATTACK, ORDER_MOVE, ORDER_NONE, TEAM_A, TEAM_B, TEAM_NEUTRAL, WINNER_DRAW, WINNER_NONE } from "./types.ts";
export { createWorld } from "./world/world.ts";
export { addEntity, getEntity, inAttackRange, seenByTeam } from "./world/entity.ts";
export type { Grid } from "./world/grid.ts";
export { buildGrid, cellAt, coverAt, isNav, isOpen, lineClear, navMaskFor, nearestNavCell } from "./world/grid.ts";
export { createPathScratch, findPath, pathLength } from "./world/pathfind.ts";
export type { BuildRequest, Command, CommandEnvelope } from "./systems/commands.ts";
export { applyCommands, currentWindow, isWellFormed, resubmitEnvelope, submitCommand } from "./systems/commands.ts";
export type { SimEvent, StructureChange, ViewEvent } from "./systems/events.ts";
export { atWindowBoundary, refreshDerived, step } from "./systems/step.ts";
export { createDrone, siegeCount } from "./systems/drones.ts";
export { applyDamage, applyDamageQueue } from "./systems/damage.ts";
export { grantCredits, passiveCreditsAt } from "./systems/economy.ts";
export { inOwnBase } from "./systems/respawn.ts";
export { exposedByAct, hiddenFromEnemies, sourceSees, teamSees, visionCover } from "./systems/vision.ts";
export { attackBlockReason } from "./systems/targeting.ts";
export { ATTACK_WINDUP_TICKS } from "./systems/swing.ts";
export { setGoal } from "./systems/movement.ts";
export { hashWorld } from "./systems/hashState.ts";
export type { BuildProblem, NormalisedBuild, Quote, QuoteRef } from "./systems/transaction.ts";
export {
  applyBuild,
  buildPrice,
  canShop,
  commitBuild,
  currentPrice,
  dependentAugments,
  explainBuild,
  innatePrograms,
  lockedAugmentFloors,
  normaliseBuild,
  programSellLockUntil,
  quoteBuild,
  reservedAugments,
  retainedPrograms,
} from "./systems/transaction.ts";
// ---- M3: Programs and pricing
export type { AugmentStat, PricingCoefficient, PricingData, ProgramSettings } from "./content/data.ts";
export { DEFAULT_PRICING } from "./context.ts";
export type {
  Amount,
  BlockSpec,
  BodyScaleKey,
  CNode,
  CompiledProgram,
  Exec,
  FxCtx,
  NodeScaleMap,
  ParamSpec,
  ProgramDef,
  ProgramState,
  Rt,
  ScaleKey,
  SlotSpec,
  Standing,
  Status,
  StatusKind,
} from "./programs/types.ts";
export { blankCtx } from "./programs/types.ts";
export type { BodyScaleStatSpec, StatDimension } from "./programs/scaling.ts";
export {
  AMOUNT_KEYS,
  BODY_SCALE_KEYS,
  BODY_SCALE_MAP,
  BODY_SCALE_STATS,
  MAX_BUILD_SCALE_PARTS,
  MAX_PARAM_SCALE_PARTS,
  amountScaledCap,
  capAmountScaled,
  countProgramScaleParts,
  emptyAmount,
  evalScaledParam,
  isScalableNumberParam,
  numericParamCap,
  readStandingStat,
  scaleCoeffMax,
  scaledParamCap,
} from "./programs/scaling.ts";
export type { UptimeBucket, UptimeRule } from "./programs/uptime.ts";
export { UPTIME_BUCKETS, UPTIME_RULES, observedUptimeTicks } from "./programs/uptime.ts";
export type { RegisterEntry, RegisterState } from "./programs/registry.ts";
export { BLOCKS, blockRegister } from "./programs/registry.ts";
export type { CompileResult } from "./programs/validate.ts";
export { checkBuild, compileProgram } from "./programs/validate.ts";
export type { CastCommand } from "./programs/runtime.ts";
export { castProgram, equipPrograms, newExec, queueNode, updatePrograms } from "./programs/runtime.ts";
export { lineageOf } from "./programs/lineage.ts";
export type { Lineage } from "./programs/lineage.ts";
export { lineSafeDistance } from "./programs/blocks/del.ts";
export { COPY_OVER_BUDGET_SHARE } from "./programs/blocks/interference.ts";
export type { PriceBreakdown, PriceContext, PriceLine, ProgramPrice } from "./pricing/price.ts";
export { createPriceContext, priceBuild, provisionalCoefficients, standingStats } from "./pricing/price.ts";
export { safeDistance } from "./pricing/reference.ts";
export type { Preview } from "./pricing/preview.ts";
export { createPreview } from "./pricing/preview.ts";
// ---- Shop catalogue and scaling breakdowns
export type {
  AmountBreakdown,
  AmountScaleKey,
  AmountStepMeta,
  AmountTermView,
  BlockAdditionRule,
  BuildCatalogue,
  CatalogueData,
  CatalogueFamily,
  CatalogueOptions,
  CatalogueProgramEntry,
  CatalogueStep,
  ParamStepRule,
  PlainNode,
  ProgramAmountView,
  ProgramCatalogue,
  ProgramValueView,
  StatEntry,
  StatGroup,
  StatMeta,
  StepDirection,
  StepKind,
  ValueBreakdown,
  ValueTermView,
} from "./shop/index.ts";
export {
  AMOUNT_PART_SPECS,
  DEFAULT_CATALOGUE,
  additionSteps,
  amountPartCap,
  amountPartsOf,
  buildCatalogue,
  canonicalScaleJson,
  compactAmount,
  describeAmount,
  describeNodeValue,
  describeValue,
  findStep,
  fmtNum,
  fmtPct,
  fmtTrim,
  formatAmountPartShort,
  formatScaleShort,
  formatScaleTerm,
  freeProgramId,
  inertParamKeys,
  isSameDimScale,
  paramScaleStep,
  programAmounts,
  programCatalogue,
  programValues,
  statEntries,
  tidyNumber,
  walkTree,
} from "./shop/index.ts";
export type { BuildView, CastingView, EffectView, ProgramStateView, ZoneView } from "./view/view.ts";
export { CC_AIRBORNE, CC_ROOT, CC_STUN } from "./types.ts";
export { mitigate } from "./systems/damage.ts";
export { respawnDelay } from "./systems/respawn.ts";
export type { EntityView, PlayerInfo, PlayerView, SelfView, StructureView, TeamView, ViewTeam } from "./view/view.ts";
export { buildPlayerView, buildTeamView } from "./view/view.ts";
// ---- M5: neutral objectives
export type { BuffData, ObjectiveUnitData, RelayData, WreckerData } from "./content/data.ts";
export type { HeldBuff, RelayState, WreckerState } from "./types.ts";
export type { BuffView, ObjectiveView } from "./view/view.ts";
export type { ObjectiveChange } from "./systems/events.ts";
export { grantPrograms, revokePrograms } from "./programs/runtime.ts";
export { dropPickup, grantBuff, inRelaySight, spawnMech, wreckerLane } from "./systems/objectives.ts";
export { teamEarned } from "./systems/economy.ts";
export type { Prng } from "./math/prng.ts";
export { createPrng } from "./math/prng.ts";
export { createHasher } from "./math/hash.ts";
