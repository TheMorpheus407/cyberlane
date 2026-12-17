// The interface's range control. Design: docs/unreal/modules/ui/tokens.md, section SSlider.
// Browser reference: ui/components.css:96-111.
#include "SSlider.h"

#include "UiBrushes.h"

namespace CyberlaneSlider {
constexpr float Height = 16.f;
constexpr float HandleWidth = 8.f;
constexpr float TrackHeight = 2.f;
// A range input's own width in the browsers (129 px in Chromium, 160 px in Firefox); callers give the sheet's width.
constexpr float DefaultWidth = 129.f;

/** The handle's left edge for a value's share of the range: the handle stays inside the box, as the browser's thumb. */
double HandleLeft(double Share, double Width) {
  return Share * FMath::Max(0., Width - HandleWidth);
}
}  // namespace CyberlaneSlider

void SCyberlaneSlider::Construct(const FArguments& InArgs) {
  OnValueChanged = InArgs._OnValueChanged;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);
  SetRange(InArgs._MinValue, InArgs._MaxValue, InArgs._StepSize);
  SetValue(InArgs._Value);
}

void SCyberlaneSlider::SetRange(float InMinValue, float InMaxValue, float InStepSize) {
  const float NewMax = FMath::Max(InMinValue, InMaxValue);
  if (MinValue == InMinValue && MaxValue == NewMax && StepSize == InStepSize) {
    return;
  }
  MinValue = InMinValue;
  MaxValue = NewMax;
  StepSize = InStepSize;
  Value = FMath::Clamp(Value, MinValue, MaxValue);
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneSlider::SetValue(float InValue) {
  // While the player drags, the handle is the player's: a value from an older frame must not pull it back.
  if (IsPressed()) {
    return;
  }
  const float Clamped = FMath::Clamp(InValue, MinValue, MaxValue);
  if (Value != Clamped) {
    Value = Clamped;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneSlider::Commit(float NewValue) {
  float Snapped = NewValue;
  if (StepSize > 0.f) {
    Snapped = MinValue + FMath::RoundToFloat((NewValue - MinValue) / StepSize) * StepSize;
  }
  Snapped = FMath::Clamp(Snapped, MinValue, MaxValue);
  if (Snapped == Value) {
    return;
  }
  Value = Snapped;
  Invalidate(EInvalidateWidgetReason::Paint);
  OnValueChanged.ExecuteIfBound(Value);
}

void SCyberlaneSlider::OnPressMoved(const FVector2D& Local, const FVector2D& LocalSize) {
  const double Travel = LocalSize.X - CyberlaneSlider::HandleWidth;
  const double Share = Travel > 0. ? FMath::Clamp((Local.X - CyberlaneSlider::HandleWidth * 0.5) / Travel, 0., 1.) : 0.;
  Commit(MinValue + float(Share) * (MaxValue - MinValue));
}

bool SCyberlaneSlider::OnControlKey(const FKey& Key) {
  const float Step = StepSize > 0.f ? StepSize : (MaxValue - MinValue) / 100.f;
  if (Key == EKeys::Left || Key == EKeys::Down) {
    Commit(Value - Step);
  } else if (Key == EKeys::Right || Key == EKeys::Up) {
    Commit(Value + Step);
  } else if (Key == EKeys::Home) {
    Commit(MinValue);
  } else if (Key == EKeys::End) {
    Commit(MaxValue);
  } else {
    return false;
  }
  return true;
}

// Fill: the handle and the track left of it. Line: the track right of it.
FCyberlaneControlTone SCyberlaneSlider::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  if (!State.bEnabled) return {S.CInk3, S.CLine, S.CInk};
  return {State.bHovered ? S.CAccentHover : S.CAccent, S.CLineStrong, S.CInk};
}

int32 SCyberlaneSlider::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& /*State*/) const {
  using namespace CyberlaneUiBrushes;
  const FVector2D Size(Paint.Geometry.GetLocalSize());
  const double Share = MaxValue > MinValue ? (Value - MinValue) / (MaxValue - MinValue) : 0.;
  const double Left = CyberlaneSlider::HandleLeft(Share, Size.X);
  const double TrackTop = (Size.Y - CyberlaneSlider::TrackHeight) * 0.5;
  const double Right = Left + CyberlaneSlider::HandleWidth;
  FillRect(Paint, FVector2D(0., TrackTop), FVector2D(Left, CyberlaneSlider::TrackHeight), Tone.Fill);
  FillRect(Paint, FVector2D(Right, TrackTop), FVector2D(Size.X - Right, CyberlaneSlider::TrackHeight), Tone.Line);
  FillRect(Paint, FVector2D(Left, (Size.Y - CyberlaneSlider::Height) * 0.5), FVector2D(CyberlaneSlider::HandleWidth, CyberlaneSlider::Height), Tone.Fill);
  return Paint.Layer;
}

FCyberlaneFocusRing SCyberlaneSlider::FocusRing() const {
  return {1.f, 2.f};
}

FVector2D SCyberlaneSlider::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  return FVector2D(CyberlaneSlider::DefaultWidth, CyberlaneSlider::Height);
}
