// The interface's one tooltip: the text of what the pointer rests on, shown beside the pointer after the style's wait.
// Design: docs/unreal/modules/ui/tokens.md, section STooltip, and "The rule of the shared controls".
// Browser reference: game/virtualPointer.ts:80-90 (the wait), ui/menu.css:193-207 (the box and its place).
//
// One owner of the wait and one place for the text: a widget is given its tooltip text with
// CyberlaneTooltip::SetText; this file registers the screen that finds the widget under the pointer, waits and shows.
// No screen makes a tooltip, and no widget uses Slate's own SetToolTipText (its look and delay are the engine's).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

namespace CyberlaneTooltip {
/**
 * Gives a widget its tooltip text; an empty text takes it away. The nearest widget with a text at or above the one
 * under the pointer counts. Compares, so it may be called in every update. The widget must be hit-testable for the
 * pointer to find it (Visible, not HitTestInvisible).
 */
void SetText(SWidget& Widget, const FText& Text);
/** The widget's own tooltip text; empty without one. */
FText TextOf(const SWidget& Widget);
}  // namespace CyberlaneTooltip

/** The tooltip's layer: a full-viewport, hit-test-invisible widget that places the one box. Made by this file's screen. */
class SCyberlaneTooltip : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneTooltip) : _Context(nullptr) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** Once per frame, from the screen's update: finds what the pointer rests on, advances the wait, shows or hides. */
  void Follow();
  /** Shows a text at a pointer position in Slate units of the viewport at once, without a wait (pictures and tests). */
  void ShowAt(const FText& Text, FVector2D Pointer);
  void Hide();
  bool IsShown() const { return bShown; }

private:
  virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;

  const FCyberlaneUiContext* Context = nullptr;
  /** What the pointer rested on at the last Follow; compared only. */
  TWeakPtr<SWidget> RestingOn;
  double RestingSince = 0.0;
  FVector2D Pointer = FVector2D::ZeroVector;
  bool bShown = false;
  TSharedPtr<class STextBlock> Label;
};
