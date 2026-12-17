// The interface's range control: a 2 px track with an 8 x 16 px handle, dragged or stepped with the arrow keys.
// Design: docs/unreal/modules/ui/tokens.md, section SSlider, and "The rule of the shared controls".
// Browser reference: ui/components.css:96-111.
#pragma once

#include "CoreMinimal.h"
#include "SControl.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/** Told a new value (in the range's units) when a drag or a key changed it (never by SetValue). */
DECLARE_DELEGATE_OneParam(FOnCyberlaneSliderChanged, float);

/** One slider. The caller sets range and value; the control tells every change the player makes. */
class SCyberlaneSlider : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneSlider) : _Context(nullptr), _MinValue(0.f), _MaxValue(100.f), _Value(0.f), _StepSize(1.f), _IsFocusable(true) {}
  /** The interface's context (style, scale); it outlives the widget. */
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(float, MinValue)
  SLATE_ARGUMENT(float, MaxValue)
  SLATE_ARGUMENT(float, Value)
  /** What one arrow key moves the value by; a drag snaps to it. */
  SLATE_ARGUMENT(float, StepSize)
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FOnCyberlaneSliderChanged, OnValueChanged)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);

  void SetRange(float InMinValue, float InMaxValue, float InStepSize);
  /** Sets the value without telling OnValueChanged (the caller knows); ignored while the player drags. */
  void SetValue(float InValue);
  float GetValue() const { return Value; }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnPressMoved(const FVector2D& Local, const FVector2D& LocalSize) override;
  virtual bool OnControlKey(const FKey& Key) override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  virtual FCyberlaneFocusRing FocusRing() const override;
  virtual bool ShiftsWhenPressed() const override { return false; }
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  /** Clamps and snaps a value the player chose, stores it and tells OnValueChanged when it differs. */
  void Commit(float NewValue);

  float MinValue = 0.f;
  float MaxValue = 100.f;
  float Value = 0.f;
  float StepSize = 1.f;
  FOnCyberlaneSliderChanged OnValueChanged;
};
