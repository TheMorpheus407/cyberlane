// One panel of the sheet: its frame and head, and its rows laid out by depth, kept by key across frames.
// Design: docs/unreal/modules/ui/shop.md, section SheetPanel.cpp.
// Browser reference: packages/client/src/shop/sheetView.ts, sheetRows.ts, sheetDrawers.ts, ui/shop.css, shop-drawers.css.
#pragma once

#include "CoreMinimal.h"
#include "RowControls.h"

class SBox;
class SCyberlaneScroll;
class SVerticalBox;

class SSheetPanel : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SSheetPanel) : _Env(nullptr), _Panel(0) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  /** 0 body, 1 Programs, 2 passives: named in what the rows tell the inspector. */
  SLATE_ARGUMENT(int32, Panel)
  /** The head's title (the sheet's own label) and its section icon (an atlas cell's id). */
  SLATE_ARGUMENT(FText, Title)
  SLATE_ARGUMENT(FString, Icon)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The panel's rows of this frame. Rows whose key is still there keep their widget; the containers are made again
      only when a row came, went, moved, opened or closed. */
  void Update(cl::view::List<cl::view::ShopRow> Rows);

  virtual bool SupportsKeyboardFocus() const override { return true; }

private:
  using FKept = TMap<FString, TSharedPtr<SShopRow>>;
  /** Makes or reuses the widget of a row. */
  TSharedRef<SShopRow> RowFor(const cl::view::ShopRow& Row, FKept& Kept);
  /** Lays the rows [Begin, End) into Box; InList is the inner list they are already inside. */
  void Lay(SVerticalBox& Box, cl::view::List<cl::view::ShopRow> Rows, int32 Begin, int32 End, cl::view::Text InList, FKept& Kept);
  /** The scroll box of an inner list around its rows, kept by the list's name so that its offset survives. */
  TSharedRef<SWidget> InnerList(cl::view::Text List, const TSharedRef<SVerticalBox>& Content);
  void Rebuild(cl::view::List<cl::view::ShopRow> Rows);
  /** After the rows are shown: the cursor's focus and the scrolls the rows asked for. */
  void Follow(cl::view::List<cl::view::ShopRow> Rows, bool bRebuilt);
  /** The scroll box of an inner list, or null for the panel's own. */
  SCyberlaneScroll* ListScroll(cl::view::Text List) const;
  /** Brings a row into view by the least scrolling, in its inner list and in the panel. */
  void Reveal(const TSharedRef<SShopRow>& Row, cl::view::Text List);
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

  FShopEnv* Env = nullptr;
  int32 Panel = 0;
  TSharedPtr<SCyberlaneScroll> Scroll;
  TSharedPtr<SBox> ListHost;
  /** The rows in display order (the order of the frame's list) and by key. */
  TArray<TSharedPtr<SShopRow>> Ordered;
  FKept ByKey;
  TMap<FString, TSharedPtr<SCyberlaneScroll>> Lists;
  /** The inner lists the last rebuild met; the others are dropped. */
  TSet<FString> ListsSeen;
  /** What the containers were built from; they are built again when it changes. */
  uint32 Structure = 0;
  bool bBuilt = false;
  std::string ActiveKey;
  /** After a rebuild, once its layout has been made (the next update): the widget that gets the focus back, and the
      row with the cursor to bring into view (with its inner list's name). */
  TWeakPtr<SWidget> RefocusAfterLayout;
  EFocusCause RefocusCause = EFocusCause::SetDirectly;
  TWeakPtr<SShopRow> RevealAfterLayout;
  FString RevealList;
};
