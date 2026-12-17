// Public entry point for the unified shop catalogue (data + pure functions).
import defaultCatalogue from "../../../../content/catalogue.json" with { type: "json" };
import type { CatalogueData } from "./types.ts";

export const DEFAULT_CATALOGUE: CatalogueData = defaultCatalogue as CatalogueData;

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
} from "./types.ts";

export {
  AMOUNT_PART_SPECS,
  amountPartCap,
  amountPartsOf,
  canonicalScaleJson,
  compactAmount,
  describeAmount,
  describeNodeValue,
  describeValue,
  fmtNum,
  fmtPct,
  fmtTrim,
  formatAmountPartShort,
  formatScaleShort,
  formatScaleTerm,
  isSameDimScale,
  paramScaleStep,
  programAmounts,
  programValues,
  tidyNumber,
} from "./scaling.ts";
export { addChildNode, cloneJson, freeProgramId, inertParamKeys, isPlainNode, isPlainObject, nodeAtPath, parseTreePath, removeNodeAt, walkTree } from "./tree.ts";
export { programCatalogue } from "./programSteps.ts";
export { additionSteps, buildCatalogue, findStep, statEntries } from "./offers.ts";
