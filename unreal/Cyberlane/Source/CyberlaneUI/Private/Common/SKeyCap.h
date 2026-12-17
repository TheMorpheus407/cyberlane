// A key's label in a cap: inline in a text, inside a guide, or as the key list's button that waits for a key.
// Design: docs/unreal/modules/ui/tokens.md, section SKeyCap, and "The rule of the shared controls".
// Browser reference: ui/components.css:127-131 (the cap), ui/keys.css:10-12 (the button),
// game/guide/firstCastGuide.css and firstProgramGuide.css:20-26 (the guides' caps).
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;

/** The presentations of a key label. */
enum class ECyberlaneKeyCapVariant : uint8 {
  /** The inline cap: 16 px high, at least 16 px wide, 3 px horizontal padding. No pointer, no focus. */
  Inline,
  /** A guide's cap: side GuideSideEm of GuideTextPx, accent-dim border, accent text at 0.85 em. No pointer, no focus. */
  Guide,
  /** The key list's button: 24 px high, at least 64 px wide, 8 px padding; hover and keyboard focus border accent. */
  Button
};

/**
 * One key cap. The label comes from CyberlaneKeyMap::Label. Only the Button variant is a control in the sense of
 * SCyberlaneControl; the other two take no pointer (HitTestInvisible) and no focus.
 */
class SCyberlaneKeyCap : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneKeyCap)
      : _Context(nullptr), _Variant(ECyberlaneKeyCapVariant::Inline), _GuideSideEm(1.4f), _GuideTextPx(0.f), _IsWaitingForKey(false) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  /** The key's label (CyberlaneKeyMap::Label). */
  SLATE_ARGUMENT(FText, Label)
  /** Fixed at construction. */
  SLATE_ARGUMENT(ECyberlaneKeyCapVariant, Variant)
  /** Guide: the cap's height and least width in em of the cap's own text (first cast 1.4, first Program 1.5). */
  SLATE_ARGUMENT(float, GuideSideEm)
  /** Guide: the size in px of the guide's line of text the cap stands in; the cap's own text is 0.85 of it. */
  SLATE_ARGUMENT(float, GuideTextPx)
  /** Button: what it shows while it waits (the key list's "Press a key", worded by the screen). */
  SLATE_ARGUMENT(FText, WaitingText)
  /** Button: it waits for the next key: border and text accent, WaitingText in place of the label. */
  SLATE_ARGUMENT(bool, IsWaitingForKey)
  /** Button: clicked or activated. */
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetLabel(const FText& InLabel);
  /** Guide: the guide's text size changed with the viewport. */
  void SetGuideTextPx(float InGuideTextPx);
  void SetIsWaitingForKey(bool bInIsWaitingForKey);
  bool IsWaitingForKey() const { return bWaiting; }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual bool ShiftsWhenPressed() const override { return Variant == ECyberlaneKeyCapVariant::Button; }
  /** Applies variant, guide size and waiting state to box and text. */
  void Relayout();

  ECyberlaneKeyCapVariant Variant = ECyberlaneKeyCapVariant::Inline;
  float GuideSideEm = 1.4f;
  float GuideTextPx = 0.f;
  bool bWaiting = false;
  FText Label;
  FText WaitingText;
  FSimpleDelegate OnClicked;
  TSharedPtr<STextBlock> LabelBlock;
  TSharedPtr<class SBox> Box;
};
