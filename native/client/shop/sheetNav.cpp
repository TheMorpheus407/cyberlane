// Pure row-order collection, step lookup, and expand/collapse helpers for sheet keyboard navigation.
#include "client/shop/sheetNav.h"

namespace cl::client {

static void pushStepRow(base::Array<std::string> nav, base::Ref<ProgramStepRowView> r);
static base::Null<base::Ref<StepHit>> findInStepRow(base::Ref<ProgramStepRowView> r, std::string rowKey, FindSheetStepDir dir);
static base::Null<base::Ref<StepHit>> findInEquipped(base::Ref<EquippedProgramView> eq, std::string rowKey, FindSheetStepDir dir);
static bool toggleSetKey(base::Set<std::string> set, std::string key, bool current, base::Null<bool> want);
static bool toggleInEquipped(base::Ref<SheetUiState> ui, base::Ref<EquippedProgramView> eq, std::string rowKey, base::Null<bool> want);

static void pushStepRow(base::Array<std::string> nav, base::Ref<ProgramStepRowView> r) {
  nav.push(r->rowKey);
  for (const auto& s : r->activeScaling) nav.push(s->rowKey);
  if (r->availableScaling.length() > 0) {
    nav.push(r->scalingRowKey);
    if (r->scalingOpen)
      for (const auto& group : r->scalingGroups)
        for (const auto& s : group->items) nav.push(s->rowKey);
  }
}

base::Array<std::string> collectNavRows(base::Array<base::Ref<BodyGroupView>> bodyGroups, base::Array<ProgramSlotView> programSlots,
                                        base::Array<base::Ref<EquippedProgramView>> passives, std::string addPassiveRowKey, bool hasPassiveOffers,
                                        bool addPassiveOpen, base::Array<base::Ref<FamilyGroupView<base::Ref<StarterChoiceView>>>> passiveGroups) {
  const base::Array<std::string> nav = {};
  for (const auto& g : bodyGroups) {
    nav.push(g->rowKey);
    if (!g->collapsed)
      for (const auto& r : g->rows) nav.push(r->rowKey);
  }
  const auto pushEq = [&](base::Ref<EquippedProgramView> eq) {
    nav.push(eq->rowKey);
    if (!eq->expanded) return;
    for (const auto& s : eq->selectors) {
      nav.push(s->rowKey);
      if (s->open)
        for (const auto& o : s->options) nav.push(o->rowKey);
    }
    for (const auto& r : eq->rechargeSources) nav.push(r->rowKey);
    if (eq->rechargeChoices.length() > 0) {
      nav.push(eq->rechargeAddRowKey);
      if (eq->rechargeAddOpen)
        for (const auto& c : eq->rechargeChoices) nav.push(c->rowKey);
    }
    for (const auto& r : eq->activeRows) pushStepRow(nav, r);
    for (const auto& eff : eq->effects) {
      nav.push(eff->rowKey);
      if (!eff->expanded) continue;
      for (const auto& s : eff->selectors) {
        nav.push(s->rowKey);
        if (s->open)
          for (const auto& o : s->options) nav.push(o->rowKey);
      }
      for (const auto& r : eff->params) pushStepRow(nav, r);
      if (eff->orphanScaling.length() > 0) {
        nav.push(eff->orphanRowKey);
        if (eff->orphanOpen)
          for (const auto& s : eff->orphanScaling) nav.push(s->rowKey);
      }
    }
    for (const auto& r : eq->removalRows) nav.push(r->rowKey);
    if (eq->additionRows.length() > 0) {
      nav.push(eq->addEffectsRowKey);
      if (eq->addEffectsOpen)
        for (const auto& g : eq->additionGroups)
          for (const auto& r : g->items) nav.push(r->rowKey);
    }
    if (eq->uninvestedScalingRows.length() > 0) {
      nav.push(eq->scalingRowKey);
      if (eq->scalingOpen)
        for (const auto& r : eq->uninvestedScalingRows) pushStepRow(nav, r);
    }
  };
  for (const auto& slot : programSlots) {
    if (const auto slotEquipped = slot.tryAs<EquippedProgramView>())
      pushEq(*slotEquipped);
    else {
      const auto slotEmpty = slot.as<EmptySlotView>();
      nav.push(slotEmpty->rowKey);
      if (slotEmpty->open)
        for (const auto& g : slotEmpty->choiceGroups)
          for (const auto& c : g->items) nav.push(c->rowKey);
    }
  }
  for (const auto& p : passives) pushEq(p);
  if (hasPassiveOffers) {
    nav.push(addPassiveRowKey);
    if (addPassiveOpen)
      for (const auto& g : passiveGroups)
        for (const auto& c : g->items) nav.push(c->rowKey);
  }
  return nav;
}

static base::Null<base::Ref<StepHit>> findInStepRow(base::Ref<ProgramStepRowView> r, std::string rowKey, FindSheetStepDir dir) {
  if (r->rowKey == rowKey) {
    const auto o = dir == FindSheetStepDir::up ? r->pair->up : r->pair->down;
    return o ? base::Null<base::Ref<StepHit>>(base::make<StepHit>({.offer = base::make<PricedOffer>({*(*o), o->missing, o->lockedSeconds, o->lock})}))
             : base::none;
  }
  for (const auto& s : r->activeScaling.concat(r->availableScaling)) {
    if (s->rowKey == rowKey) {
      const auto o = dir == FindSheetStepDir::up ? s->pair->up : s->pair->down;
      return o ? base::Null<base::Ref<StepHit>>(
                     base::make<StepHit>({.offer = base::make<PricedOffer>({*(*o), o->missing, o->lockedSeconds, o->lock})}))
               : base::none;
    }
  }
  return base::none;
}

static base::Null<base::Ref<StepHit>> findInEquipped(base::Ref<EquippedProgramView> eq, std::string rowKey, FindSheetStepDir dir) {
  if (eq->rowKey == rowKey) {
    const auto o = dir == FindSheetStepDir::up ? eq->headerUp : eq->headerDown;
    return o ? base::Null<base::Ref<StepHit>>(base::make<StepHit>({.offer = base::make<PricedOffer>({*(*o), o->missing, o->lockedSeconds, o->lock})}))
             : base::none;
  }
  for (const auto& s : eq->selectors) {
    const auto opt = s->options.find([&](base::Ref<SelectorOptionView> o) { return o->rowKey == rowKey; });
    if (opt && dir == FindSheetStepDir::up)
      return base::make<StepHit>({.offer = base::make<PricedOffer>({*opt->offer, opt->offer->missing, opt->offer->lockedSeconds, opt->offer->lock})});
  }
  for (const auto& r : eq->activeRows.concat(eq->uninvestedScalingRows)) {
    const auto hit = findInStepRow(r, rowKey, dir);
    if (hit) return hit;
  }
  for (const auto& eff : eq->effects) {
    if (eff->rowKey == rowKey) {
      const auto o = dir == FindSheetStepDir::up ? eff->headerUp : eff->headerDown;
      return o ? base::Null<base::Ref<StepHit>>(
                     base::make<StepHit>({.offer = base::make<PricedOffer>({*(*o), o->missing, o->lockedSeconds, o->lock})}))
               : base::none;
    }
    for (const auto& s : eff->selectors) {
      const auto opt = s->options.find([&](base::Ref<SelectorOptionView> o) { return o->rowKey == rowKey; });
      if (opt && dir == FindSheetStepDir::up)
        return base::make<StepHit>(
            {.offer = base::make<PricedOffer>({*opt->offer, opt->offer->missing, opt->offer->lockedSeconds, opt->offer->lock})});
    }
    for (const auto& r : eff->params.concat(eff->orphanScaling)) {
      const auto hit = findInStepRow(r, rowKey, dir);
      if (hit) return hit;
    }
  }
  for (const auto& r : eq->rechargeSources) {
    if (r->rowKey == rowKey) {
      const auto o = dir == FindSheetStepDir::up ? (r->step ? r->step->up : base::none) : (r->step && r->step->down ? r->step->down : r->remove);
      return o ? base::Null<base::Ref<StepHit>>(
                     base::make<StepHit>({.offer = base::make<PricedOffer>({*(*o), o->missing, o->lockedSeconds, o->lock})}))
               : base::none;
    }
  }
  if (dir == FindSheetStepDir::up) {
    const auto rAdd = eq->rechargeChoices.find([&](base::Ref<RechargeAddChoiceView> c) { return c->rowKey == rowKey; });
    if (rAdd)
      return base::make<StepHit>(
          {.offer = base::make<PricedOffer>({*rAdd->offer, rAdd->offer->missing, rAdd->offer->lockedSeconds, rAdd->offer->lock})});
    const auto add = eq->additionRows.find([&](base::Ref<BlockAddRowView> r) { return r->rowKey == rowKey; });
    if (add)
      return base::make<StepHit>({.offer = base::make<PricedOffer>({*add->offer, add->offer->missing, add->offer->lockedSeconds, add->offer->lock})});
  } else {
    const auto rem = eq->removalRows.find([&](base::Ref<BlockRemoveRowView> r) { return r->rowKey == rowKey; });
    if (rem)
      return base::make<StepHit>({.offer = base::make<PricedOffer>({*rem->offer, rem->offer->missing, rem->offer->lockedSeconds, rem->offer->lock})});
  }
  return base::none;
}

base::Null<base::Ref<StepHit>> findSheetStep(base::Ref<SheetViewModel> vm, std::string rowKey, FindSheetStepDir dir) {
  for (const auto& g : vm->bodyGroups) {
    for (const auto& s : g->rows) {
      if (s->rowKey == rowKey) {
        const auto o = dir == FindSheetStepDir::up ? s->up : s->down;
        return o ? base::Null<base::Ref<StepHit>>(base::make<StepHit>({.offer = *o})) : base::none;
      }
    }
  }
  for (const auto& slot : vm->programSlots) {
    if (const auto slotEquipped = slot.tryAs<EquippedProgramView>()) {
      const auto hit = findInEquipped(*slotEquipped, rowKey, dir);
      if (hit) return hit;
    } else if (dir == FindSheetStepDir::up) {
      const auto slotEmpty = slot.as<EmptySlotView>();
      const auto choice = slotEmpty->choices.find([&](base::Ref<StarterChoiceView> c) { return c->rowKey == rowKey; });
      if (choice)
        return base::make<StepHit>(
            {.offer = base::make<PricedOffer>({*choice->offer, choice->offer->missing, choice->offer->lockedSeconds, choice->offer->lock}),
             .slotIndex = choice->slotIndex,
             .spell = choice->offer->spell});
    }
  }
  for (const auto& p : vm->passives) {
    const auto hit = findInEquipped(p, rowKey, dir);
    if (hit) return hit;
  }
  if (dir == FindSheetStepDir::up) {
    const auto pChoice = vm->passiveChoices.find([&](base::Ref<StarterChoiceView> c) { return c->rowKey == rowKey; });
    if (pChoice)
      return base::make<StepHit>(
          {.offer = base::make<PricedOffer>({*pChoice->offer, pChoice->offer->missing, pChoice->offer->lockedSeconds, pChoice->offer->lock})});
  }
  return base::none;
}

static bool toggleSetKey(base::Set<std::string> set, std::string key, bool current, base::Null<bool> want) {
  const auto next = want == base::none ? !current : *want;
  if (next == current) return false;
  if (next)
    set.add(key);
  else
    set.del(key);
  return true;
}

static bool toggleInEquipped(base::Ref<SheetUiState> ui, base::Ref<EquippedProgramView> eq, std::string rowKey, base::Null<bool> want) {
  if (eq->rowKey == rowKey) return toggleSetKey(ui->expandedPrograms, eq->programId, eq->expanded, want);
  for (const auto& s : eq->selectors) {
    if (s->rowKey == rowKey) return toggleSetKey(ui->openSelectors, s->rowKey, s->open, want);
  }
  for (const auto& r : eq->activeRows.concat(eq->uninvestedScalingRows)) {
    if (r->scalingRowKey == rowKey) return toggleSetKey(ui->openParamScaling, r->scalingRowKey, r->scalingOpen, want);
  }
  for (const auto& eff : eq->effects) {
    if (eff->rowKey == rowKey) return toggleSetKey(ui->expandedEffects, eff->effectKey, eff->expanded, want);
    for (const auto& s : eff->selectors) {
      if (s->rowKey == rowKey) return toggleSetKey(ui->openSelectors, s->rowKey, s->open, want);
    }
    for (const auto& r : eff->params) {
      if (r->scalingRowKey == rowKey) return toggleSetKey(ui->openParamScaling, r->scalingRowKey, r->scalingOpen, want);
    }
    if (eff->orphanRowKey == rowKey) return toggleSetKey(ui->openParamScaling, eff->orphanRowKey, eff->orphanOpen, want);
  }
  if (eq->rechargeAddRowKey == rowKey) return toggleSetKey(ui->openRechargeAdd, eq->programId, eq->rechargeAddOpen, want);
  if (eq->scalingRowKey == rowKey) return toggleSetKey(ui->openAddScaling, eq->programId, eq->scalingOpen, want);
  if (eq->addEffectsRowKey == rowKey) return toggleSetKey(ui->openAddEffects, eq->programId, eq->addEffectsOpen, want);
  return false;
}

/** Mutates expand/collapse flags on `ui` for `rowKey`; returns true if UI state changed. */
bool toggleSheetRow(base::Ref<SheetUiState> ui, base::Ref<SheetViewModel> vm, std::string rowKey, base::Null<bool> want) {
  if (base::startsWith(rowKey, "group:")) {
    const auto id = base::slice(rowKey, 6);
    const auto collapsed = ui->collapsedGroups.has(id);
    const auto nextCollapsed = want == base::none ? !collapsed : !*want;
    if (nextCollapsed == collapsed) return false;
    if (nextCollapsed)
      ui->collapsedGroups.add(id);
    else
      ui->collapsedGroups.del(id);
    return true;
  }
  if (rowKey == vm->addPassiveRowKey) {
    const auto next = want == base::none ? !ui->addPassiveOpen : *want;
    if (next == ui->addPassiveOpen) return false;
    ui->addPassiveOpen = next;
    return true;
  }
  for (const auto& slot : vm->programSlots) {
    if (const auto slotEmpty = slot.tryAs<EmptySlotView>(); slotEmpty && slotEmpty->rowKey == rowKey && slotEmpty->canOpen) {
      const auto next = want == base::none ? !slotEmpty->open : *want;
      if (next == slotEmpty->open) return false;
      ui->openStarterSlot = next ? base::Null<double>(slotEmpty->slotIndex) : base::none;
      return true;
    }
    if (const auto slotEquipped = slot.tryAs<EquippedProgramView>(); slotEquipped && toggleInEquipped(ui, *slotEquipped, rowKey, want)) return true;
  }
  for (const auto& p : vm->passives) {
    if (toggleInEquipped(ui, p, rowKey, want)) return true;
  }
  return false;
}

}  // namespace cl::client
