// Pure top-level view-model transformation for the character-sheet shop: dynamic Body stat groups,
// Programs & Passives delegation, family-grouped starters/passives, search, and keyboard nav order.
#include "client/shop/sheetModel.h"

#include "client/shop/sheetNav.h"

namespace cl::client {

constexpr double PRIMARY_VISIBLE_SLOTS = 4;

std::string humanizeGroup(std::string id) {
  const auto spaced = base::trim(base::RegExp("([a-z0-9])([A-Z])", "g").replace(base::RegExp("[_-]+", "g").replace(id, " "), "$1 $2"));
  return !spaced.empty() ? base::toUpperCase(base::charAt(spaced, 0)) + base::slice(spaced, 1) : "Other";
}

base::Ref<SheetViewModel> buildSheetViewModel(base::Ref<CharacterModel> model, base::Fn<std::string(double index)> slotKey, std::string uplinkKey,
                                              base::Ref<SheetUiState> ui, base::Null<base::Ref<StepFeedback>> feedback,
                                              base::Null<base::Ref<RowError>> rowError) {
  const auto needle = base::toLowerCase(base::trim(ui->query));
  const bool searching = base::length(needle) > 0;
  double affordableAt = 0;
  const auto track = [&](auto offer) {
    if (offer && offer->price > affordableAt) affordableAt = offer->price;
  };
  const auto trackStep = [&](base::Ref<ProgramStepRowView> r) {
    track(r->pair->up);
    for (const auto& s : r->activeScaling) track(s->pair->up);
    if (r->scalingOpen)
      for (const auto& s : r->availableScaling) track(s->pair->up);
  };
  const auto trackEq = [&](base::Ref<EquippedProgramView> eq) {
    track(eq->headerUp);
    if (!eq->expanded) return;
    for (const auto& s : eq->selectors)
      if (s->open)
        for (const auto& o : s->options) track(o->offer);
    for (const auto& r : eq->rechargeSources) track(r->step ? r->step->up : base::none);
    if (eq->rechargeAddOpen)
      for (const auto& c : eq->rechargeChoices) track(c->offer);
    for (const auto& r : eq->activeRows) trackStep(r);
    for (const auto& r : eq->removalRows) track(r->offer);
    for (const auto& e : eq->effects) {
      track(e->headerUp);
      if (!e->expanded) continue;
      for (const auto& s : e->selectors)
        if (s->open)
          for (const auto& o : s->options) track(o->offer);
      for (const auto& r : e->params) trackStep(r);
      if (e->orphanOpen)
        for (const auto& s : e->orphanScaling) track(s->pair->up);
    }
    if (eq->scalingOpen)
      for (const auto& r : eq->uninvestedScalingRows) trackStep(r);
    if (eq->addEffectsOpen)
      for (const auto& r : eq->additionRows) track(r->offer);
  };

  const auto chassisStat = model->stats.find([&](base::Ref<CharacterModelResultStats> s) { return s->id == "chassis"; });
  const base::Array<std::string> groupOrder;
  const base::Map<std::string, base::Array<base::Ref<StatRowView>>> groupBuckets;
  for (const auto& s : model->stats) {
    const auto group = base::trim(s->group);
    const auto gid = group.empty() ? "other" : group;
    if (!groupBuckets.has(gid)) {
      groupOrder.push(gid);
      groupBuckets.set(gid, {});
    }
    if (searching && !matchesQuery(needle, {s->label, s->id, humanizeGroup(gid), s->summary, s->counterplay, s->rowHint})) continue;
    const auto rowKey = base::cat("stat:", s->id);
    track(s->next);
    groupBuckets.get(gid)->push(base::make<StatRowView>({
        .rowKey = rowKey,
        .id = s->id,
        .label = s->label,
        .unit = s->unit,
        .group = gid,
        .level = s->level,
        .maxLevel = s->maxLevel,
        .pips = computePips(s->level, s->maxLevel),
        .currentText = !s->unit.empty() ? base::cat(s->value, " ", s->unit) : base::str(s->value),
        .nextText = s->next ? base::Null<std::string>(s->next->after) : base::none,
        .detail = s->detail,
        .summary = s->summary,
        .counterplay = s->counterplay,
        .rowHint = s->rowHint,
        .up = s->next,
        .down = s->prev,
        .notice = noticeFor(rowKey, feedback, rowError),
    }));
  }
  const base::Array<base::Ref<BodyGroupView>> bodyGroups;
  for (const auto& gid : groupOrder) {
    const auto rows = groupBuckets.get(gid).orElse({});
    if (searching && rows.length() == 0) continue;
    bodyGroups.push(base::make<BodyGroupView>({
        .id = gid,
        .rowKey = base::cat("group:", gid),
        .label = humanizeGroup(gid),
        .collapsed = searching ? false : ui->collapsedGroups.has(gid),
        .rows = rows,
    }));
  }

  const base::Array<double> visibleIndices;
  double firstHiddenEmpty = -1;
  for (double i = 0; i < model->slots.length(); i++) {
    if (i < PRIMARY_VISIBLE_SLOTS || model->slots[i]->spell != base::none || ui->openStarterSlot == i)
      visibleIndices.push(i);
    else if (firstHiddenEmpty < 0)
      firstHiddenEmpty = i;
  }
  if (!visibleIndices.some([&](double i) { return model->slots[i]->spell == base::none; }) && firstHiddenEmpty >= 0 && model->starters.length() > 0) {
    visibleIndices.push(firstHiddenEmpty);
  }

  const base::Null<base::Ref<PricedStarterOffer>> cheapestStarter = model->starters.get(0);
  const base::Array<ProgramSlotView> programSlots;
  bool searchStarterShown = false;
  for (const auto& i : visibleIndices) {
    const auto s = model->slots[i];
    const auto keyLabel = slotKey(i);
    if (s->spell) {
      const auto equipped = buildEquippedProgramView(s, i, keyLabel, ui, needle, feedback, rowError);
      if (equipped) {
        trackEq(*equipped);
        programSlots.push(*equipped);
      }
      continue;
    }
    const auto matchingStarters =
        model->starters
            .filter([&](base::Ref<PricedStarterOffer> o) {
              return matchesQuery(
                  needle,
                  base::Array<base::Opt<base::Null<std::string>>>{o->name, o->id, o->after, o->summary, o->counterplay, base::str(o->family)}.concat(
                      o->facts.map([&](base::Ref<StarterFactsResult> f) -> base::Opt<base::Null<std::string>> {
                        return base::cat(f->label, " ", f->value);
                      })));
            })
            .map([&](base::Ref<PricedStarterOffer> offer) {
              return base::make<StarterChoiceView>({
                  .rowKey = base::cat("starter:", i, ":", offer->id),
                  .offer = offer,
                  .family = offer->family,
                  .summary = offer->summary,
                  .counterplay = offer->counterplay,
                  .mainBlock = offer->mainBlock,
                  .slotIndex = i,
                  .notice = noticeFor(base::cat("starter:", i, ":", offer->id), feedback, rowError),
              });
            });
    const bool open = searching ? !searchStarterShown && matchingStarters.length() > 0 : ui->openStarterSlot == i && model->starters.length() > 0;
    if (searching && !open && !matchesQuery(needle, {keyLabel, "empty"})) continue;
    if (open && searching) searchStarterShown = true;
    if (cheapestStarter) track(cheapestStarter);
    const auto grouped =
        open
            ? groupByFamily(matchingStarters, "starters", ui)
            : base::make<GroupByFamilyResult<base::Ref<StarterChoiceView>>>({.groups = {}, .families = {}, .active = GroupByFamilyResultActive::all});
    if (open)
      for (const auto& c : matchingStarters) track(c->offer);
    programSlots.push(base::make<EmptySlotView>({
        .kind = ProgramSlotViewTag::empty,
        .rowKey = base::cat("slot:", i),
        .slotIndex = i,
        .keyLabel = keyLabel,
        .open = open,
        .canOpen = model->starters.length() > 0,
        .minPrice = cheapestStarter ? base::Null<double>(cheapestStarter->price) : base::none,
        .minMissing = cheapestStarter ? cheapestStarter->missing : 0,
        .lock = cheapestStarter ? cheapestStarter->lock : base::none,
        .choices = open ? matchingStarters : base::Array<base::Ref<StarterChoiceView>>{},
        .choiceGroups = grouped->groups,
        .choiceFamilies = grouped->families,
        .activeFamily = *base::enumFrom<EmptySlotViewActiveFamily>(base::str(grouped->active)),
    }));
  }

  const base::Array<base::Ref<EquippedProgramView>> passives;
  for (const auto& p : model->passives) {
    const auto equipped = buildEquippedProgramView(p, base::none, base::none, ui, needle, feedback, rowError);
    if (equipped) {
      trackEq(*equipped);
      passives.push(*equipped);
    }
  }
  const auto matchingPassives =
      model->passiveOffers
          .filter([&](base::Ref<PricedStarterOffer> o) {
            return matchesQuery(
                needle,
                base::Array<base::Opt<base::Null<std::string>>>{o->name, o->id, o->after, o->summary, o->counterplay, base::str(o->family)}.concat(
                    o->facts.map(
                        [&](base::Ref<StarterFactsResult> f) -> base::Opt<base::Null<std::string>> { return base::cat(f->label, " ", f->value); })));
          })
          .map([&](base::Ref<PricedStarterOffer> offer) {
            return base::make<StarterChoiceView>({
                .rowKey = base::cat("padd:", offer->id),
                .offer = offer,
                .family = offer->family,
                .summary = offer->summary,
                .counterplay = offer->counterplay,
                .mainBlock = offer->mainBlock,
                .notice = noticeFor(base::cat("padd:", offer->id), feedback, rowError),
            });
          });
  const bool addPassiveOpen = searching ? matchingPassives.length() > 0 : ui->addPassiveOpen && model->passiveOffers.length() > 0;
  const auto groupedPassives =
      addPassiveOpen
          ? groupByFamily(matchingPassives, "passives", ui)
          : base::make<GroupByFamilyResult<base::Ref<StarterChoiceView>>>({.groups = {}, .families = {}, .active = GroupByFamilyResultActive::all});
  if (addPassiveOpen)
    for (const auto& c : matchingPassives) track(c->offer);
  else
    track(model->passiveOffers.get(0));

  const base::Null<base::Ref<SheetViewModelInnate>> innate =
      model->innate && (!searching || matchesQuery(needle, {model->innate->name.orElse(model->innate->id), uplinkKey, "innate"}))
          ? base::Null<base::Ref<SheetViewModelInnate>>(
                base::make<SheetViewModelInnate>({.key = uplinkKey, .name = model->innate->name.orElse("Uplink"), .spell = *model->innate}))
          : base::none;
  const std::string addPassiveRowKey = "passive-add-toggle";
  const auto passiveChoices = addPassiveOpen ? matchingPassives : base::Array<base::Ref<StarterChoiceView>>{};

  return base::make<SheetViewModel>({
      .credits = model->credits,
      .canShop = model->canShop,
      .pending = model->pending,
      .query = ui->query,
      .searching = searching,
      .chassisLevel = chassisStat ? chassisStat->level : 0,
      .chassisRadius = chassisStat ? chassisStat->value : 0.5,
      .chassisBonusHp = model->chassisBonusHp,
      .bodyGroups = bodyGroups,
      .programSlots = programSlots,
      .innate = innate,
      .passives = passives,
      .addPassiveOpen = addPassiveOpen,
      .addPassiveRowKey = addPassiveRowKey,
      .passiveChoices = passiveChoices,
      .passiveGroups = groupedPassives->groups,
      .passiveFamilies = groupedPassives->families,
      .activePassiveFamily = *base::enumFrom<SheetViewModelActivePassiveFamily>(base::str(groupedPassives->active)),
      .totalPassiveOffers = model->passiveOffers.length(),
      .navRows = collectNavRows(bodyGroups, programSlots, passives, addPassiveRowKey, model->passiveOffers.length() > 0, addPassiveOpen,
                                groupedPassives->groups),
      .affordableAt = affordableAt,
  });
}

}  // namespace cl::client
