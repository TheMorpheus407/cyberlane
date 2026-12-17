// A scrolling box with the interface's thin scrollbar.
// Design: docs/unreal/modules/ui/tokens.md, section SScroll, and "The rule of the shared controls".
// Browser reference: ui/components.css:159; how its callers used the box: shop/sheetView.ts:200-297
// (offset kept across a rebuild, the cursor row scrolled into view), presets/orderList.ts:8-32 (sticks to the end).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;

/** Told the new offset in Slate units when the player scrolled (wheel, thumb, keys), never by a setter. */
DECLARE_DELEGATE_OneParam(FOnCyberlaneScrollChanged, float);

/** One vertical scrolling box. Nothing in it animates: every scroll lands at once. */
class SCyberlaneScroll : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneScroll) : _Context(nullptr), _IsContained(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** True (`overscroll-behavior: contain`, every list over the match): the wheel never reaches what lies under the
      box. False: at its end the box lets the wheel through to the scrolling page around it (lists of the menu). */
  SLATE_ARGUMENT(bool, IsContained)
  SLATE_EVENT(FOnCyberlaneScrollChanged, OnUserScrolled)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** Replaces what scrolls; the offset is kept as far as the new content allows. */
  void SetContent(const TSharedRef<SWidget>& InContent);
  float GetScrollOffset() const;
  /** The largest offset (0 while everything fits), as of the last layout. */
  float GetScrollOffsetOfEnd() const;
  void SetScrollOffset(float Offset);
  void ScrollToTop();
  void ScrollToEnd();
  /** Whether the end is within Slack Slate units of the view's lower edge. */
  bool IsAtEnd(float Slack = 1.f) const;
  /** Scrolls the least that brings a descendant wholly into view (the browser's `scrollIntoView({block: "nearest"})`). */
  void ScrollIntoView(const TSharedRef<SWidget>& Descendant);

private:
  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SScrollBox> Box;
  FOnCyberlaneScrollChanged OnUserScrolled;
};
