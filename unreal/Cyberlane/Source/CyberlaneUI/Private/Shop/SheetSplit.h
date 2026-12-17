// The sheet's right column: Programs above Passives with a grip between them that the player drags.
// Design: docs/unreal/modules/ui/shop.md, section "The sheet grid" ("The split between Programs and Passives").
// No browser file corresponds to it: the browser held the two at 1.48 : 0.76 and shrank the Passives panel to its
// rows while a Program was open (ui/shop.css), which is too small to plan a build in.
#pragma once

#include "CoreMinimal.h"
#include "RowControls.h"
#include "Widgets/SBoxPanel.h"

namespace SheetSplit {
/** The Passives panel's share of the column's height (without the grip) until the player chose another. */
constexpr float DefaultShare = 0.5f;
/** The player's share as stored (GameUserSettings.ini, [CyberlaneInterface] ShopPassivesShare), else the default. */
float StoredShare();
/** Keeps the player's share; the default is kept by removing the entry. */
void StoreShare(float Share);
/** The least height of either panel in a column: MinPanel, but never more than 0.3 of what the two share. */
float LeastPanel(float Shared, float MinPanel);
/** A share held so that neither panel is lower than LeastPanel. Shared: the column's height without the grip. */
float ClampShare(float Share, float Shared, float MinPanel);
}  // namespace SheetSplit

/** The column. Top and Bottom fill it in the ratio (1 − share) : share; the grip between them is as high as the gap. */
class SSheetSplit : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SSheetSplit) : _Env(nullptr), _Gap(12.f) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  /** The grip's height: the gap between the two panels. */
  SLATE_ARGUMENT(float, Gap)
  SLATE_NAMED_SLOT(FArguments, Top)
  SLATE_NAMED_SLOT(FArguments, Bottom)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The bottom panel's share in force. */
  float Share() const { return ShareNow; }
  /** The pointer drags the grip: its middle goes to this height (absolute), as far as the least heights allow. */
  void DragTo(float AbsoluteY);
  /** The drag ended: the share is stored. */
  void Keep() const;
  /** A double click on the grip: the default share again, stored. */
  void Reset();

private:
  virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
  void Apply(float Share);

  FShopEnv* Env = nullptr;
  float Gap = 12.f;
  float MinPanel = 190.f;
  float ShareNow = SheetSplit::DefaultShare;
  /** The share the player asked for; a low viewport may hold ShareNow away from it for as long as it is low. */
  float Wanted = SheetSplit::DefaultShare;
  SVerticalBox::FSlot* TopSlot = nullptr;
  SVerticalBox::FSlot* BottomSlot = nullptr;
};
