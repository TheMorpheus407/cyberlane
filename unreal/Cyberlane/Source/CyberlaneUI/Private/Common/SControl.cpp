// The behaviour every shared control has alike. Design: docs/unreal/modules/ui/tokens.md, "The rule of the shared
// controls". Browser reference: ui/components.css:40-51.
#include "SControl.h"

#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "UiBrushes.h"

namespace CyberlaneControl {
bool Same(const FCyberlaneControlTone& A, const FCyberlaneControlTone& B) {
  return A.Fill == B.Fill && A.Line == B.Line && A.Ink == B.Ink;
}

bool Activates(const FKey& Key) {
  return Key == EKeys::Enter || Key == EKeys::SpaceBar;
}

}  // namespace CyberlaneControl

bool SCyberlaneControl::IsKeyboardFocus(EFocusCause Cause) {
  return Cause == EFocusCause::Navigation || Cause == EFocusCause::SetDirectly;
}

void SCyberlaneControl::SetShowsFocusRing(bool bInShows) {
  if (bFocusRing != bInShows) {
    bFocusRing = bInShows;
    Restyle();
  }
}

void SCyberlaneControl::ConstructControl(const FCyberlaneUiContext* InContext, bool bInIsFocusable) {
  check(InContext && InContext->Style);
  Context = InContext;
  bFocusable = bInIsFocusable;
  // The browser's `cursor: pointer` on everything that can be clicked.
  SetCursor(EMouseCursor::Hand);
  From = To = Shown = ToneOf(State());
  Blend = 1.f;
}

void SCyberlaneControl::SetIsFocusable(bool bInIsFocusable) {
  bFocusable = bInIsFocusable;
}

void SCyberlaneControl::TakeFocus() {
  if (bFocusable && FSlateApplication::IsInitialized()) {
    FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
  }
}

void SCyberlaneControl::ShowStateForPicture(const TOptional<FCyberlaneControlState>& InState) {
  PictureState = InState;
  Invalidate(EInvalidateWidgetReason::Paint);
}

FCyberlaneControlState SCyberlaneControl::State() const {
  if (PictureState.IsSet()) {
    return PictureState.GetValue();
  }
  return {IsEnabled(), IsHovered(), bPressed, bFocused, bFocusRing};
}

void SCyberlaneControl::Restyle() {
  // The enabled states' tone is tracked even while the control is disabled, so that it is right the moment it is
  // enabled again; the disabled tone is chosen while painting.
  FCyberlaneControlState Enabled = State();
  Enabled.bEnabled = true;
  const FCyberlaneControlTone Target = ToneOf(Enabled);
  Invalidate(EInvalidateWidgetReason::Paint);
  if (CyberlaneControl::Same(Target, To)) {
    return;
  }
  From = Shown;
  To = Target;
  Blend = 0.f;
  if (!ToneTimer.IsValid()) {
    ToneTimer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SCyberlaneControl::StepTone));
  }
}

EActiveTimerReturnType SCyberlaneControl::StepTone(double /*Time*/, float DeltaSeconds) {
  const FCyberlaneUiStyle& Tokens = Style();
  Blend = Tokens.Fast > 0.f ? FMath::Min(1.f, Blend + DeltaSeconds / Tokens.Fast) : 1.f;
  Invalidate(EInvalidateWidgetReason::Paint);
  if (Blend >= 1.f) {
    Shown = To;
    ToneTimer.Reset();
    return EActiveTimerReturnType::Stop;
  }
  // CSS moves a colour per channel in sRGB: the style's Mix.
  const float Eased = Tokens.Ease(Blend);
  Shown.Fill = FCyberlaneUiStyle::Mix(To.Fill, Eased, From.Fill);
  Shown.Line = FCyberlaneUiStyle::Mix(To.Line, Eased, From.Line);
  Shown.Ink = FCyberlaneUiStyle::Mix(To.Ink, Eased, From.Ink);
  return EActiveTimerReturnType::Continue;
}

void SCyberlaneControl::SetPressed(bool bInPressed) {
  if (bPressed == bInPressed) {
    return;
  }
  bPressed = bInPressed;
  if (ShiftsWhenPressed()) {
    // `transform: translateY(1px)`, instant.
    SetRenderTransform(bPressed ? TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0.f, 1.f))) : TOptional<FSlateRenderTransform>());
  }
  Restyle();
}

int32 SCyberlaneControl::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& /*State*/) const {
  CyberlaneUiBrushes::Fill(Paint, Tone.Fill);
  return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, 1.f, Tone.Line);
}

int32 SCyberlaneControl::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                 int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  FCyberlaneControlState Now = State();
  if (!PictureState.IsSet()) {
    Now.bEnabled = ShouldBeEnabled(bParentEnabled);
  }
  if (!Now.bEnabled) {
    Now.bHovered = Now.bPressed = Now.bFocused = Now.bFocusRing = false;
  }
  const FCyberlaneControlTone Tone = PictureState.IsSet() || !Now.bEnabled ? ToneOf(Now) : Shown;
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;

  int32 Layer = PaintFace({OutDrawElements, LayerId, AllottedGeometry, Opacity}, Tone, Now);

  FArrangedChildren Arranged(EVisibility::Visible);
  ArrangeChildren(AllottedGeometry, Arranged);
  if (Arranged.Num() > 0) {
    const FArrangedWidget& Child = Arranged[0];
    // The content's text inherits the state's ink. It is painted as enabled: the disabled state's colours are the
    // sheet's own (a disabled current tab keeps its ink), and the engine's disabled effect would dim them once more.
    const FWidgetStyle ContentStyle = FWidgetStyle(InWidgetStyle).SetForegroundColor(Tone.Ink);
    Layer = Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, MyCullingRect, OutDrawElements, Layer + 1, ContentStyle, true);
  }
  if (Now.bFocusRing) {
    const FCyberlaneFocusRing Ring = FocusRing();
    Layer = CyberlaneUiBrushes::FocusOutline({OutDrawElements, Layer + 1, AllottedGeometry, Opacity}, Ring.Width, Ring.Gap, Style().CAccent);
  }
  return Layer;
}

void SCyberlaneControl::OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) {
  SCompoundWidget::OnMouseEnter(Geometry, Event);
  Restyle();
}

void SCyberlaneControl::OnMouseLeave(const FPointerEvent& Event) {
  SCompoundWidget::OnMouseLeave(Event);
  Restyle();
}

FReply SCyberlaneControl::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) {
  // Every button ends on a control: a right click on a button over the match is no move order.
  if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !IsEnabled()) {
    return FReply::Handled();
  }
  SetPressed(true);
  OnPressMoved(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry.GetLocalSize());
  FReply Reply = FReply::Handled().CaptureMouse(AsShared());
  if (bFocusable) {
    Reply.SetUserFocus(AsShared(), EFocusCause::Mouse);
  }
  return Reply;
}

FReply SCyberlaneControl::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) {
  // Slate sends this in place of the second press of a fast pair: two clicks stay two clicks.
  return OnMouseButtonDown(Geometry, Event);
}

FReply SCyberlaneControl::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) {
  if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed || bKeyHeld) {
    return FReply::Handled();
  }
  const bool bOver = Geometry.IsUnderLocation(Event.GetScreenSpacePosition());
  // The handler may drop the last reference to this control (a screen that rebuilds itself).
  const TSharedRef<SWidget> Keep = AsShared();
  SetPressed(false);
  if (bOver && IsEnabled()) {
    OnActivated();
  }
  return FReply::Handled().ReleaseMouseCapture();
}

FReply SCyberlaneControl::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) {
  if (!bPressed || bKeyHeld || !HasMouseCapture()) {
    return FReply::Unhandled();
  }
  OnPressMoved(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry.GetLocalSize());
  return FReply::Handled();
}

void SCyberlaneControl::OnMouseCaptureLost(const FCaptureLostEvent& /*Event*/) {
  if (!bKeyHeld) {
    SetPressed(false);
  }
}

FReply SCyberlaneControl::OnKeyDown(const FGeometry& /*Geometry*/, const FKeyEvent& Event) {
  if (!IsEnabled()) {
    return FReply::Unhandled();
  }
  if (OnControlKey(Event.GetKey())) {
    return FReply::Handled();
  }
  if (CyberlaneControl::Activates(Event.GetKey())) {
    if (!Event.IsRepeat() && !bPressed) {
      bKeyHeld = true;
      SetPressed(true);
    }
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

FReply SCyberlaneControl::OnKeyUp(const FGeometry& /*Geometry*/, const FKeyEvent& Event) {
  if (!bKeyHeld || !CyberlaneControl::Activates(Event.GetKey())) {
    return FReply::Unhandled();
  }
  const TSharedRef<SWidget> Keep = AsShared();
  bKeyHeld = false;
  SetPressed(false);
  if (IsEnabled()) {
    OnActivated();
  }
  return FReply::Handled();
}

FReply SCyberlaneControl::OnFocusReceived(const FGeometry& /*Geometry*/, const FFocusEvent& Event) {
  const EFocusCause Cause = Event.GetCause();
  bFocused = true;
  bFocusRing = Cause == EFocusCause::WindowActivate ? bRingBeforeWindowChange : IsKeyboardFocus(Cause);
  Restyle();
  return FReply::Handled();
}

void SCyberlaneControl::OnFocusLost(const FFocusEvent& Event) {
  bRingBeforeWindowChange = Event.GetCause() == EFocusCause::WindowActivate && bFocusRing;
  bFocused = false;
  bFocusRing = false;
  if (bKeyHeld) {
    bKeyHeld = false;
    SetPressed(false);
  }
  Restyle();
}
