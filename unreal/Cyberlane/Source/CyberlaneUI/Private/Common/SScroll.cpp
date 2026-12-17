// A scrolling box with the interface's thin scrollbar. Design: docs/unreal/modules/ui/tokens.md, section SScroll.
// Browser reference: ui/components.css:159.
#include "SScroll.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Widgets/Layout/SScrollBox.h"

namespace CyberlaneScroll {
// CSS `scrollbar-width: thin` is the platform's width (6 to 8 px); the sheet takes 6.
constexpr float BarWidth = 6.f;

// The two styles the engine's scroll box keeps pointers to: made once from the one style table, alive for the process.
const FScrollBoxStyle& BoxStyle() {
  static const FScrollBoxStyle Style = [] {
    FScrollBoxStyle Made;
    const FSlateNoResource None;
    Made.SetTopShadowBrush(None).SetBottomShadowBrush(None).SetLeftShadowBrush(None).SetRightShadowBrush(None);
    return Made;
  }();
  return Style;
}

const FScrollBarStyle& BarStyle() {
  static const FScrollBarStyle Style = [] {
    FScrollBarStyle Made;
    const FSlateNoResource None;
    const FSlateColorBrush Thumb(FCyberlaneUiStyle::Get().CLineStrong);
    Made.SetVerticalBackgroundImage(None).SetVerticalTopSlotImage(None).SetVerticalBottomSlotImage(None);
    Made.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDraggedThumbImage(Thumb);
    return Made;
  }();
  return Style;
}
}  // namespace CyberlaneScroll

void SCyberlaneScroll::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  OnUserScrolled = InArgs._OnUserScrolled;
  ChildSlot[SAssignNew(Box, SScrollBox)
                .Style(&CyberlaneScroll::BoxStyle())
                .ScrollBarStyle(&CyberlaneScroll::BarStyle())
                .ScrollBarThickness(FVector2D(CyberlaneScroll::BarWidth, CyberlaneScroll::BarWidth))
                .ScrollBarPadding(FMargin(0.f))
                // Contained: the wheel ends here even at the box's end. Else the engine lets it through once the box cannot scroll further.
                .ConsumeMouseWheel(InArgs._IsContained ? EConsumeMouseWheel::Always : EConsumeMouseWheel::WhenScrollingPossible)
                .AllowOverscroll(EAllowOverscroll::No)
                .AnimateWheelScrolling(false)
                .ScrollBarRightClickDragAllowed(false)
                // The engine tells this for the wheel, the thumb and touch, and not for the calls below.
                .OnUserScrolled(FOnUserScrolled::CreateLambda([this](float Offset) { OnUserScrolled.ExecuteIfBound(Offset); })) +
            SScrollBox::Slot()[InArgs._Content.Widget]];
}

void SCyberlaneScroll::SetContent(const TSharedRef<SWidget>& InContent) {
  const float Offset = Box->GetScrollOffset();
  Box->ClearChildren();
  Box->AddSlot()[InContent];
  // The box clamps the offset to the new content at its next layout.
  Box->SetScrollOffset(Offset);
}

float SCyberlaneScroll::GetScrollOffset() const {
  return Box->GetScrollOffset();
}

float SCyberlaneScroll::GetScrollOffsetOfEnd() const {
  return Box->GetScrollOffsetOfEnd();
}

void SCyberlaneScroll::SetScrollOffset(float Offset) {
  Box->SetScrollOffset(Offset);
}

void SCyberlaneScroll::ScrollToTop() {
  Box->ScrollToStart();
}

void SCyberlaneScroll::ScrollToEnd() {
  Box->ScrollToEnd();
}

bool SCyberlaneScroll::IsAtEnd(float Slack) const {
  return Box->GetScrollOffset() >= Box->GetScrollOffsetOfEnd() - Slack;
}

void SCyberlaneScroll::ScrollIntoView(const TSharedRef<SWidget>& Descendant) {
  Box->ScrollDescendantIntoView(Descendant, false, EDescendantScrollDestination::IntoView);
}
