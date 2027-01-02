// The interface's button. Design: docs/unreal/modules/ui/tokens.md, section SButton.
// Browser reference: ui/components.css:40-67.
#include "SButton.h"

#include "UiBrushes.h"
#include "UiText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneButton {
// `button.small { font-size: 11px }`: a size the style has no token for.
constexpr float SmallTextPx = 11.f;
constexpr int32 Weight = 600;
constexpr float TrackingEm = 0.02f;
constexpr int32 PrimaryWeight = 800;
constexpr float PrimaryTrackingEm = 0.06f;
}  // namespace CyberlaneButton

void SCyberlaneButton::Construct(const FArguments& InArgs) {
  Text = InArgs._Text;
  Variant = InArgs._Variant;
  bSmall = InArgs._IsSmall;
  OnClicked = InArgs._OnClicked;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);

  TSharedRef<SWidget> Content = InArgs._Content.Widget;
  if (Content == SNullWidget::NullWidget) {
    Content = SAssignNew(Label, STextBlock).ColorAndOpacity(FSlateColor::UseForeground());
  }
  ChildSlot[SAssignNew(Box, SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Content]];
  Relayout();
}

void SCyberlaneButton::Relayout() {
  const FCyberlaneUiStyle& Tokens = Style();
  Box->SetMinDesiredHeight(bSmall ? Tokens.HControlSm : Tokens.HControl);
  // The padding stands inside the 1 px border (the primary has none).
  const float Border = Variant == ECyberlaneButtonVariant::Primary ? 0.f : 1.f;
  Box->SetPadding(FMargin((bSmall ? Tokens.S2 : Tokens.S3) + Border, 0.f));
  if (Label) {
    const bool bPrimary = Variant == ECyberlaneButtonVariant::Primary;
    const float Px = bSmall ? CyberlaneButton::SmallTextPx : Tokens.TSmall;
    Label->SetFont(bPrimary ? Tokens.Text(Px, CyberlaneButton::PrimaryWeight, CyberlaneButton::PrimaryTrackingEm)
                            : Tokens.Text(Px, CyberlaneButton::Weight, CyberlaneButton::TrackingEm));
    Label->SetText(bPrimary ? CyberlaneUiText::Upper(Text) : Text);
  }
}

void SCyberlaneButton::SetText(const FText& InText) {
  if (Text.IdenticalTo(InText) || Text.EqualTo(InText)) {
    return;
  }
  Text = InText;
  Relayout();
}

void SCyberlaneButton::SetVariant(ECyberlaneButtonVariant InVariant) {
  if (Variant == InVariant) {
    return;
  }
  Variant = InVariant;
  Relayout();
  Restyle();
}

void SCyberlaneButton::SetIsSmall(bool bInIsSmall) {
  if (bSmall == bInIsSmall) {
    return;
  }
  bSmall = bInIsSmall;
  Relayout();
}

// The states as the browser's cascade resolves them (components.css:46-66). Where two rules touch one property the
// more specific wins, and of two equally specific ones the later:
// - base: `:active` stands after `:hover` with equal weight, so a pressed button shows the panel fill.
// - danger and ghost: their `:hover` rules outweigh the base `:active`, so a button pressed under the pointer keeps
//   its hover fill; pressed by key (not hovered) it shows the panel fill.
// - danger and ghost stand after `button:disabled` with equal weight: disabled, they keep their own colours.
FCyberlaneControlTone SCyberlaneButton::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  const FLinearColor None = FLinearColor::Transparent;
  switch (Variant) {
    case ECyberlaneButtonVariant::Primary:
      if (!State.bEnabled) return {S.CRaised, None, S.CInk3};
      if (State.bPressed) return {S.CAccent, None, S.CAccentInk};
      if (State.bHovered) return {S.CAccentHover, None, S.CAccentInk};
      return {S.CAccent, None, S.CAccentInk};
    case ECyberlaneButtonVariant::Danger:
      if (!State.bEnabled) return {None, S.CBadLine, S.CBad};
      if (State.bHovered) return {S.CBadWash, S.CBad, S.CBad};
      if (State.bPressed) return {S.CPanel, S.CBadLine, S.CBad};
      return {None, S.CBadLine, S.CBad};
    case ECyberlaneButtonVariant::Ghost:
      if (!State.bEnabled) return {None, None, S.CInk2};
      if (State.bHovered) return {S.CRaised, S.CLine, S.CInk};
      if (State.bPressed) return {S.CPanel, None, S.CInk2};
      return {None, None, S.CInk2};
    case ECyberlaneButtonVariant::Normal:
    default:
      if (!State.bEnabled) return {None, S.CLine, S.CInk3};
      if (State.bPressed) return {S.CPanel, State.bHovered ? S.CLineStrong : S.CLine, S.CInk};
      if (State.bHovered) return {S.CHover, S.CLineStrong, S.CInk};
      return {S.CRaised, S.CLine, S.CInk};
  }
}

int32 SCyberlaneButton::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  if (Variant == ECyberlaneButtonVariant::Primary) {
    return CyberlaneUiBrushes::PrimaryFill(Paint, Tone.Fill);
  }
  return SCyberlaneControl::PaintFace(Paint, Tone, State);
}

void SCyberlaneButton::OnActivated() {
  OnClicked.ExecuteIfBound();
}
