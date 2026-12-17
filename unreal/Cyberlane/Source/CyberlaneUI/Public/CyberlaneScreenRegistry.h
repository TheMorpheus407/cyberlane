/** Slate screen registry from docs/unreal/modules/UI.md, section 3 (Files). Browser files: none. */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"
#include "Templates/Function.h"
#include "Templates/SharedPointer.h"

/** Slate widget made for a registered screen. */
class SWidget;
/** Shared context that every screen receives by reference. */
struct FCyberlaneUiContext;
namespace cl::view {
/** Current frame used to decide which screens are shown. */
struct Frame;
}  // namespace cl::view

/** Draw layer, widget factory and per-frame visibility test for one registered screen. */
struct FCyberlaneScreenEntry {
  /** Draw order: higher is in front. */
  int32 Layer = 0;
  /** Makes the screen's widget with the shared UI context. */
  TFunction<TSharedRef<SWidget>(FCyberlaneUiContext&)> Make;
  /** Returns true when the screen host should show this screen for the frame. */
  TFunction<bool(const cl::view::Frame&)> Shown;
  /**
   * How the screen follows the frame: the host calls it once per applied frame for the widget Make returned, while
   * the screen is shown and Context.Frame is set (the only time a widget reads the frame). The screen takes from the
   * frame's models what it shows and updates the widgets it is made of. Empty for a screen that never changes.
   */
  TFunction<void(SWidget& Screen, const FCyberlaneUiContext& Context)> Update;
};
/** Screens and HUD elements registered by id. */
using FCyberlaneScreenRegistry = TCyberlaneRegistry<FCyberlaneScreenEntry>;
/** Access to the screen registry. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEUI_API, Screen)
