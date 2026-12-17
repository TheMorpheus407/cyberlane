// Shared view-model and UI-state types for the character-sheet shop (pure, no DOM).
#include "client/shop/sheetTypes.h"

namespace cl::client {

base::Ref<SheetUiState> createSheetUiState() {
  return base::make<SheetUiState>({
      .query = "",
      .collapsedGroups = base::Set<std::string>{},
      .expandedPrograms = base::Set<std::string>{},
      .expandedEffects = base::Set<std::string>{},
      .openParamScaling = base::Set<std::string>{},
      .scalingQueries = base::Map<std::string, std::string>{},
      .openStarterSlot = base::none,
      .openAddEffects = base::Set<std::string>{},
      .openAddScaling = base::Set<std::string>{},
      .openSelectors = base::Set<std::string>{},
      .openRechargeAdd = base::Set<std::string>{},
      .addPassiveOpen = false,
      .familyFilter = base::Map<std::string, SheetUiStateFamilyFilter>{},
  });
}

}  // namespace cl::client
