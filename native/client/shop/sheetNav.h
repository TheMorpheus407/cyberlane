// Pure row-order collection, step lookup, and expand/collapse helpers for sheet keyboard navigation.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"
#include "client/shop/sheetTypes.h"
#include "sim/programs/types.h"

namespace cl::client {

struct StepHit {
  base::Ref<PricedOffer> offer;
  base::Opt<double> slotIndex = base::none;
  base::Opt<base::Ref<sim::ProgramDef>> spell = base::none;
};
CL_FIELDS(StepHit, offer, slotIndex, spell);

base::Array<std::string> collectNavRows(base::Array<base::Ref<BodyGroupView>> bodyGroups, base::Array<ProgramSlotView> programSlots,
                                        base::Array<base::Ref<EquippedProgramView>> passives, std::string addPassiveRowKey, bool hasPassiveOffers,
                                        bool addPassiveOpen, base::Array<base::Ref<FamilyGroupView<base::Ref<StarterChoiceView>>>> passiveGroups);

CL_ENUM(FindSheetStepDir, up, down);

base::Null<base::Ref<StepHit>> findSheetStep(base::Ref<SheetViewModel> vm, std::string rowKey, FindSheetStepDir dir);

/** Mutates expand/collapse flags on `ui` for `rowKey`; returns true if UI state changed. */
bool toggleSheetRow(base::Ref<SheetUiState> ui, base::Ref<SheetViewModel> vm, std::string rowKey, base::Null<bool> want);

}  // namespace cl::client
