// The interface's checkbox: a sharp 14 px box, on = an accent centre inside a ring of the surface; with its label.
// Design: docs/unreal/modules/ui/tokens.md, section SCheck, and "The rule of the shared controls".
// Browser reference: ui/components.css:87-92; the label beside it ui/menu.css:138.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class STextBlock;

/** Told the new state when the player toggles the box (never by SetIsChecked). */
DECLARE_DELEGATE_OneParam(FOnCyberlaneCheckChanged, bool);

/**
 * One checkbox and, when a label is given, the label beside it: a click on either toggles. The box shows what it is
 * told: a toggle by the player changes the shown state and tells OnCheckChanged; the screen may set it back.
 */
class SCyberlaneCheck : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneCheck) : _Context(nullptr), _IsChecked(false), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(bool, IsChecked)
  /** The label right of the box (gap 8 px); empty for a bare box. */
  SLATE_ARGUMENT(FText, Label)
  /** False for a switch that gives up the focus at once (the script panel's, `hud.md`): it never takes it. */
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FOnCyberlaneCheckChanged, OnCheckChanged)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  /** Sets the shown state without telling OnCheckChanged (the caller knows). */
  void SetIsChecked(bool bInIsChecked);
  bool IsChecked() const { return bChecked; }
  void SetLabel(const FText& InLabel);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  virtual FCyberlaneFocusRing FocusRing() const override;
  virtual bool ShiftsWhenPressed() const override { return false; }

  bool bChecked = false;
  FOnCyberlaneCheckChanged OnCheckChanged;
  TSharedPtr<STextBlock> LabelBlock;
};
