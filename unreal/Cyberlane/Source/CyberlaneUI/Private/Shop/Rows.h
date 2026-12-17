// The row widgets of the sheet, one maker per row kind; each is defined by the file of its kind
// (docs/unreal/modules/ui/shop.md, "Which browser row is which RowKind"). SheetPanel.cpp makes a row by its kind.
#pragma once

#include "RowControls.h"

namespace ShopRows {
// Each makes the widget for a row of its kind. Row is the row as the frame has it when the widget is made: a maker
// reads from it only what never changes for a key (the compact form of a pill, which form of a heading it is).
TSharedRef<SShopRow> MakeGroupHeader(FShopEnv& Env, const cl::view::ShopRow& Row);     // RowGroup.cpp
TSharedRef<SShopRow> MakeStat(FShopEnv& Env, const cl::view::ShopRow& Row);            // RowStat.cpp
TSharedRef<SShopRow> MakeEmptySlot(FShopEnv& Env, const cl::view::ShopRow& Row);       // RowEmptySlot.cpp
TSharedRef<SShopRow> MakeFamilyBar(FShopEnv& Env, const cl::view::ShopRow& Row);       // RowFamilyBar.cpp
TSharedRef<SShopRow> MakeFamilyHeading(FShopEnv& Env, const cl::view::ShopRow& Row);   // RowSection.cpp
TSharedRef<SShopRow> MakeStarter(FShopEnv& Env, const cl::view::ShopRow& Row);         // RowStarter.cpp
TSharedRef<SShopRow> MakeEquipped(FShopEnv& Env, const cl::view::ShopRow& Row);        // RowEquipped.cpp
TSharedRef<SShopRow> MakeInnate(FShopEnv& Env, const cl::view::ShopRow& Row);          // RowInnate.cpp
TSharedRef<SShopRow> MakeSelectorStrip(FShopEnv& Env, const cl::view::ShopRow& Row);   // RowSelector.cpp
TSharedRef<SShopRow> MakeSelector(FShopEnv& Env, const cl::view::ShopRow& Row);        // RowSelector.cpp
TSharedRef<SShopRow> MakeSelectorOption(FShopEnv& Env, const cl::view::ShopRow& Row);  // RowSelectorOption.cpp
TSharedRef<SShopRow> MakeSectionTitle(FShopEnv& Env, const cl::view::ShopRow& Row);    // RowSection.cpp
TSharedRef<SShopRow> MakeRechargeSource(FShopEnv& Env, const cl::view::ShopRow& Row);  // RowRecharge.cpp
TSharedRef<SShopRow> MakeEffect(FShopEnv& Env, const cl::view::ShopRow& Row);          // RowEffect.cpp
TSharedRef<SShopRow> MakeStepRow(FShopEnv& Env, const cl::view::ShopRow& Row);         // RowStep.cpp
TSharedRef<SShopRow> MakeRemoval(FShopEnv& Env, const cl::view::ShopRow& Row);         // RowRemoval.cpp
TSharedRef<SShopRow> MakeChoice(FShopEnv& Env, const cl::view::ShopRow& Row);          // RowChoice.cpp
TSharedRef<SShopRow> MakeActions(FShopEnv& Env, const cl::view::ShopRow& Row);         // RowActions.cpp
TSharedRef<SShopRow> MakeSearch(FShopEnv& Env, const cl::view::ShopRow& Row);          // RowNote.cpp
TSharedRef<SShopRow> MakeNote(FShopEnv& Env, const cl::view::ShopRow& Row);            // RowNote.cpp

/** Whether a row belongs to a selector's tray (its inner list is named "tray:<selector row>"). */
inline bool InTray(const cl::view::ShopRow& Row) {
  return Row.list.substr(0, 5) == "tray:";
}
}  // namespace ShopRows
