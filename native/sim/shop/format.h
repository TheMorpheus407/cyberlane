// Shared formatting, incremental validation, and build-editing helpers for the shop catalogue.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/pass.h"
#include "sim/pricing/stats.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"

namespace cl::sim {

struct CatalogueData;
CL_ENUM_DECLARED(CatalogueFamily);
struct CatalogueStep;
struct ParamStepRule;
CL_ENUM_DECLARED(StepDirection);
CL_ENUM_DECLARED(StepKind);

CL_ENUM(CandidateMetaEntryKind, active, passive);

struct CandidateMeta {
  std::string id;
  StepKind kind;
  StepDirection direction;
  std::string label;
  std::string targetId;
  std::string path;
  std::string field;
  std::string block;
  std::string before;
  std::string after;
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  base::Opt<std::string> scalesParam = base::none;
  base::Opt<ScaleKey> scaleStat = base::none;
  base::Opt<base::Ref<ProgramDef>> program = base::none;
  base::Opt<CandidateMetaEntryKind> entryKind = base::none;
  base::Opt<std::string> entrySummary = base::none;
  base::Opt<CatalogueFamily> entryFamily = base::none;
  base::Opt<std::string> entryDescription = base::none;
  base::Opt<std::string> entryCounterplay = base::none;
};
CL_FIELDS(CandidateMeta, id, kind, direction, label, targetId, path, field, block, before, after, resolvedBefore, resolvedAfter, scalesParam,
          scaleStat, program, entryKind, entrySummary, entryFamily, entryDescription, entryCounterplay);

/** Pre-compiled build shared across all candidate steps in one catalogue or lookup call. */
struct CompiledShopBase {
  base::Ref<PriceContext> pc;
  base::Record<double> augments;
  /** Full compiled list (purchased followed by innate), matching `normaliseBuild`. */
  base::Array<base::Ref<CompiledProgram>> allPrograms;
  /** Purchased Programs only, in exact `baseReq.programs` order. */
  base::Array<base::Ref<CompiledProgram>> purchased;
  /** Reusable scratch copy of `purchased` for zero-allocation single-Program replacement pricing. */
  base::Array<base::Ref<CompiledProgram>> workPurchased;
  /** Innate Programs appended after purchased ones. */
  base::Array<base::Ref<CompiledProgram>> innate;
  base::Ref<BuildRequest> baseReq;
  double basePrice;
  base::Ref<Standing> standing;
  base::Ref<PriceBreakdown> breakdown;
  base::Set<std::string> reservedIds;
  /** Memoizes unchanged per-Program Pass 1/Pass 2 pricing across all steps of this catalogue call. */
  base::Ref<PriceBuildCache> priceCache;
  /** Total body-stat scaling parts across all equipped Programs in `baseReq`. */
  double totalScaleParts;
  /** When set (`findStep`), skip compilation and pricing for every step id other than this one. */
  base::Opt<std::string> onlyId = base::none;
};
CL_FIELDS(CompiledShopBase, pc, augments, allPrograms, purchased, workPurchased, innate, baseReq, basePrice, standing, breakdown, reservedIds,
          priceCache, totalScaleParts, onlyId);

base::Null<base::Ref<CompiledShopBase>> compileShopBase(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build,
                                                        base::Opt<std::string> onlyId = base::none);

double statValueOf(base::Ref<Standing> standing, std::string stat);

std::string humanize(std::string id);

std::string formatParamValue(double v, std::string unit);

base::Ref<ParamStepRule> ruleForParam(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> node,
                                      base::Ref<CatalogueData> data);

std::string amountLabel(std::string blockId, std::string key, base::Ref<CatalogueData> data);

std::string blockLabel(std::string blockId, base::Ref<CatalogueData> data);

/** Validates an Augment level step with zero Program recompilation. */
base::Null<base::Ref<CatalogueStep>> validateAugmentStep(base::Ref<CompiledShopBase> base_, base::Record<double> nextAug,
                                                         base::Ref<CandidateMeta> meta);

/** Validates removing one equipped Program with zero Program recompilation. */
base::Null<base::Ref<CatalogueStep>> validateRemoveStep(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<CandidateMeta> meta);

/** Validates adding a starter Program, reusing the cached compiled template when its id is unchanged. */
base::Null<base::Ref<CatalogueStep>> validateAddStep(base::Ref<CompiledShopBase> base_, base::Ref<ProgramDef> templateDef, std::string id,
                                                     base::Ref<CandidateMeta> meta);

/** Validates replacing a single Program, compiling only that Program rather than the entire build. */
base::Null<base::Ref<CatalogueStep>> validateProgramStep(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> edited,
                                                         base::Ref<CandidateMeta> meta);

/**
 * Fast-path validation for single-node scalar edits (Amount parts and node-level `scale` maps) whose structure,
 * charges, costs, triggers, and expansion are unchanged. Runs the exact node `check`, tree `checkProgram`, and
 * `priceBuild` without re-walking or re-cloning the whole Program tree.
 */
base::Null<base::Ref<CatalogueStep>> validateScalarProgramStep(base::Ref<CompiledShopBase> base_, double progIndex, double nodeIdx,
                                                               base::Record<base::Json> nextP, base::Opt<NodeScaleMap> nextScales,
                                                               base::Fn<base::Null<base::Ref<ProgramDef>>()> buildEditedDef,
                                                               base::Ref<CandidateMeta> meta);

struct ValidateLeafAddStepMeta {
  std::string id;
  StepKind kind;
  std::string label;
  std::string targetId;
  std::string path;
  std::string field;
  std::string block;
  std::string before;
  std::string after;
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  base::Opt<std::string> scalesParam = base::none;
  base::Opt<ScaleKey> scaleStat = base::none;
  base::Opt<base::Ref<ProgramDef>> program = base::none;
  base::Opt<CandidateMetaEntryKind> entryKind = base::none;
  base::Opt<std::string> entrySummary = base::none;
  base::Opt<CatalogueFamily> entryFamily = base::none;
  base::Opt<std::string> entryDescription = base::none;
  base::Opt<std::string> entryCounterplay = base::none;
};
CL_FIELDS(ValidateLeafAddStepMeta, id, kind, label, targetId, path, field, block, before, after, resolvedBefore, resolvedAfter, scalesParam,
          scaleStat, program, entryKind, entrySummary, entryFamily, entryDescription, entryCounterplay);

/**
 * Fast-path validation for appending one slotless, aimless leaf block (e.g. `cc.*`, `dmg.*`, `def.*`, `st.*`)
 * to an existing `many` slot below cast level, avoiding full `compileProgram` tree walks.
 */
base::Null<base::Ref<CatalogueStep>> validateLeafAddStep(base::Ref<CompiledShopBase> base_, double progIndex, double parentNodeIdx, std::string slot,
                                                         base::Record<base::Json> addNode, base::Ref<BlockSpec> addSpec, bool held,
                                                         base::Fn<base::Null<base::Ref<ProgramDef>>()> buildEditedDef,
                                                         base::Ref<ValidateLeafAddStepMeta> meta);

struct ValidateProgramTransformMeta {
  std::string id;
  StepKind kind;
  std::string label;
  std::string targetId;
  std::string path;
  std::string field;
  std::string block;
  std::string before;
  std::string after;
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  base::Opt<std::string> scalesParam = base::none;
  base::Opt<ScaleKey> scaleStat = base::none;
  base::Opt<base::Ref<ProgramDef>> program = base::none;
  base::Opt<CandidateMetaEntryKind> entryKind = base::none;
  base::Opt<std::string> entrySummary = base::none;
  base::Opt<CatalogueFamily> entryFamily = base::none;
  base::Opt<std::string> entryDescription = base::none;
  base::Opt<std::string> entryCounterplay = base::none;
};
CL_FIELDS(ValidateProgramTransformMeta, id, kind, label, targetId, path, field, block, before, after, resolvedBefore, resolvedAfter, scalesParam,
          scaleStat, program, entryKind, entrySummary, entryFamily, entryDescription, entryCounterplay);

/** Validates a mode/shape/rule switch on a single Program, choosing direction "down" on a pure refund. */
base::Null<base::Ref<CatalogueStep>> validateProgramTransform(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> edited,
                                                              base::Ref<ValidateProgramTransformMeta> meta);

}  // namespace cl::sim
