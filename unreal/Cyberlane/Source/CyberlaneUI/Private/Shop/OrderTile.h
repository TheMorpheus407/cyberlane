// The body of the menu's "Build orders" tile: the intro, the auto-buy chooser, the saved orders with their buttons,
// the actions, the share note, the status and the storage line. The menu (Menu/HomeTiles.cpp) shows it in its drawer:
// the drawer's frame and title and the small card with its note (`Home::ordersNote`) are the menu's.
// Design: docs/unreal/modules/ui/shop.md, section OrderTile.cpp; docs/unreal/modules/ui/menus.md, MenuShell.cpp.
// Browser reference: packages/client/src/presets/menuPanel.ts, ui/presets.css.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SCyberlaneButton;
class SCyberlaneSelect;
class SShopBox;
class SShopLabel;
class SVerticalBox;

class SCyberlaneOrderTile : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneOrderTile) : _Context(nullptr) {}
  /** The interface's context (style, scale, Send); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** Once per frame while the tile is open and Context.Frame is set: shows `Frame::orders` and passes on what the
      client wrote out for a file or the clipboard. */
  void Update(const FCyberlaneUiContext& Context);
  /** Puts the keyboard focus on the tile's first action (`New build order`). */
  void TakeFocus();

private:
  struct FItem;
  /** The saved orders' rows are made again when their ids changed; else only their words follow. */
  void RebuildItems(const cl::view::BuildOrders& Orders);
  void RebuildChooser(const cl::view::BuildOrders& Orders);

  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual void OnDragEnter(const FGeometry& Geometry, const FDragDropEvent& Event) override;
  virtual void OnDragLeave(const FDragDropEvent& Event) override;
  virtual FReply OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event) override;
  virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;

  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SShopLabel> Intro, ChooserLabel, Status, Storage;
  TSharedPtr<SWidget> ChooserBox;
  TSharedPtr<SCyberlaneSelect> Chooser;
  TSharedPtr<SVerticalBox> Items;
  TSharedPtr<SShopBox> StatusBox;
  TSharedPtr<SCyberlaneButton> NewOrder, ImportFile, Paste;
  TArray<TSharedPtr<FItem>> Rows;
  /** The chooser's entries as the intent names them, in the select's order, and the figure it is for. */
  TArray<std::string> ChooserIds;
  std::string Figure;
  uint32 ItemsBuilt = 0;
  uint32 ChooserBuilt = 0;
  bool bItemsBuilt = false;
  bool bChooserBuilt = false;
  /** Something from outside the game is dragged over the tile: the dashed outline shows. */
  bool bDropTarget = false;
};

// The menu hosts the tile as one of its parts (Menu/MenuParts.h). The factory is
// declared and defined where that header is in the tree, so that this file builds before and after the two parts meet.
#if __has_include("Menu/MenuParts.h")
#include "Menu/MenuParts.h"
namespace CyberlaneMenu {
/** The body of the menu's Build orders entry (HomeTiles.cpp puts it into the entry `orders`). */
TSharedRef<SCyberlaneMenuPart> MakeOrderTile(FCyberlaneUiContext& Context);
}  // namespace CyberlaneMenu
#endif
