// The frame of the HUD's elements: see HudElement.h.
#include "HudElement.h"

#include "Common/UiText.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void SCyberlaneHudElement::Construct(const FArguments&, const FCyberlaneUiContext& InContext) {
  Context = &InContext;
  // An element that takes the pointer says so itself; the others let it through to the field.
  SetVisibility(EVisibility::HitTestInvisible);
}

FVector2D SCyberlaneHudElement::ComputeDesiredSize(float) const {
  return FVector2D(Box.Right - Box.Left, Box.Bottom - Box.Top);
}

int32 SCyberlaneHudElement::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements,
                                    int32 LayerId, const FWidgetStyle& InWidgetStyle, bool) const {
  LastScale = AllottedGeometry.Scale;
  if (!Context || !Context->Style || Box.Right <= Box.Left || Box.Bottom <= Box.Top) return LayerId;
  const CyberlaneHudPaint::FSurface Canvas{OutDrawElements, LayerId, AllottedGeometry, *Context, InWidgetStyle.GetColorAndOpacityTint().A};
  Draw(Canvas);
  // Text with a drop shadow draws one layer above the canvas's.
  return Canvas.Layer + 1;
}

void SCyberlaneHudScreen::Construct(const FArguments&, const TSharedRef<SCyberlaneHudElement>& InElement) {
  HudElement = InElement;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  ChildSlot[InElement];
}

void SCyberlaneHudScreen::Update(const FCyberlaneUiContext& InContext) {
  const FSlateRect Before = HudElement->GetBox();
  HudElement->Take(InContext);
  // The element's copy changed: it is painted anew; its place only when the box moved.
  Invalidate(Before == HudElement->GetBox() ? EInvalidateWidgetReason::Paint : EInvalidateWidgetReason::Layout);
}

void SCyberlaneHudScreen::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const {
  const FSlateRect& Box = HudElement->GetBox();
  if (Box.Right <= Box.Left || Box.Bottom <= Box.Top || !ArrangedChildren.Accepts(HudElement->GetVisibility())) return;
  ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(HudElement.ToSharedRef(), FVector2f(Box.Right - Box.Left, Box.Bottom - Box.Top),
                                                        FSlateLayoutTransform(FVector2f(Box.Left, Box.Top))));
}

FVector2D SCyberlaneHudScreen::ComputeDesiredSize(float) const {
  return FVector2D::ZeroVector;
}

bool FCyberlaneHudText::Set(cl::view::Text From, bool bUpper) {
  if (bSet && Bytes == From) return false;
  Bytes.assign(From);
  Shown = CyberlaneUiText::String(From);
  if (bUpper) Shown = CyberlaneUiText::Upper(Shown);
  bSet = true;
  return true;
}

void CyberlaneHud::UpdateScreen(SWidget& Screen, const FCyberlaneUiContext& Context) {
  static_cast<SCyberlaneHudScreen&>(Screen).Update(Context);
}

bool CyberlaneHud::InMatch(const cl::view::Frame& Frame) {
  // From the loading on (the frame carries the match's HUD models from then): behind the loading card every element is
  // built and drawn once, so that its pictures are in memory and its pipelines compiled before the card goes, and
  // under the countdown the HUD stands as the browser's did (game.ts built it with the match's start message).
  // -CyberlaneLoadingBefore is the proof's switch for the loading as it was (CyberlaneGame, Flow/ScreenFlow.cpp).
  static const bool bBefore = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneLoadingBefore"));
  return Frame.screen == cl::view::Screen::Match || (!bBefore && Frame.screen == cl::view::Screen::Loading);
}
