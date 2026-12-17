// Pure top-level view-model transformation for the character-sheet shop: dynamic Body stat groups,
// Programs & Passives delegation, family-grouped starters/passives, search, and keyboard nav order.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"
#include "client/shop/purchase.h"
#include "client/shop/sheetProgramView.h"
#include "client/shop/sheetTypes.h"

namespace cl::client {

std::string humanizeGroup(std::string id);

base::Ref<SheetViewModel> buildSheetViewModel(base::Ref<CharacterModel> model, base::Fn<std::string(double index)> slotKey, std::string uplinkKey,
                                              base::Ref<SheetUiState> ui, base::Null<base::Ref<StepFeedback>> feedback,
                                              base::Null<base::Ref<RowError>> rowError);

}  // namespace cl::client
