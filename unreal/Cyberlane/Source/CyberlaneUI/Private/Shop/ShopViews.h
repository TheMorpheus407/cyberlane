// The parts the shop's window swaps in and out: the two views of the Program editor and the left column of the
// build-order editor. Each follows the frame by itself; ShopWindow.cpp makes them, updates the one that shows and
// asks it first when Escape is pressed.
// Design: docs/unreal/modules/ui/shop.md, "The advanced Program editor", OrderEditor.cpp.
#pragma once

#include "CoreMinimal.h"
#include "RowControls.h"

/** A part of the window that is shown for one view of the shop and follows the frame while it shows. */
class SShopView : public SCompoundWidget {
public:
  /** Once per frame while the view shows; Frame is the context's frame. */
  virtual void Update(const cl::view::Frame& Frame) = 0;
  /** The view was just shown: its first control takes the keyboard focus (the list's `New Program`, the form's `‹ Programs`). */
  virtual void TakeFocus() {}
  /** Escape was pressed in the window: true when the view closed something of its own (the add menu) and the
      window stays open; false when the window is to close. */
  virtual bool CloseOnEscape() { return false; }
  /** The view is no longer shown (the shop closed or changed its view): it drops what was open (the add menu). */
  virtual void Leave() {}
};

namespace ShopViews {
/** The editor's list of the build's Programs (EditorList.cpp). */
TSharedRef<SShopView> MakeEditorList(FShopEnv& Env);
/** The edit view of one Program: toolbar, notice, banner, header and the tree of cards (EditorForm.cpp). */
TSharedRef<SShopView> MakeEditorForm(FShopEnv& Env);
/** The left column of the build-order editor: name, figure, the purchase order, footer, export (OrderEditor.cpp). */
TSharedRef<SShopView> MakeOrderColumn(FShopEnv& Env);
}  // namespace ShopViews
