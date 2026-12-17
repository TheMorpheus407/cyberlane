// Pure grouping of per-Program step pairs into expandable Effect rows with per-value stat scaling.
// Driven generically from @cyberlane/sim BLOCKS and catalogue step paths/fields so future effects and scaling stats appear automatically.
#include "client/shop/sheetEffects.h"

#include "client/shop/characterModel.h"
#include "client/shop/editorLabels.h"
#include "client/shop/sheetPairs.h"
#include "sim/programs/registry.h"

namespace cl::client {

static bool isProgramLevelPath(std::string path, std::string block, bool hasRemoval);
static std::string baseParamOf(std::string field);
static bool matchesParamField(std::string paramField, std::string baseParam);

bool isZeroValue(std::string before) {
  return before == "0%" || before == "0" || before == "—" || base::RegExp(R"(^0(?:\.0+)?\s+\S)").test(before);
}

static bool isProgramLevelPath(std::string path, std::string block, bool hasRemoval) {
  if (path.empty() || path == "root" || path == "root.trigger" || base::startsWith(path, "root.charges") || base::startsWith(path, "root.cost")) {
    return true;
  }
  const auto spec = sim::BLOCKS().get(block);
  const base::Opt<sim::Category> cat = spec ? base::Opt<sim::Category>(spec->category) : base::none;
  return cat == sim::Category::delivery && !hasRemoval;
}

static std::string baseParamOf(std::string field) {
  const double dot = base::indexOf(field, ".");
  return dot >= 0 ? base::slice(field, 0, dot) : field;
}

static bool matchesParamField(std::string paramField, std::string baseParam) {
  return paramField == baseParam || paramField == base::cat(baseParam, ".flat");
}

/** Attaches every scaling pair to its owning parameter pair and groups effect-path steps into expandable EffectGroups. */
base::Ref<GroupedProgramSteps> groupProgramEffects(std::string programId, base::Array<base::Ref<StepPair>> nonRechargePairs,
                                                   base::Array<base::Ref<SelectorBucket>> allSelectors,
                                                   base::Array<base::Ref<PricedSpellOffer>> removals) {
  const base::Array<base::Ref<StepPair>> valuePairs;
  const base::Array<base::Ref<StepPair>> scalingPairs;
  for (const auto& p : nonRechargePairs) {
    if (p->kind == sim::StepKind::scaling)
      scalingPairs.push(p);
    else
      valuePairs.push(p);
  }

  // Attach every `kind === "scaling"` step to the valued parameter at the same node path whose field matches `<base>` or `<base>.flat`.
  const base::Array<base::Ref<StepPair>> orphanScaling;
  for (const auto& s : scalingPairs) {
    const auto offer = s->up ? s->up : s->down;
    const std::string base_ = offer && offer->scalesParam.has() ? *offer->scalesParam : baseParamOf(s->field);
    const auto owner = valuePairs.find([&](base::Ref<StepPair> v) { return v->path == s->path && matchesParamField(v->field, base_); });
    if (owner) {
      const bool invested = s->down != base::none || !isZeroValue(s->current);
      if (invested)
        owner->activeScaling.push(s);
      else
        owner->availableScaling.push(s);
    } else {
      orphanScaling.push(s);
    }
  }

  const base::Map<std::string, base::Ref<PricedSpellOffer>> removalByPath;
  for (const auto& r : removals) {
    if (!removalByPath.has(r->path)) removalByPath.set(r->path, r);
  }

  // Track order of first appearance for every distinct effect path.
  const base::Array<std::string> effectOrder;
  const base::Map<std::string, std::string> effectBlock;
  const base::Map<std::string, base::Array<base::Ref<StepPair>>> effectParams;
  const base::Map<std::string, base::Array<base::Ref<SelectorBucket>>> effectSelectors;
  const base::Map<std::string, base::Array<base::Ref<StepPair>>> effectOrphans;

  const auto registerEffect = [&](std::string path, std::string block) {
    if (!effectBlock.has(path)) {
      effectOrder.push(path);
      effectBlock.set(path, block);
      effectParams.set(path, {});
      effectSelectors.set(path, {});
      effectOrphans.set(path, {});
    }
  };

  const base::Array<base::Ref<StepPair>> programActive;
  const base::Array<base::Ref<StepPair>> programTuning;
  for (const auto& p : valuePairs) {
    if (isProgramLevelPath(p->path, p->block, removalByPath.has(p->path))) {
      if (p->uninvested)
        programTuning.push(p);
      else
        programActive.push(p);
    } else {
      registerEffect(p->path, p->block);
      effectParams.get(p->path)->push(p);
    }
  }

  for (const auto& s : orphanScaling) {
    if (isProgramLevelPath(s->path, s->block, removalByPath.has(s->path))) {
      programTuning.push(s);
    } else {
      registerEffect(s->path, s->block);
      effectOrphans.get(s->path)->push(s);
    }
  }

  const base::Array<base::Ref<SelectorBucket>> programSelectors;
  for (const auto& sel : allSelectors) {
    if (sel->kind != SelectorBucketKind::mode || isProgramLevelPath(sel->path, base::str(sel->currentBlock), removalByPath.has(sel->path))) {
      programSelectors.push(sel);
    } else {
      registerEffect(sel->path, base::str(sel->currentBlock));
      effectSelectors.get(sel->path)->push(sel);
    }
  }

  const base::Array<base::Ref<PricedSpellOffer>> programRemovals;
  for (const auto& rem : removals) {
    if (isProgramLevelPath(rem->path, rem->block, true)) {
      programRemovals.push(rem);
    } else {
      registerEffect(rem->path, rem->block);
    }
  }

  const auto effects = effectOrder.map([&](std::string path) {
    const std::string block = *effectBlock.get(path);
    const auto params = *effectParams.get(path);
    const auto selectors = *effectSelectors.get(path);
    const auto orphans = *effectOrphans.get(path);
    const base::Null<base::Ref<PricedSpellOffer>> remove = removalByPath.get(path);
    const auto nonzeroFlat = params.find([&](base::Ref<StepPair> p) { return base::endsWith(p->field, ".flat") && !isZeroValue(p->current); });
    const auto investedUpgrade = params.find([&](base::Ref<StepPair> p) { return p->up != base::none && !p->uninvested; });
    const auto upgrade = params.find([&](base::Ref<StepPair> p) { return p->up != base::none; });
    const auto first = params.get(0);
    const base::Null<base::Ref<StepPair>> primary = nonzeroFlat.has()       ? *nonzeroFlat
                                                    : investedUpgrade.has() ? *investedUpgrade
                                                    : upgrade.has()         ? *upgrade
                                                    : first.has()           ? *first
                                                                            : base::Null<base::Ref<StepPair>>(base::none);
    const auto headerDown = primary && primary->down ? primary->down : remove;
    const bool headerDownRemoves = !(primary && primary->down) && remove != base::none;
    const std::string summaryText = primary && primary->resolved.has() ? *primary->resolved
                                    : primary                          ? primary->current
                                    : selectors.get(0)                 ? selectors[0]->current
                                    : remove                           ? "Active"
                                                                       : "";
    return base::make<EffectGroup>({.effectKey = base::cat("eff:", programId, ":", path),
                                    .path = path,
                                    .block = block,
                                    .label = blockName(block, sim::BLOCKS()),
                                    .primary = primary,
                                    .headerUp = primary ? primary->up : base::none,
                                    .headerDown = headerDown,
                                    .headerDownRemoves = headerDownRemoves,
                                    .summaryText = summaryText,
                                    .selectors = selectors,
                                    .params = params,
                                    .orphanScaling = orphans,
                                    .remove = remove});
  });

  return base::make<GroupedProgramSteps>({.programSelectors = programSelectors,
                                          .programActive = programActive,
                                          .programTuning = programTuning,
                                          .programRemovals = programRemovals,
                                          .effects = effects});
}

}  // namespace cl::client
