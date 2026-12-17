// Top-level shop catalogue views: all body stats, addable Programs/Daemons, full build catalogue, and step lookup.
#include "sim/shop/offers.h"

#include "sim/content/statLimits.h"
#include "sim/shop/format.h"
#include "sim/shop/programSteps.h"
#include "sim/shop/scaling.h"
#include "sim/shop/tree.h"
#include "sim/systems/transaction.h"

namespace cl::sim {

static base::Null<base::Ref<CatalogueStep>> makeStatStep(base::Ref<CompiledShopBase> base_, std::string id, StepDirection dir,
                                                         base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options = base::none);
static base::Array<base::Ref<StatEntry>> statEntriesFromBase(base::Ref<CompiledShopBase> base_, base::Ref<CatalogueData> data,
                                                             base::Opt<base::Ref<CatalogueOptions>> options = base::none);
static base::Array<base::Ref<CatalogueStep>> additionStepsFromBase(base::Ref<CompiledShopBase> base_, base::Ref<CatalogueData> data);

static base::Null<base::Ref<CatalogueStep>> makeStatStep(base::Ref<CompiledShopBase> base_, std::string id, StepDirection dir,
                                                         base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options) {
  const auto stepId = base::cat("stat:", id, ":", base::str(dir));
  if (base_->onlyId.has() && stepId != *base_->onlyId) return base::none;
  const auto aug = base_->pc->rules->augments.get(id);
  if (!aug) return base::none;
  const double level = base_->augments.get(id).orElse(0);
  const double nextLv = dir == StepDirection::up ? level + 1 : level - 1;
  if (nextLv < 0 || nextLv > MAX_AUGMENT_LEVEL) return base::none;
  const auto meta = data->stats.has(id) ? data->stats[id] : base::make<StatMeta>({.label = humanize(id), .unit = "", .group = StatGroup::utility});
  const double value = tidyNumber(statValueOf(base_->standing, base::str(aug->stat)));
  const auto suffix = !meta->unit.empty() ? base::cat(" ", meta->unit) : "";
  const auto nextAug = base_->augments.clone();
  nextAug.set(id, nextLv);
  const auto nextStanding = standingStats(base_->pc->rules, nextAug);
  const double nextVal = tidyNumber(statValueOf(nextStanding, base::str(aug->stat)));
  const auto step = validateAugmentStep(base_, nextAug,
                                        base::make<CandidateMeta>({
                                            .id = stepId,
                                            .kind = StepKind::stat,
                                            .direction = dir,
                                            .label = meta->label,
                                            .targetId = id,
                                            .path = "",
                                            .field = id,
                                            .block = "",
                                            .before = base::cat(fmtNum(value), suffix),
                                            .after = base::cat(fmtNum(nextVal), suffix),
                                        }));
  // Levels have no cap. A level up is not offered only where it would change nothing, so that the price of the
  // build does not move: the stat sits on its limit (a critical strike share of 100 %, the widest chassis the
  // map lets through) or so close to it that the step is worth less than a Credit.
  if (!step || (dir == StepDirection::up && step->cost < 1)) return base::none;
  const double augLock =
      dir == StepDirection::down ? (options && options->sellLockAugmentSeconds ? options->sellLockAugmentSeconds->get(id).orElse(0) : 0) : 0;
  return augLock > 0 ? applySellLockToStep(*step, augLock) : *step;
}

static base::Array<base::Ref<StatEntry>> statEntriesFromBase(base::Ref<CompiledShopBase> base_, base::Ref<CatalogueData> data,
                                                             base::Opt<base::Ref<CatalogueOptions>> options) {
  const auto order = data->stats.keys();
  const auto ids = base_->pc->rules->augmentIds.slice().sort([&](std::string a, std::string b) -> double {
    const double ia = order.indexOf(a);
    const double ib = order.indexOf(b);
    if (ia >= 0 && ib >= 0) return ia - ib;
    if (ia >= 0) return -1;
    if (ib >= 0) return 1;
    return base::localeCompare(a, b);
  });
  const base::Array<base::Ref<StatEntry>> out;
  for (const auto& id : ids) {
    const auto aug = base_->pc->rules->augments[id];
    const auto meta = data->stats.has(id) ? data->stats[id] : base::make<StatMeta>({.label = humanize(id), .unit = "", .group = StatGroup::utility});
    const double level = base_->augments.get(id).orElse(0);
    const double value = tidyNumber(statValueOf(base_->standing, base::str(aug->stat)));
    out.push(base::make<StatEntry>({
        .id = id,
        .stat = aug->stat,
        .label = meta->label,
        .unit = meta->unit,
        .group = meta->group,
        .description = meta->description,
        .counterplay = meta->counterplay,
        .tradeOff = meta->tradeOff,
        .level = level,
        .maxLevel = aug->maxLevel,
        .value = value,
        .perLevel = aug->perLevel,
        .up = makeStatStep(base_, id, StepDirection::up, data, options),
        .down = makeStatStep(base_, id, StepDirection::down, data, options),
    }));
  }
  return out;
}

static base::Array<base::Ref<CatalogueStep>> additionStepsFromBase(base::Ref<CompiledShopBase> base_, base::Ref<CatalogueData> data) {
  if (base_->purchased.length() >= base_->pc->rules->programs->maxProgramsPerBuild) return {};
  const auto existingIds = base_->baseReq->programs.orElse({}).map([&](base::Ref<ProgramDef> p) { return p->id; });
  const auto reserved = innatePrograms(base_->pc->rules).map([&](base::Ref<CompiledProgram> p) { return p->id; });
  const base::Array<base::Ref<CatalogueStep>> out;
  for (const auto& entry : data->programs) {
    const auto stepId = base::cat("add:", entry->id);
    if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
    const auto id = freeProgramId(entry->id, existingIds, reserved);
    const auto step = validateAddStep(base_, entry->def, id,
                                      base::make<CandidateMeta>({
                                          .id = stepId,
                                          .kind = StepKind::programAdd,
                                          .direction = StepDirection::up,
                                          .label = entry->name,
                                          .targetId = entry->id,
                                          .path = "",
                                          .field = entry->id,
                                          .block = "",
                                          .before = "—",
                                          .after = entry->summary,
                                          .entryKind = base::enumFrom<CandidateMetaEntryKind>(base::str(entry->kind)),
                                          .entrySummary = entry->summary,
                                          .entryFamily = entry->family,
                                          .entryDescription = entry->description,
                                          .entryCounterplay = entry->counterplay,
                                      }));
    if (step) out.push(*step);
  }
  return out;
}

/** Stat entries for every Augment defined in `pc.rules`, each with its step up and step down. */
base::Array<base::Ref<StatEntry>> statEntries(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data) {
  const auto base_ = compileShopBase(pc, build);
  return base_ ? statEntriesFromBase(*base_, data) : base::Array<base::Ref<StatEntry>>{};
}

/** All active starters and attack passives that can be added to `build`. */
base::Array<base::Ref<CatalogueStep>> additionSteps(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data) {
  const auto base_ = compileShopBase(pc, build);
  return base_ ? additionStepsFromBase(*base_, data) : base::Array<base::Ref<CatalogueStep>>{};
}

/** Full catalogue for a build: all stats, all equipped Programs with their steps, and all addable Programs/Daemons. */
base::Ref<BuildCatalogue> buildCatalogue(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, base::Ref<CatalogueData> data,
                                         base::Opt<base::Ref<CatalogueOptions>> options) {
  const auto base_ = compileShopBase(pc, build);
  if (!base_)
    return base::make<BuildCatalogue>(
        {.price = 0, .standing = standingStats(pc->rules, {}), .stats = {}, .programs = {}, .additions = {}, .steps = {}});
  const auto stats = statEntriesFromBase(*base_, data, options);
  const auto additions = additionStepsFromBase(*base_, data);
  const base::Array<base::Ref<ProgramCatalogue>> programs;
  for (double i = 0; i < base_->purchased.length(); i++) {
    const auto pcEntry = programCatalogueFromBase(*base_, i, data, options);
    if (pcEntry) programs.push(*pcEntry);
  }
  const base::Array<base::Ref<CatalogueStep>> steps;
  for (const auto& s : stats) {
    if (s->up) steps.push(*s->up);
    if (s->down) steps.push(*s->down);
  }
  for (const auto& a : additions) steps.push(a);
  for (const auto& p : programs)
    for (const auto& st : p->steps) steps.push(st);
  return base::make<BuildCatalogue>(
      {.price = base_->basePrice, .standing = base_->standing, .stats = stats, .programs = programs, .additions = additions, .steps = steps});
}

/** Finds and validates one step by its stable id (compiles base once, prices only the requested candidate). */
base::Null<base::Ref<CatalogueStep>> findStep(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, std::string stepId,
                                              base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options) {
  if (base::startsWith(stepId, "stat:")) {
    const auto rest = base::slice(stepId, base::length("stat:"));
    const double colon = base::lastIndexOf(rest, ":");
    if (colon <= 0) return base::none;
    const auto id = base::slice(rest, 0, colon);
    const auto dir = base::slice(rest, colon + 1);
    if (dir != "up" && dir != "down") return base::none;
    const auto base_ = compileShopBase(pc, build, stepId);
    return base_ ? makeStatStep(*base_, id, *base::enumFrom<StepDirection>(dir), data, options) : base::none;
  }
  if (base::startsWith(stepId, "add:")) {
    const auto base_ = compileShopBase(pc, build, stepId);
    if (!base_) return base::none;
    const auto step = additionStepsFromBase(*base_, data).get(0);
    return step ? base::Null<base::Ref<CatalogueStep>>(*step) : base::none;
  }
  if (base::startsWith(stepId, "remove:")) {
    const auto progId = base::slice(stepId, base::length("remove:"));
    const auto base_ = compileShopBase(pc, build, stepId);
    if (!base_) return base::none;
    const double idx = base_->purchased.findIndex([&](base::Ref<CompiledProgram> p) { return p->id == progId; });
    const auto step = idx >= 0 ? removeProgramStep(*base_, idx) : base::none;
    return step ? base::Null<base::Ref<CatalogueStep>>(
                      applySellLockToStep(*step, options && options->sellLockSeconds ? options->sellLockSeconds->get(progId).orElse(0) : 0))
                : base::none;
  }
  if (base::startsWith(stepId, "prog:")) {
    const auto rest = base::slice(stepId, base::length("prog:"));
    const double colon = base::indexOf(rest, ":");
    if (colon <= 0) return base::none;
    const auto progId = base::slice(rest, 0, colon);
    const auto base_ = compileShopBase(pc, build, stepId);
    if (!base_) return base::none;
    const double idx = base_->purchased.findIndex([&](base::Ref<CompiledProgram> p) { return p->id == progId; });
    if (idx < 0) return base::none;
    const auto program = programCatalogueFromBase(*base_, idx, data, options);
    const auto step = program ? program->steps.find([&](base::Ref<CatalogueStep> s) { return s->id == stepId; }) : base::none;
    return step ? base::Null<base::Ref<CatalogueStep>>(*step) : base::none;
  }
  return base::none;
}

}  // namespace cl::sim
