// Shared formatting, incremental validation, and build-editing helpers for the shop catalogue.
#include "sim/shop/format.h"

#include "sim/content/rules.h"
#include "sim/pricing/pass.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/shop/scaling.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"

namespace cl::sim {

namespace {
struct DeltaCreditsResult;
struct CompileAndPriceReplacementResult;
struct LeafParamCacheEntry;
}  // namespace

static base::WeakMap<base::Ref<Rules>, base::WeakMap<base::Ref<ProgramDef>, base::Null<base::Ref<CompiledProgram>>>> templateCompileCache();
static base::Null<base::Ref<CompiledProgram>> compileCachedTemplate(base::Ref<Rules> rules, base::Ref<ProgramDef> def);
static double defaultStepSize(base::Ref<ParamSpecNumber> ps);
static base::Ref<DeltaCreditsResult> deltaCredits(base::Ref<PriceContext> pc, double before, double after);
static base::Ref<BuildRequest> canonicalRequest(base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> programs);
static base::Null<base::Ref<CompileAndPriceReplacementResult>> compileAndPriceReplacement(base::Ref<CompiledShopBase> base_, double progIndex,
                                                                                          base::Ref<ProgramDef> edited);
static base::WeakMap<base::Record<base::Json>, base::Ref<LeafParamCacheEntry>> leafParamCache();
static base::Null<base::Record<base::Json>> cachedLeafParams(base::Record<base::Json> rawNode, base::Ref<BlockSpec> spec, bool held);

static base::WeakMap<base::Ref<Rules>, base::WeakMap<base::Ref<ProgramDef>, base::Null<base::Ref<CompiledProgram>>>> templateCompileCache() {
  static thread_local const base::WeakMap<base::Ref<Rules>, base::WeakMap<base::Ref<ProgramDef>, base::Null<base::Ref<CompiledProgram>>>> value;
  return value;
}

static base::Null<base::Ref<CompiledProgram>> compileCachedTemplate(base::Ref<Rules> rules, base::Ref<ProgramDef> def) {
  auto byDef = templateCompileCache().get(rules);
  if (!byDef) {
    byDef = base::WeakMap<base::Ref<ProgramDef>, base::Null<base::Ref<CompiledProgram>>>{};
    templateCompileCache().set(rules, *byDef);
  }
  const auto hit = byDef->get(def);
  if (hit.has()) return *hit;
  const auto r = compileProgram(base::toJson(def), BLOCKS(), rules->programs);
  const auto compiled = r->program;
  byDef->set(def, compiled);
  return compiled;
}

base::Null<base::Ref<CompiledShopBase>> compileShopBase(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Opt<std::string> onlyId) {
  const auto normResult = normaliseBuild(pc->rules, base::toJson(build));
  if (normResult.is<BuildProblem>()) return base::none;
  const auto norm = normResult.as<NormalisedBuild>();
  const auto priceCache = createPriceCache();
  const auto breakdown = priceBuild(pc, norm->augments, norm->programs, {}, priceCache);
  priceCache->recording = false;
  const base::Array<base::Ref<CompiledProgram>> purchased;
  const base::Array<base::Ref<CompiledProgram>> innate;
  for (const auto& p : norm->programs) {
    if (p->innate == true)
      innate.push(p);
    else
      purchased.push(p);
  }
  const base::Set<std::string> reservedIds;
  for (const auto& p : innatePrograms(pc->rules)) reservedIds.add(p->id);
  const auto baseReq = canonicalRequest(norm->augments, norm->programs);
  double totalScaleParts = 0;
  for (double i = 0; i < norm->programs.length(); i++) totalScaleParts += countProgramScaleParts(norm->programs[i]->nodes);
  return base::make<CompiledShopBase>({.pc = pc,
                                       .augments = norm->augments,
                                       .allPrograms = norm->programs,
                                       .purchased = purchased,
                                       .workPurchased = purchased.slice(),
                                       .innate = innate,
                                       .baseReq = baseReq,
                                       .basePrice = breakdown->total,
                                       .standing = breakdown->standing,
                                       .breakdown = breakdown,
                                       .reservedIds = reservedIds,
                                       .priceCache = priceCache,
                                       .totalScaleParts = totalScaleParts,
                                       .onlyId = onlyId});
}

double statValueOf(base::Ref<Standing> standing, std::string stat) {
  if (stat == "attackDamage") return standing->weaponPower;
  if (stat == "attacksPerSecond") return standing->fireRate;
  if (stat == "attackRange") return standing->attackRange;
  if (stat == "projectileSpeed") return standing->projectileSpeed;
  if (stat == "critChance") return standing->critChance;
  if (stat == "lifesteal") return standing->lifesteal;
  if (stat == "kineticPen") return standing->kineticPen;
  if (stat == "techPen") return standing->techPen;
  if (stat == "integrity") return standing->integrity;
  if (stat == "regen") return standing->regen;
  if (stat == "plating") return standing->plating;
  if (stat == "firewall") return standing->firewall;
  if (stat == "radius") return standing->radius;
  if (stat == "resilience") return standing->resilience;
  if (stat == "healPower") return standing->healPower;
  if (stat == "moveSpeed") return standing->moveSpeed;
  if (stat == "visionRange") return standing->visionRange;
  if (stat == "compute") return standing->compute;
  if (stat == "bandwidth") return standing->bandwidth;
  if (stat == "bandwidthRegen") return standing->bandwidthRegen;
  if (stat == "energy") return standing->energy;
  if (stat == "energyRegen") return standing->energyRegen;
  if (stat == "rechargeHaste") return standing->rechargeHaste;
  return 0;
}

std::string humanize(std::string id) {
  const auto spaced = base::trim(base::toLowerCase(base::RegExp("([a-z0-9])([A-Z])", "g").replace(base::RegExp("_", "g").replace(id, " "), "$1 $2")));
  return base::toUpperCase(base::charAt(spaced, 0)) + base::slice(spaced, 1);
}

std::string formatParamValue(double v, std::string unit) {
  if (base::startsWith(unit, "share")) return base::cat(fmtPct(v), base::slice(unit, 5));
  if (unit == "degrees") return base::cat(fmtNum(v), "°");
  return !unit.empty() ? base::cat(fmtNum(v), " ", unit) : fmtNum(v);
}

static double defaultStepSize(base::Ref<ParamSpecNumber> ps) {
  if (ps->integer == true) return 1;
  const double span = ps->max - ps->min;
  if (span <= 0.5) return 0.05;
  if (span <= 2) return 0.1;
  if (span <= 20) return 0.5;
  if (span <= 200) return 1;
  return 10;
}

base::Ref<ParamStepRule> ruleForParam(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> node,
                                      base::Ref<CatalogueData> data) {
  const auto known = data->paramSteps.get(base::cat(blockId, ".", key));
  double step = known ? known->step : defaultStepSize(ps);
  if ((blockId == "st.buff" || blockId == "st.debuff") && (key == "amount" || key == "perStack")) {
    const auto statValue = node.get("stat");
    const std::string stat = statValue.has() && statValue->isString() ? statValue->asString() : "";
    const auto byStat = data->statParamSteps.get(stat);
    if (byStat.has()) step = *byStat;
  }
  return base::make<ParamStepRule>({.step = step,
                                    .invert = known && known->invert == true,
                                    .zeroIsMax = known && known->zeroIsMax == true ? base::Opt<bool>(true) : base::none,
                                    .zeroLabel = known && known->zeroIsMax == true ? known->zeroLabel : base::none,
                                    .label = known ? known->label : humanize(key)});
}

std::string amountLabel(std::string blockId, std::string key, base::Ref<CatalogueData> data) {
  if (key == "flat") {
    if (blockId == "dmg.direct") return "Damage";
    if (blockId == "dmg.dot") return "Damage/s";
    if (blockId == "def.heal") return "Heal";
    if (blockId == "def.shield") return "Shield";
  }
  const auto amountStep = data->amountSteps.get(key);
  return amountStep ? amountStep->label : humanize(key);
}

std::string blockLabel(std::string blockId, base::Ref<CatalogueData> data) {
  const auto spec = BLOCKS().get(blockId);
  const auto specLabel = spec ? spec->label : base::none;
  if (specLabel.has() && !specLabel->empty()) return *specLabel;
  const auto add = data->additions.find([&](base::Ref<BlockAdditionRule> a) { return a->node->block == blockId; });
  if (add) return add->label;
  const auto tail = base::indexOf(blockId, ".") >= 0 ? base::slice(blockId, base::indexOf(blockId, ".") + 1) : blockId;
  return humanize(tail);
}

namespace {
struct DeltaCreditsResult {
  double cost;
  double refund;
};
CL_FIELDS(DeltaCreditsResult, cost, refund);
}  // namespace

static base::Ref<DeltaCreditsResult> deltaCredits(base::Ref<PriceContext> pc, double before, double after) {
  const double cost = base::max(0, after - before);
  const double refund = before > after ? base::floor(pc->rules->credits->sellRefund * (before - after)) : 0;
  return base::make<DeltaCreditsResult>({.cost = cost, .refund = refund});
}

static base::Ref<BuildRequest> canonicalRequest(base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> programs) {
  const base::Array<base::Ref<ProgramDef>> purchased;
  for (const auto& p : programs)
    if (p->innate != true) purchased.push(p->def);
  return base::make<BuildRequest>({.augments = augments.clone(), .programs = purchased});
}

/** Validates an Augment level step with zero Program recompilation. */
base::Null<base::Ref<CatalogueStep>> validateAugmentStep(base::Ref<CompiledShopBase> base_, base::Record<double> nextAug,
                                                         base::Ref<CandidateMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const double after = priceBuild(base_->pc, nextAug, base_->allPrograms, {}, base_->priceCache, true)->total;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = meta->direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = after,
       .build = base::make<BuildRequest>({.augments = nextAug.clone(), .programs = base_->baseReq->programs.orElse({}).slice()}),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

/** Validates removing one equipped Program with zero Program recompilation. */
base::Null<base::Ref<CatalogueStep>> validateRemoveStep(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<CandidateMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto nextPurchased = base_->purchased.slice();
  nextPurchased.splice(progIndex, 1);
  const auto nextAll = base_->innate.length() > 0 ? nextPurchased.concat(base_->innate) : nextPurchased;
  const double after = priceBuild(base_->pc, base_->augments, nextAll, {}, base_->priceCache, true)->total;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = meta->direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = after,
       .build = canonicalRequest(base_->augments, nextAll),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

/** Validates adding a starter Program, reusing the cached compiled template when its id is unchanged. */
base::Null<base::Ref<CatalogueStep>> validateAddStep(base::Ref<CompiledShopBase> base_, base::Ref<ProgramDef> templateDef, std::string id,
                                                     base::Ref<CandidateMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto rules = base_->pc->rules;
  if (base_->purchased.length() >= rules->programs->maxProgramsPerBuild) return base::none;
  if (base_->reservedIds.has(id)) return base::none;
  base::Null<base::Ref<CompiledProgram>> compiled;
  if (id == templateDef->id) {
    compiled = compileCachedTemplate(rules, templateDef);
  } else {
    const auto def = base::make<ProgramDef>(*templateDef);
    def->id = id;
    const auto r = compileProgram(base::toJson(def), BLOCKS(), rules->programs, true);
    compiled = r->program;
  }
  if (!compiled) return base::none;
  const auto nextPurchased = base_->purchased.concat(base::Array<base::Ref<CompiledProgram>>{*compiled});
  if (checkBuild(nextPurchased, rules->programs).length() > 0) return base::none;
  const auto nextAll = base_->innate.length() > 0 ? nextPurchased.concat(base_->innate) : nextPurchased;
  const double after = priceBuild(base_->pc, base_->augments, nextAll, {}, base_->priceCache, true)->total;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = meta->direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = after,
       .build = canonicalRequest(base_->augments, nextAll),
       .program = compiled->def,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

namespace {
struct CompileAndPriceReplacementResult {
  double after;
  base::Ref<ProgramDef> def;
};
CL_FIELDS(CompileAndPriceReplacementResult, after, def);
}  // namespace

static base::Null<base::Ref<CompileAndPriceReplacementResult>> compileAndPriceReplacement(base::Ref<CompiledShopBase> base_, double progIndex,
                                                                                          base::Ref<ProgramDef> edited) {
  const auto rules = base_->pc->rules;
  const auto r = compileProgram(base::toJson(edited), BLOCKS(), rules->programs, true);
  if (!r->program) return base::none;
  if (base_->reservedIds.has(r->program->id)) return base::none;
  const auto orig = base_->purchased[progIndex];
  const double origScale = orig->scaleParts.has() ? *orig->scaleParts : countProgramScaleParts(orig->nodes);
  const double nextScale = r->program->scaleParts.has() ? *r->program->scaleParts : countProgramScaleParts(r->program->nodes);
  if (base_->totalScaleParts - origScale + nextScale > MAX_BUILD_SCALE_PARTS) return base::none;
  const auto work = base_->workPurchased;
  work.set(progIndex, *r->program);
  const bool needsCycleOrIdCheck =
      r->program->id != orig->id || r->program->proc > 0 || (r->program->trigger && r->program->trigger->spec->listens == "hit");
  if (needsCycleOrIdCheck && checkBuild(work, rules->programs).length() > 0) {
    work.set(progIndex, orig);
    return base::none;
  }
  const double after = priceBuild(base_->pc, base_->augments, work, {}, base_->priceCache, true)->total;
  work.set(progIndex, orig);
  return base::make<CompileAndPriceReplacementResult>({.after = after, .def = r->program->def});
}

/** Validates replacing a single Program, compiling only that Program rather than the entire build. */
base::Null<base::Ref<CatalogueStep>> validateProgramStep(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> edited,
                                                         base::Ref<CandidateMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto priced = compileAndPriceReplacement(base_, progIndex, edited);
  if (!priced) return base::none;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, priced->after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  const auto nextDefs = base_->baseReq->programs.orElse({}).slice();
  nextDefs.set(progIndex, priced->def);
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = meta->direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = priced->after,
       .build = base::make<BuildRequest>({.augments = base_->augments.clone(), .programs = nextDefs}),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

/**
 * Fast-path validation for single-node scalar edits (Amount parts and node-level `scale` maps) whose structure,
 * charges, costs, triggers, and expansion are unchanged. Runs the exact node `check`, tree `checkProgram`, and
 * `priceBuild` without re-walking or re-cloning the whole Program tree.
 */
base::Null<base::Ref<CatalogueStep>> validateScalarProgramStep(base::Ref<CompiledShopBase> base_, double progIndex, double nodeIdx,
                                                               base::Record<base::Json> nextP, base::Opt<NodeScaleMap> nextScales,
                                                               base::Fn<base::Null<base::Ref<ProgramDef>>()> buildEditedDef,
                                                               base::Ref<CandidateMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto origProg = base_->purchased.get(progIndex);
  const auto origNode = origProg ? origProg->nodes.get(nodeIdx) : base::none;
  if (!origProg || !origNode) return base::none;
  const auto patchedNode = base::make<CNode>(**origNode);
  patchedNode->p = nextP;
  patchedNode->scales = nextScales;
  const double nextNodeParts = countNodeScaleParts(patchedNode);
  const double origNodeParts = countNodeScaleParts(*origNode);
  const double nextProgParts =
      (origProg->scaleParts.has() ? *origProg->scaleParts : countProgramScaleParts(origProg->nodes)) - origNodeParts + nextNodeParts;
  if (base_->totalScaleParts - (origProg->scaleParts.has() ? *origProg->scaleParts : countProgramScaleParts(origProg->nodes)) + nextProgParts >
      MAX_BUILD_SCALE_PARTS) {
    return base::none;
  }
  const auto patchedNodes = origProg->nodes.slice();
  patchedNodes.set(nodeIdx, patchedNode);
  bool invalid = false;
  const auto onErr = [&](std::string) {
    invalid = true;
  };
  if (patchedNode->spec->check) {
    (*patchedNode->spec->check)(patchedNode, patchedNodes, onErr);
    if (invalid) return base::none;
  }
  for (double i = 0; i < patchedNodes.length(); i++) {
    const auto n = patchedNodes[i];
    if (n->spec->checkProgram) {
      (*n->spec->checkProgram)(n, patchedNodes, onErr);
      if (invalid) return base::none;
    }
  }
  bool hasScales = nextScales.has();
  if (!hasScales && origProg->hasScales == true) {
    for (double i = 0; i < patchedNodes.length(); i++) {
      if (patchedNodes[i]->scales.has()) {
        hasScales = true;
        break;
      }
    }
  }
  auto sources = origProg->sources;
  if (origNode->spec->category == Category::source && sources.length() > 0) {
    sources = sources.map([&](base::Ref<CNode> s) { return s->idx == nodeIdx ? patchedNode : s; });
  }
  const auto trigger = origProg->trigger && origProg->trigger->idx == nodeIdx ? base::Null<base::Ref<CNode>>(patchedNode) : origProg->trigger;
  const auto recast = origProg->recast && origProg->recast->idx == nodeIdx ? base::Null<base::Ref<CNode>>(patchedNode) : origProg->recast;
  const auto patchedProg = base::make<CompiledProgram>(**origProg);
  patchedProg->nodes = patchedNodes;
  patchedProg->sources = sources;
  patchedProg->trigger = trigger;
  patchedProg->recast = recast;
  patchedProg->hasScales = hasScales;
  patchedProg->scaleParts = nextProgParts;
  const auto work = base_->workPurchased;
  work.set(progIndex, patchedProg);
  const double after = priceBuild(base_->pc, base_->augments, work, {}, base_->priceCache, true)->total;
  work.set(progIndex, *origProg);
  const auto editedDef = buildEditedDef();
  if (!editedDef) return base::none;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  const auto nextDefs = base_->baseReq->programs.orElse({}).slice();
  nextDefs.set(progIndex, *editedDef);
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = meta->direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = after,
       .build = base::make<BuildRequest>({.augments = base_->augments.clone(), .programs = nextDefs}),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

namespace {
struct LeafParamCacheEntry {
  base::Null<base::Record<base::Json>> normal;
  base::Null<base::Record<base::Json>> held;
};
CL_FIELDS(LeafParamCacheEntry, normal, held);
}  // namespace

static base::WeakMap<base::Record<base::Json>, base::Ref<LeafParamCacheEntry>> leafParamCache() {
  static thread_local const base::WeakMap<base::Record<base::Json>, base::Ref<LeafParamCacheEntry>> value;
  return value;
}

static base::Null<base::Record<base::Json>> cachedLeafParams(base::Record<base::Json> rawNode, base::Ref<BlockSpec> spec, bool held) {
  auto entry = leafParamCache().get(rawNode);
  if (!entry) {
    const auto normal = compileLeafParams(rawNode, spec);
    base::Null<base::Record<base::Json>> heldParams;
    if (rawNode.has("seconds")) {
      const auto copy = rawNode.clone();
      copy.del("seconds");
      heldParams = compileLeafParams(copy, spec);
    } else {
      heldParams = normal;
    }
    entry = base::make<LeafParamCacheEntry>({.normal = normal, .held = heldParams});
    leafParamCache().set(rawNode, *entry);
  }
  return held ? entry->held : entry->normal;
}

/**
 * Fast-path validation for appending one slotless, aimless leaf block (e.g. `cc.*`, `dmg.*`, `def.*`, `st.*`)
 * to an existing `many` slot below cast level, avoiding full `compileProgram` tree walks.
 */
base::Null<base::Ref<CatalogueStep>> validateLeafAddStep(base::Ref<CompiledShopBase> base_, double progIndex, double parentNodeIdx, std::string slot,
                                                         base::Record<base::Json> addNode, base::Ref<BlockSpec> addSpec, bool held,
                                                         base::Fn<base::Null<base::Ref<ProgramDef>>()> buildEditedDef,
                                                         base::Ref<ValidateLeafAddStepMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto rules = base_->pc->rules;
  const auto origProg = base_->purchased.get(progIndex);
  const auto parentNode = origProg ? origProg->nodes.get(parentNodeIdx) : base::none;
  if (!origProg || !parentNode) return base::none;
  if (origProg->nodes.length() >= rules->programs->maxNodesPerProgram) return base::none;
  if (parentNode->chain.length() >= 12) return base::none;
  const auto ss = parentNode->spec->slots.get(slot);
  if (!ss || !ss->many || ss->accepts.indexOf(addSpec->category) < 0) return base::none;
  const auto p = cachedLeafParams(addNode, addSpec, held);
  if (!p) return base::none;
  const bool unit = ss->target == SlotSpecTarget::unit ? true : ss->target == SlotSpecTarget::none ? false : parentNode->hasUnit;
  if (addSpec->category == Category::effect && addSpec->hostile == true && !unit) return base::none;

  const double newIdx = origProg->nodes.length();
  const auto prevKids = parentNode->kids.get(slot).orElse({});
  const double childIndex = prevKids.length();
  const auto nextChain = parentNode->chain.slice();
  nextChain.push(addSpec->id);
  const auto childNode = base::make<CNode>({.idx = newIdx,
                                            .parent = parentNodeIdx,
                                            .slot = base::cat(slot, "[", childIndex, "]"),
                                            .block = addSpec->id,
                                            .spec = addSpec,
                                            .p = *p,
                                            .kids = {},
                                            .chain = nextChain,
                                            .path = base::cat(parentNode->path, ".", slot, "[", childIndex, "]"),
                                            .hasUnit = unit,
                                            .atCast = false});
  const double addedParts = countNodeScaleParts(childNode);
  const double origScale = origProg->scaleParts.has() ? *origProg->scaleParts : countProgramScaleParts(origProg->nodes);
  if (addedParts > 0 && base_->totalScaleParts + addedParts > MAX_BUILD_SCALE_PARTS) return base::none;

  const auto nextKids = prevKids.slice();
  nextKids.push(newIdx);
  const auto patchedParent = base::make<CNode>(**parentNode);
  patchedParent->kids = parentNode->kids.clone();
  patchedParent->kids.set(slot, nextKids);
  const auto patchedNodes = origProg->nodes.slice();
  patchedNodes.set(parentNodeIdx, patchedParent);
  patchedNodes.push(childNode);

  bool invalid = false;
  const auto onErr = [&](std::string) {
    invalid = true;
  };
  if (childNode->spec->check) {
    (*childNode->spec->check)(childNode, patchedNodes, onErr);
    if (invalid) return base::none;
  }
  if (patchedParent->spec->check) {
    (*patchedParent->spec->check)(patchedParent, patchedNodes, onErr);
    if (invalid) return base::none;
  }
  for (double i = 0; i < patchedNodes.length(); i++) {
    const auto n = patchedNodes[i];
    if (n->spec->checkProgram) {
      (*n->spec->checkProgram)(n, patchedNodes, onErr);
      if (invalid) return base::none;
    }
  }
  const double exp = expansion(patchedNodes, patchedNodes[0]);
  if (exp > rules->programs->expansionLimit) return base::none;

  const auto b = addSpec->id;
  const bool hasPass1Stats = origProg->hasPass1Stats == true || b == "st.buff" || b == "mob.haste" || b == "frm.stance" || b == "st.steal";
  const auto trigger = origProg->trigger && origProg->trigger->idx == parentNodeIdx ? base::Null<base::Ref<CNode>>(patchedParent) : origProg->trigger;
  const auto recast = origProg->recast && origProg->recast->idx == parentNodeIdx ? base::Null<base::Ref<CNode>>(patchedParent) : origProg->recast;
  const auto patchedProg = base::make<CompiledProgram>(**origProg);
  patchedProg->nodes = patchedNodes;
  patchedProg->trigger = trigger;
  patchedProg->recast = recast;
  patchedProg->expansion = exp;
  patchedProg->scaleParts = origScale + addedParts;
  patchedProg->hasPass1Stats = hasPass1Stats;
  const auto work = base_->workPurchased;
  work.set(progIndex, patchedProg);
  const double after = priceBuild(base_->pc, base_->augments, work, {}, base_->priceCache, true)->total;
  work.set(progIndex, *origProg);
  const auto editedDef = buildEditedDef();
  if (!editedDef) return base::none;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  const auto direction = refund > 0 && cost == 0 ? StepDirection::down : StepDirection::up;
  const auto nextDefs = base_->baseReq->programs.orElse({}).slice();
  nextDefs.set(progIndex, *editedDef);
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = after,
       .build = base::make<BuildRequest>({.augments = base_->augments.clone(), .programs = nextDefs}),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

/** Validates a mode/shape/rule switch on a single Program, choosing direction "down" on a pure refund. */
base::Null<base::Ref<CatalogueStep>> validateProgramTransform(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> edited,
                                                              base::Ref<ValidateProgramTransformMeta> meta) {
  if (base_->onlyId.has() && meta->id != *base_->onlyId) return base::none;
  const auto priced = compileAndPriceReplacement(base_, progIndex, edited);
  if (!priced) return base::none;
  const auto deltaCreditsResult = deltaCredits(base_->pc, base_->basePrice, priced->after);
  const double cost = deltaCreditsResult->cost;
  const double refund = deltaCreditsResult->refund;
  const auto direction = refund > 0 && cost == 0 ? StepDirection::down : StepDirection::up;
  const auto nextDefs = base_->baseReq->programs.orElse({}).slice();
  nextDefs.set(progIndex, priced->def);
  return base::make<CatalogueStep>(
      {.id = meta->id,
       .kind = meta->kind,
       .direction = direction,
       .label = meta->label,
       .targetId = meta->targetId,
       .path = meta->path,
       .field = meta->field,
       .block = meta->block,
       .before = meta->before,
       .after = meta->after,
       .resolvedBefore = meta->resolvedBefore,
       .resolvedAfter = meta->resolvedAfter,
       .scalesParam = meta->scalesParam,
       .scaleStat = meta->scaleStat,
       .cost = cost,
       .refund = refund,
       .price = priced->after,
       .build = base::make<BuildRequest>({.augments = base_->augments.clone(), .programs = nextDefs}),
       .program = meta->program,
       .entryKind = meta->entryKind.has() ? base::enumFrom<CatalogueStepEntryKind>(base::str(*meta->entryKind)) : base::none,
       .entrySummary = meta->entrySummary,
       .entryFamily = meta->entryFamily,
       .entryDescription = meta->entryDescription,
       .entryCounterplay = meta->entryCounterplay});
}

}  // namespace cl::sim
