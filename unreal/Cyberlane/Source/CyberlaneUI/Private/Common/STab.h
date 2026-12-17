// A tab of a row of tabs: a word with a 2 px line under it, the current one in ink over the accent line.
// Design: docs/unreal/modules/ui/tokens.md, section STab, and "The rule of the shared controls".
// Browser reference: ui/components.css:115-120.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;

/** One tab. The row that holds the tabs decides which is current: a click only tells. */
class SCyberlaneTab : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneTab) : _Context(nullptr), _IsCurrent(false), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The tab's word; shown in upper case. */
  SLATE_ARGUMENT(FText, Text)
  SLATE_ARGUMENT(bool, IsCurrent)
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetText(const FText& InText);
  void SetIsCurrent(bool bInIsCurrent);
  bool IsCurrent() const { return bCurrent; }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;

  bool bCurrent = false;
  FSimpleDelegate OnClicked;
  TSharedPtr<STextBlock> Label;
};
