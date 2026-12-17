// Pure view-model builder for an equipped Program or Passive Daemon: selectors, recharge sources,
// delivery parameters, expandable Effect rows with per-value stat scaling, tuning, and grouped additions.
#include "client/shop/sheetProgramView.h"

#include "client/shop/scalingChoices.h"
#include "client/shop/sheetEffects.h"
#include "client/shop/sheetPairs.h"

namespace cl::client {

static base::Ref<ProgramSelectorView> makeSelectorView(std::string programId, base::Ref<SelectorBucket> sel, base::Ref<SheetUiState> ui,
                                                       std::string needle, bool keepAll, bool suppressAuto,
                                                       base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError);
static base::Ref<ProgramStepRowView> makeStepRow(base::Ref<StepPair> pair, base::Ref<SheetUiState> ui, std::string needle, bool keepAll,
                                                 bool suppressAuto, base::Null<base::Ref<StepFeedback>> feedback,
                                                 base::Null<base::Ref<RowError>> rowError);
static bool stepRowMatches(base::Ref<ProgramStepRowView> r, std::string needle);
static base::Null<base::Ref<EffectRowView>> makeEffectView(std::string programId, base::Ref<EffectGroup> eff, base::Ref<SheetUiState> ui,
                                                           std::string needle, bool programNameMatches, bool suppressAuto,
                                                           base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError);

base::Ref<PipsView> computePips(double level, double maxLevel) {
  if (maxLevel <= 0) return base::make<PipsView>({.total = 0, .filled = 0, .tier = 0});
  if (maxLevel <= 5) return base::make<PipsView>({.total = maxLevel, .filled = base::min(level, maxLevel), .tier = 0});
  if (level <= 0) return base::make<PipsView>({.total = 5, .filled = 0, .tier = 0});
  return base::make<PipsView>({.total = 5, .filled = base::mod(level - 1, 5) + 1, .tier = base::floor((level - 1) / 5)});
}

bool matchesQuery(std::string needle, base::Array<base::Opt<base::Null<std::string>>> fields) {
  return needle.empty() ||
         fields.some([&](base::Opt<base::Null<std::string>> f) { return f.has() && f->has() && base::includes(base::toLowerCase(**f), needle); });
}

base::Ref<RowNotice> noticeFor(std::string rowKey, base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError) {
  return base::make<RowNotice>({
      .feedback = feedback && feedback->rowKey == rowKey
                      ? base::Null<base::Ref<RowNoticeFeedback>>(base::make<RowNoticeFeedback>(
                            {.kind = *base::enumFrom<RowNoticeFeedbackKind>(base::str(feedback->kind)), .text = feedback->text}))
                      : base::none,
      .error = rowError && rowError->rowKey == rowKey ? base::Null<std::string>(rowError->text) : base::none,
  });
}

static base::Ref<ProgramSelectorView> makeSelectorView(std::string programId, base::Ref<SelectorBucket> sel, base::Ref<SheetUiState> ui,
                                                       std::string needle, bool keepAll, bool suppressAuto,
                                                       base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError) {
  const auto selRowKey = base::cat("sel:", programId, ":", sel->selectorKey);
  const auto opts = sel->options.map([&](base::Ref<PricedSpellOffer> offer) {
    const auto optKey = base::cat("selopt:", programId, ":", offer->id);
    return base::make<SelectorOptionView>({
        .rowKey = optKey,
        .label = offer->after,
        .block = offer->block,
        .offer = offer,
        .copy = describeBlock(offer->block),
        .notice = noticeFor(optKey, feedback, rowError),
    });
  });
  const auto matchedOpts = pickMatches(opts, needle, keepAll, [&](base::Ref<SelectorOptionView> o) {
    return sel->kind == SelectorBucketKind::mode ? matchesQuery(needle, {sel->label, sel->current, o->label})
                                                 : matchesQuery(needle, {sel->label, sel->current, o->label, o->copy->summary});
  });
  const bool autoOpen = !needle.empty() && !keepAll && !suppressAuto && matchedOpts.length() > 0;
  return base::make<ProgramSelectorView>({
      .rowKey = selRowKey,
      .selectorKey = sel->selectorKey,
      .kind = *base::enumFrom<ProgramSelectorViewKind>(base::str(sel->kind)),
      .label = sel->label,
      .current = sel->current,
      .currentBlock = sel->currentBlock,
      .open = ui->openSelectors.has(selRowKey) || autoOpen,
      .options = matchedOpts,
      .copy = describeBlock(base::str(sel->currentBlock)),
  });
}

static base::Ref<ProgramStepRowView> makeStepRow(base::Ref<StepPair> pair, base::Ref<SheetUiState> ui, std::string needle, bool keepAll,
                                                 bool suppressAuto, base::Null<base::Ref<StepFeedback>> feedback,
                                                 base::Null<base::Ref<RowError>> rowError) {
  const auto copy = describeStep(base::make<DescribeStepStep>({.block = pair->block, .field = pair->field}));
  const auto makeChild = [&](base::Ref<StepPair> s) {
    return makeStepRow(s, ui, "", true, true, feedback, rowError);
  };
  const auto allActiveScale = pair->activeScaling.map(makeChild);
  const auto allAvailScale = pair->availableScaling.map(makeChild);
  const bool selfMatches = matchesQuery(needle, {pair->label, pair->current, pair->resolved, copy->summary});
  const bool keepScale = keepAll || selfMatches;
  const auto activeScaling = pickMatches(allActiveScale, needle, keepScale, [&](base::Ref<ProgramStepRowView> s) {
    return matchesQuery(needle, {s->pair->label, s->pair->current, s->copy->summary});
  });
  const auto availableScaling = pickMatches(
      allAvailScale, needle, keepScale, [&](base::Ref<ProgramStepRowView> s) { return matchesQuery(needle, {s->pair->label, s->copy->summary}); });
  const auto scalingRowKey = base::cat("pscale:", pair->rowKey);
  const bool autoScale = !needle.empty() && !keepScale && !suppressAuto && availableScaling.length() > 0;
  const std::string scalingQuery = ui->scalingQueries.get(scalingRowKey).orElse("");
  const auto scalingGroups = (ui->openParamScaling.has(scalingRowKey) || autoScale) ? scalingChoices(availableScaling, scalingQuery)
                                                                                    : base::Array<base::Ref<ProgramStepRowViewScalingGroups>>{};
  return base::make<ProgramStepRowView>({
      .rowKey = pair->rowKey,
      .pair = pair,
      .copy = copy,
      .notice = noticeFor(pair->rowKey, feedback, rowError),
      .activeScaling = activeScaling,
      .availableScaling = availableScaling,
      .scalingGroups = scalingGroups,
      .scalingQuery = scalingQuery,
      .scalingOpen = ui->openParamScaling.has(scalingRowKey) || autoScale,
      .scalingRowKey = scalingRowKey,
  });
}

static bool stepRowMatches(base::Ref<ProgramStepRowView> r, std::string needle) {
  if (needle.empty()) return true;
  return matchesQuery(needle, {r->pair->label, r->pair->current, r->pair->resolved, r->copy->summary}) ||
         r->activeScaling.some(
             [&](base::Ref<ProgramStepRowView> s) { return matchesQuery(needle, {s->pair->label, s->pair->current, s->copy->summary}); }) ||
         r->availableScaling.some([&](base::Ref<ProgramStepRowView> s) { return matchesQuery(needle, {s->pair->label, s->copy->summary}); });
}

static base::Null<base::Ref<EffectRowView>> makeEffectView(std::string programId, base::Ref<EffectGroup> eff, base::Ref<SheetUiState> ui,
                                                           std::string needle, bool programNameMatches, bool suppressAuto,
                                                           base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError) {
  const auto copy = describeBlock(eff->block);
  const bool effNameMatches = programNameMatches || matchesQuery(needle, {eff->label, eff->block, eff->summaryText});
  const bool effKeepAll = effNameMatches;
  const auto allSels = eff->selectors.map(
      [&](base::Ref<SelectorBucket> s) { return makeSelectorView(programId, s, ui, needle, effKeepAll, suppressAuto, feedback, rowError); });
  const auto selectors = pickMatches(allSels, needle, effKeepAll, [&](base::Ref<ProgramSelectorView> s) {
    return s->options.length() > 0 || matchesQuery(needle, {s->label, s->current});
  });
  const auto allParams =
      eff->params.map([&](base::Ref<StepPair> p) { return makeStepRow(p, ui, needle, effKeepAll, suppressAuto, feedback, rowError); });
  const auto params = pickMatches(allParams, needle, effKeepAll, [&](base::Ref<ProgramStepRowView> r) { return stepRowMatches(r, needle); });
  const auto allOrphans = eff->orphanScaling.map([&](base::Ref<StepPair> s) { return makeStepRow(s, ui, "", true, true, feedback, rowError); });
  const auto orphanScaling = pickMatches(allOrphans, needle, effKeepAll,
                                         [&](base::Ref<ProgramStepRowView> r) { return matchesQuery(needle, {r->pair->label, r->copy->summary}); });
  const double childHits = selectors.length() + params.length() + orphanScaling.length();
  if (!needle.empty() && !effNameMatches && !matchesQuery(needle, {copy->summary}) && childHits == 0) return base::none;

  const auto orphanRowKey = base::cat("pscale:", eff->effectKey, ":orphan");
  const bool hasScalingMatch =
      params.some([&](base::Ref<ProgramStepRowView> p) { return p->scalingOpen; }) || (!effKeepAll && orphanScaling.length() > 0);
  const bool autoExpand = !needle.empty() && !programNameMatches && !suppressAuto && (childHits > 0 || hasScalingMatch);
  return base::make<EffectRowView>({
      .rowKey = eff->effectKey,
      .effectKey = eff->effectKey,
      .path = eff->path,
      .block = eff->block,
      .label = eff->label,
      .summaryText = eff->summaryText,
      .expanded = ui->expandedEffects.has(eff->effectKey) || autoExpand,
      .headerUp = eff->headerUp,
      .headerDown = eff->headerDown,
      .headerDownRemoves = eff->headerDownRemoves,
      .remove = eff->remove,
      .selectors = selectors,
      .params = params,
      .orphanScaling = orphanScaling,
      .orphanOpen = ui->openParamScaling.has(orphanRowKey) || (!needle.empty() && !effKeepAll && !suppressAuto && orphanScaling.length() > 0),
      .orphanRowKey = orphanRowKey,
      .copy = copy,
      .notice = noticeFor(eff->effectKey, feedback, rowError),
  });
}

base::Null<base::Ref<EquippedProgramView>> buildEquippedProgramView(base::Ref<CharacterModelResultSlots> slot, base::Null<double> slotIndex,
                                                                    base::Null<std::string> keyLabel, base::Ref<SheetUiState> ui, std::string needle,
                                                                    base::Null<base::Ref<StepFeedback>> feedback,
                                                                    base::Null<base::Ref<RowError>> rowError) {
  const auto spell = slot->spell;
  if (!spell) return base::none;
  const std::string programId = spell->id;
  const std::string name = spell->name.orElse(programId);
  const std::string rowKey = slotIndex.has() ? base::cat("slot:", *slotIndex) : base::cat("passive:", programId);
  const auto upgrades = slot->upgrades();
  const auto remove = slot->remove();
  const auto paired = pairProgramSteps(programId, upgrades, remove, *spell, slot->values());
  const bool nameMatches = matchesQuery(needle, {name, programId, keyLabel});
  const bool headerMatches = nameMatches || matchesQuery(needle, {slot->summary, slot->counterplay});
  const bool userOpenedAdd = ui->openAddEffects.has(programId);

  const auto allAdditions = paired->additions.map([&](base::Ref<PricedSpellOffer> offer) {
    const auto rk = base::cat("badd:", programId, ":", offer->id);
    const auto addition = additionInfo(base::make<AdditionInfoStep>({.id = offer->id, .block = offer->block}));
    return base::make<BlockAddRowView>({
        .rowKey = rk,
        .offer = offer,
        .family = addition->family,
        .copy = addition->copy,
        .notice = noticeFor(rk, feedback, rowError),
    });
  });
  const auto additionRows = pickMatches(allAdditions, needle, nameMatches, [&](base::Ref<BlockAddRowView> r) {
    return matchesQuery(needle, {r->offer->name, r->offer->after, r->copy->summary, r->copy->counterplay, base::str(r->family), r->offer->block});
  });
  const bool suppressAuto = userOpenedAdd && additionRows.length() > 0;

  const auto allSelectors = paired->selectors.map(
      [&](base::Ref<SelectorBucket> s) { return makeSelectorView(programId, s, ui, needle, nameMatches, suppressAuto, feedback, rowError); });
  const auto selectors = pickMatches(allSelectors, needle, nameMatches, [&](base::Ref<ProgramSelectorView> s) {
    return s->options.length() > 0 || matchesQuery(needle, {s->label, s->current});
  });
  const auto allActive =
      paired->activePairs.map([&](base::Ref<StepPair> p) { return makeStepRow(p, ui, needle, nameMatches, suppressAuto, feedback, rowError); });
  const auto activeRows = pickMatches(allActive, needle, nameMatches, [&](base::Ref<ProgramStepRowView> r) { return stepRowMatches(r, needle); });
  const auto effects =
      paired->effects
          .map([&](base::Ref<EffectGroup> e) { return makeEffectView(programId, e, ui, needle, nameMatches, suppressAuto, feedback, rowError); })
          .filter([&](base::Null<base::Ref<EffectRowView>> e) { return e.has(); })
          .map([&](base::Null<base::Ref<EffectRowView>> e) { return *e; });
  const auto allTuning =
      paired->uninvestedScaling.map([&](base::Ref<StepPair> p) { return makeStepRow(p, ui, needle, nameMatches, suppressAuto, feedback, rowError); });
  const auto uninvestedScalingRows =
      pickMatches(allTuning, needle, nameMatches, [&](base::Ref<ProgramStepRowView> r) { return stepRowMatches(r, needle); });
  const auto allRemovals = paired->removals.map([&](base::Ref<PricedSpellOffer> offer) {
    const auto rk = base::cat("brem:", programId, ":", offer->id);
    return base::make<BlockRemoveRowView>({
        .rowKey = rk,
        .offer = offer,
        .copy = describeBlock(offer->block),
        .notice = noticeFor(rk, feedback, rowError),
    });
  });
  const auto removalRows = pickMatches(allRemovals, needle, nameMatches, [&](base::Ref<BlockRemoveRowView> r) {
    return matchesQuery(needle, {r->offer->name, r->offer->before, r->copy->summary});
  });
  const auto allRechargeSources = paired->rechargeSources.map([&](base::Ref<RechargeSourceEntry> r) {
    const std::string rk = r->step ? r->step->rowKey : base::cat("rsrc:", programId, ":", r->path);
    return base::make<RechargeSourceItemView>({
        .rowKey = rk,
        .block = r->block,
        .path = r->path,
        .label = r->label,
        .step = r->step,
        .remove = r->remove,
        .copy = describeBlock(r->block),
        .notice = noticeFor(rk, feedback, rowError),
    });
  });
  const auto rechargeSources = pickMatches(allRechargeSources, needle, nameMatches, [&](base::Ref<RechargeSourceItemView> r) {
    return matchesQuery(needle, {r->label, r->step ? base::Opt<base::Null<std::string>>(r->step->current) : base::none, r->copy->summary});
  });
  const auto allRechargeChoices = paired->rechargeAdditions.map([&](base::Ref<PricedSpellOffer> offer) {
    const auto rk = base::cat("radd:", programId, ":", offer->id);
    return base::make<RechargeAddChoiceView>({
        .rowKey = rk,
        .block = offer->block,
        .label = base::RegExp("^Add\\s+", "i").replace(offer->name, ""),
        .value = offer->after,
        .offer = offer,
        .copy = describeBlock(offer->block),
        .notice = noticeFor(rk, feedback, rowError),
    });
  });
  const auto rechargeChoices = pickMatches(allRechargeChoices, needle, nameMatches, [&](base::Ref<RechargeAddChoiceView> c) {
    return matchesQuery(needle, {c->label, c->value, c->copy->summary});
  });

  const double childMatchCount = activeRows.length() + effects.length() + uninvestedScalingRows.length() + removalRows.length() +
                                 additionRows.length() + selectors.length() + rechargeSources.length() + rechargeChoices.length();
  if (!needle.empty() && !headerMatches && childMatchCount == 0) return base::none;

  const bool autoSub = !needle.empty() && !nameMatches && !suppressAuto;
  const auto groupedAdds = groupByFamily(additionRows, base::cat("add:", programId), ui);

  return base::make<EquippedProgramView>({
      .kind = ProgramSlotViewTag::equipped,
      .rowKey = rowKey,
      .programId = programId,
      .slotIndex = slotIndex,
      .keyLabel = keyLabel,
      .name = name,
      .spell = *spell,
      .mainBlock = slot->mainBlock,
      .summary = slot->summary,
      .counterplay = slot->counterplay,
      .programPrice = slot->programPrice(),
      .investedLevel = paired->investedLevel,
      .pips = computePips(paired->investedLevel, 4),
      .summaryText = paired->primary ? paired->primary->resolved.orElse(paired->primary->current) : "",
      .expanded = ui->expandedPrograms.has(programId) || (!needle.empty() && !nameMatches),
      .headerUp = paired->headerUp,
      .headerDown = paired->headerDown,
      .headerDownSells = paired->headerDownSells,
      .removeOffer = slot->remove(),
      .selectors = selectors,
      .rechargeSources = rechargeSources,
      .rechargeChoices = rechargeChoices,
      .rechargeAddOpen = ui->openRechargeAdd.has(programId) || (autoSub && rechargeChoices.length() > 0),
      .rechargeAddRowKey = base::cat("rch-toggle:", programId),
      .activeRows = activeRows,
      .effects = effects,
      .uninvestedScalingRows = uninvestedScalingRows,
      .scalingOpen = ui->openAddScaling.has(programId) || (autoSub && uninvestedScalingRows.length() > 0),
      .scalingRowKey = base::cat("scale-toggle:", programId),
      .removalRows = removalRows,
      .additionRows = additionRows,
      .additionGroups = groupedAdds->groups,
      .additionFamilies = groupedAdds->families,
      .activeAdditionFamily = *base::enumFrom<EquippedProgramViewActiveAdditionFamily>(base::str(groupedAdds->active)),
      .addEffectsOpen = userOpenedAdd || (!needle.empty() && !nameMatches && additionRows.length() > 0),
      .addEffectsRowKey = base::cat("add-toggle:", programId),
      .notice = noticeFor(rowKey, feedback, rowError),
  });
}

}  // namespace cl::client
