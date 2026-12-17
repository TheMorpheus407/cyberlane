// Pure pairing of per-Program catalogue steps into sheet rows: selectors (shape, activation, hitRule, modes),
// recharge sources, numeric/scaling step pairs, grouped additions/wrappers, removals, and base-template diffing.
#include "client/shop/sheetPairs.h"

#include "client/shop/editorLabels.h"
#include "client/shop/sheetEffects.h"
#include "client/shop/sheetTree.h"
#include "sim/programs/registry.h"

namespace cl::client {

namespace {
struct MutablePair;
}

static double pairPriority(base::Ref<MutablePair> p);
static double selectorOrder(SelectorBucketKind kind);

namespace {
struct MutablePair {
  std::string pairKey;
  std::string label;
  sim::StepKind kind;
  std::string block;
  std::string path;
  std::string field;
  base::Null<base::Ref<PricedSpellOffer>> up;
  base::Null<base::Ref<PricedSpellOffer>> down;
  double order;
};
CL_FIELDS(MutablePair, pairKey, label, kind, block, path, field, up, down, order);
}  // namespace

static double pairPriority(base::Ref<MutablePair> p) {
  const auto cur = p->up ? p->up->before : p->down ? p->down->before : "";
  if (base::endsWith(p->field, ".flat")) return cur != "0" ? 0 : 4;
  if (p->kind == sim::StepKind::param) {
    const bool metaPath =
        p->path == "root" || p->path == "root.trigger" || base::startsWith(p->path, "root.charges") || base::startsWith(p->path, "root.cost");
    return metaPath ? 3 : 1;
  }
  if (p->kind == sim::StepKind::scaling) return isZeroValue(cur) ? 5 : 2;
  return 4;
}

static double selectorOrder(SelectorBucketKind kind) {
  if (kind == SelectorBucketKind::shape) return 0;
  if (kind == SelectorBucketKind::activation) return 1;
  if (kind == SelectorBucketKind::hitRule) return 2;
  return 3;
}

base::Ref<PairedProgram> pairProgramSteps(std::string programId, base::Array<base::Ref<PricedSpellOffer>> upgrades,
                                          base::Null<base::Ref<PricedSpellOffer>> remove, base::Ref<sim::ProgramDef> spell,
                                          base::Array<base::Ref<sim::ProgramValueView>> values) {
  const base::Map<std::string, base::Ref<MutablePair>> map;
  const base::Map<std::string, base::Ref<SelectorBucket>> selectorMap;
  const base::Array<base::Ref<PricedSpellOffer>> rechargeAdditions;
  const base::Map<std::string, base::Ref<PricedSpellOffer>> rechargeRemoves;
  const base::Map<std::string, base::Ref<PricedSpellOffer>> additionByKey;
  const base::Array<base::Ref<PricedSpellOffer>> removals;
  double seq = 0;

  const auto pushSelector = [&](std::string selectorKey, SelectorBucketKind kind, std::string path, std::string label, std::string current,
                                base::Json currentBlock, base::Ref<PricedSpellOffer> step) {
    auto bucket = selectorMap.get(selectorKey);
    if (!bucket) {
      bucket = base::make<SelectorBucket>(
          {.selectorKey = selectorKey, .kind = kind, .path = path, .label = label, .current = current, .currentBlock = currentBlock, .options = {}});
      selectorMap.set(selectorKey, *bucket);
    }
    bucket->options.push(step);
  };

  for (const auto& step : upgrades) {
    if (step->kind == sim::StepKind::programRemove) continue;
    if (step->kind == sim::StepKind::shape) {
      const auto curNode = readNodeAtPath(spell->root, step->path);
      const auto curBlock = curNode.has() && curNode->isObject() && (*curNode)["block"].isString() ? (*curNode)["block"].asString() : step->block;
      pushSelector(base::cat("shape:", step->path), SelectorBucketKind::shape, step->path, "Shape", step->before, curBlock, step);
      continue;
    }
    if (step->kind == sim::StepKind::activation) {
      const auto root = spell->root;
      const auto trigger = root.isObject() ? root["trigger"] : base::Json{};
      const auto curBlock = trigger.typeOf() == "object" && trigger.truthy() && trigger.isObject() && trigger["block"].isString()
                                ? trigger["block"].asString()
                                : base::str(!root.isObject() || root["block"].isNullish() ? base::Json("act.active") : root["block"]);
      pushSelector("activation", SelectorBucketKind::activation, "root", "Mode", step->before, curBlock, step);
      continue;
    }
    if (step->kind == sim::StepKind::hitRule) {
      const auto lineNode = readNodeAtPath(spell->root, step->path);
      const auto hitNode = lineNode.has() && lineNode->isObject() ? (*lineNode)["hit"] : base::Json{};
      pushSelector(base::cat("hit:", step->path), SelectorBucketKind::hitRule, step->path, "Hit rule", step->before,
                   hitNode.isObject() && !hitNode["block"].isNullish() ? hitNode["block"] : base::Json("hit.first"), step);
      continue;
    }
    if (step->kind == sim::StepKind::mode) {
      const auto label = base::includes(step->name, ":") ? base::trim(base::slice(step->name, 0, base::indexOf(step->name, ":"))) : step->name;
      pushSelector(base::cat("mode:", step->path, ":", step->field), SelectorBucketKind::mode, step->path, label, step->before, step->block, step);
      continue;
    }
    if (step->kind == sim::StepKind::sourceAdd) {
      rechargeAdditions.push(step);
      continue;
    }
    if (step->kind == sim::StepKind::blockAdd || step->kind == sim::StepKind::conditionWrap) {
      // Deduplicate identical additions emitted across nested effect slots, keeping the shallowest target path.
      const auto dedupKey = base::cat(base::str(step->kind), "|", step->block, "|", step->name, "|", step->after);
      const auto prev = additionByKey.get(dedupKey);
      if (!prev || base::length(step->path) < base::length(prev->path)) additionByKey.set(dedupKey, step);
      continue;
    }
    if (step->kind == sim::StepKind::blockRemove) {
      if (base::startsWith(step->block, "rch."))
        rechargeRemoves.set(step->path, step);
      else
        removals.push(step);
      continue;
    }
    const auto pairKey = base::cat(step->path, "|", step->field);
    auto entry = map.get(pairKey);
    if (!entry) {
      entry = base::make<MutablePair>({.pairKey = pairKey,
                                       .label = step->name,
                                       .kind = step->kind,
                                       .block = step->block,
                                       .path = step->path,
                                       .field = step->field,
                                       .up = base::none,
                                       .down = base::none,
                                       .order = seq++});
      map.set(pairKey, *entry);
    }
    if (step->direction == sim::StepDirection::up)
      entry->up = step;
    else
      entry->down = step;
  }

  const base::Map<std::string, std::string> resolved;
  for (const auto& v : values.filter([&](base::Ref<sim::ProgramValueView> v) { return v->breakdown->hasScaling; })) {
    resolved.set(base::cat(v->path, "|", v->param), v->breakdown->text);
  }
  const auto allPairs = map.values()
                            .toArray()
                            .sort([&](base::Ref<MutablePair> a, base::Ref<MutablePair> b) {
                              return base::truthyOr(pairPriority(a) - pairPriority(b), a->order - b->order);
                            })
                            .map([&](base::Ref<MutablePair> p) {
                              const auto current = p->up ? p->up->before : p->down ? p->down->before : "";
                              const bool isRootTuning = p->path == "root" || base::startsWith(p->path, "root.cost") || p->path == "root.trigger";
                              const bool isZeroOptional = !p->down && isZeroValue(current);
                              const bool isMaxedDrawback = !p->up && p->down;
                              const bool uninvested = (p->kind == sim::StepKind::scaling && !p->down && isZeroValue(current)) || isRootTuning ||
                                                      isZeroOptional || isMaxedDrawback || p->kind == sim::StepKind::proc;
                              const auto resolvedValue = resolved.get(base::RegExp("\\.flat$").replace(p->pairKey, ""));
                              return base::make<StepPair>({.rowKey = base::cat("step:", programId, ":", p->pairKey),
                                                           .pairKey = p->pairKey,
                                                           .label = p->label,
                                                           .kind = p->kind,
                                                           .block = p->block,
                                                           .path = p->path,
                                                           .field = p->field,
                                                           .current = current,
                                                           .next = p->up ? base::Null<std::string>(p->up->after) : base::none,
                                                           .resolved = resolvedValue.has()                    ? resolvedValue
                                                                       : p->up && p->up->resolvedBefore.has() ? p->up->resolvedBefore
                                                                       : p->down                              ? p->down->resolvedBefore
                                                                                                              : base::none,
                                                           .resolvedNext = p->up ? p->up->resolvedAfter : base::none,
                                                           .up = p->up,
                                                           .down = p->down,
                                                           .uninvested = uninvested,
                                                           .activeScaling = {},
                                                           .availableScaling = {}});
                            });

  const base::Map<std::string, base::Ref<StepPair>> rechargePairByPath;
  const base::Array<base::Ref<StepPair>> nonRechargePairs;
  for (const auto& p : allPairs) {
    if (base::startsWith(p->block, "rch.") && !rechargePairByPath.has(p->path))
      rechargePairByPath.set(p->path, p);
    else
      nonRechargePairs.push(p);
  }
  const auto existingRch = collectExistingRechargeNodes(spell);
  const base::Set<std::string> seenRchPaths;
  const base::Array<base::Ref<RechargeSourceEntry>> rechargeSources;
  for (const auto& r : existingRch) {
    seenRchPaths.add(r->path);
    rechargeSources.push(base::make<RechargeSourceEntry>({.block = r->block,
                                                          .path = r->path,
                                                          .label = blockName(r->block, sim::BLOCKS()),
                                                          .step = rechargePairByPath.get(r->path),
                                                          .remove = rechargeRemoves.get(r->path)}));
  }
  for (const auto& [path, pair] : rechargePairByPath) {
    if (seenRchPaths.has(path)) continue;
    rechargeSources.push(base::make<RechargeSourceEntry>(
        {.block = pair->block, .path = path, .label = blockName(pair->block, sim::BLOCKS()), .step = pair, .remove = rechargeRemoves.get(path)}));
  }

  const auto additions = additionByKey.values().toArray();
  const auto allSelectors = selectorMap.values().toArray().sort(
      [&](base::Ref<SelectorBucket> a, base::Ref<SelectorBucket> b) { return selectorOrder(a->kind) - selectorOrder(b->kind); });
  const auto grouped = groupProgramEffects(programId, nonRechargePairs, allSelectors, removals);
  const auto flatEffect = grouped->effects.find([&](base::Ref<EffectGroup> e) {
    return e->primary && base::endsWith(e->primary->field, ".flat") && !isZeroValue(e->primary->current) && e->primary->up;
  });
  const auto firstFlatEffect = flatEffect ? flatEffect->primary : base::none;
  auto primary = firstFlatEffect;
  if (!primary) primary = grouped->programActive.find([&](base::Ref<StepPair> p) { return p->up != base::none; });
  if (!primary) {
    const auto effect = grouped->effects.find([&](base::Ref<EffectGroup> e) { return !e->primary || e->primary->up != base::none; });
    primary = effect ? effect->primary : base::none;
  }
  if (!primary) primary = grouped->programActive.get(0);
  if (!primary) {
    const auto effect = grouped->effects.get(0);
    primary = effect ? effect->primary : base::none;
  }
  if (!primary) {
    const auto source = rechargeSources.get(0);
    primary = source ? source->step : base::none;
  }
  if (!primary) primary = grouped->programTuning.get(0);

  const auto template_ = findTemplate(spell);
  const auto primaryStepsAbove = template_ ? countPrimaryDelta(spell, *template_, primary) : 0;
  const bool atBase = template_ != base::none &&
                      base::stringify(stripOptionalDefaults(spell->root)) == base::stringify(stripOptionalDefaults(template_->root)) &&
                      spell->proc.orElse(1) == template_->proc.orElse(1);

  const bool canStepDownPrimary = primary && primary->down && primaryStepsAbove > 0;
  const auto headerDown = canStepDownPrimary ? primary->down : remove;
  const bool headerDownSells = !canStepDownPrimary && headerDown != base::none;

  return base::make<PairedProgram>({.selectors = grouped->programSelectors,
                                    .rechargeSources = rechargeSources,
                                    .rechargeAdditions = rechargeAdditions,
                                    .activePairs = grouped->programActive,
                                    .effects = grouped->effects,
                                    .uninvestedScaling = grouped->programTuning,
                                    .additions = additions,
                                    .removals = grouped->programRemovals,
                                    .primary = primary,
                                    .headerUp = primary ? primary->up : base::none,
                                    .headerDown = headerDown,
                                    .headerDownSells = headerDownSells,
                                    .atBase = atBase,
                                    .investedLevel = 1 + primaryStepsAbove});
}

}  // namespace cl::client
