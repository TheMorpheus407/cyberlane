// The card that explains the row under the pointer or with the focus. One instance over the sheet grid.
// Design: docs/unreal/modules/ui/shop.md, section Inspector.cpp.
// Browser reference: packages/client/src/shop/sheetInspector.ts, ui/shop.css (.sheet-inspector).
#pragma once

#include "CoreMinimal.h"
#include "RowControls.h"

class SRichTextBlock;

class SShopInspector : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopInspector) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  ~SShopInspector();
  /**
   * Once per frame while the sheet shows. Model is the inspected row's card (null: no row is inspected), Panel the
   * panel of that row: the card lies over the column it does not describe. The widget fills the sheet grid.
   */
  void Update(const cl::view::Inspector* Model, int32 Panel);
  /** The shop closed or left the sheet: the card is gone at once. */
  void HideNow();

private:
  virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;

  FShopEnv* Env = nullptr;
  TSharedPtr<SShopBox> Card;
  TSharedPtr<SShopLabel> Title, Badge, Summary;
  TSharedPtr<SRichTextBlock> Counterplay;
  CyberlaneUiText::FKept KeptCounterplay;
  /** The text style of the counterplay line and its bold gold lead; the rich text block points at both. */
  TUniquePtr<class FSlateStyleSet> Runs;
  TUniquePtr<struct FTextBlockStyle> CounterplayStyle;
  /** 0 hidden to 1 shown; moved over 110 ms. */
  float Shown = 0.f;
  bool bWanted = false;
  bool bOverRight = false;
  double LastStep = 0.;
};
