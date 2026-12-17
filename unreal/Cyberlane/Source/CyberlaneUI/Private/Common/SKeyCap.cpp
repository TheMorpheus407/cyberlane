// A key's label in a cap. Design: docs/unreal/modules/ui/tokens.md, section SKeyCap.
// Browser reference: ui/components.css:127-131 (`.ui-key`), ui/keys.css:10-12 (`button.key-bind`),
// game/guide/firstCastGuide.css:45-51 and firstProgramGuide.css:20-26 (`kbd` inside a guide).
#include "SKeyCap.h"

#include "UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneKeyCap {
constexpr float InlineSide = 16.f;
constexpr float InlinePadding = 3.f;
// Paddings stand inside the 1 px border.
constexpr float Border = 1.f;
constexpr int32 CapWeight = 800;
// `font-size: .85em` of the guide's line; the cap's side is in em of that smaller size.
constexpr float GuideTextShare = 0.85f;
constexpr float ButtonMinWidth = 64.f;
constexpr float ButtonTrackingEm = 0.02f;
}  // namespace CyberlaneKeyCap

void SCyberlaneKeyCap::Construct(const FArguments& InArgs) {
  Variant = InArgs._Variant;
  GuideSideEm = InArgs._GuideSideEm;
  GuideTextPx = InArgs._GuideTextPx;
  bWaiting = InArgs._IsWaitingForKey;
  Label = InArgs._Label;
  WaitingText = InArgs._WaitingText;
  OnClicked = InArgs._OnClicked;
  const bool bButton = Variant == ECyberlaneKeyCapVariant::Button;
  ConstructControl(InArgs._Context, bButton);
  if (!bButton) {
    // A cap in a text is no control: the pointer goes through it, and it shows no hand.
    SetVisibility(EVisibility::HitTestInvisible);
    SetCursor(EMouseCursor::Default);
  }
  ChildSlot[SAssignNew(Box, SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SAssignNew(LabelBlock, STextBlock).ColorAndOpacity(FSlateColor::UseForeground())]];
  Relayout();
}

void SCyberlaneKeyCap::Relayout() {
  const FCyberlaneUiStyle& Tokens = Style();
  switch (Variant) {
    case ECyberlaneKeyCapVariant::Guide: {
      const float TextPx = GuideTextPx * CyberlaneKeyCap::GuideTextShare;
      const float Side = GuideSideEm * TextPx;
      Box->SetMinDesiredWidth(Side);
      Box->SetHeightOverride(Side);
      Box->SetPadding(FMargin(CyberlaneKeyCap::InlinePadding + CyberlaneKeyCap::Border, 0.f));
      LabelBlock->SetFont(Tokens.Text(TextPx, CyberlaneKeyCap::CapWeight));
      break;
    }
    case ECyberlaneKeyCapVariant::Button:
      // `height: 24px` of `.key-bind` under the base button's `min-height: var(--h-control)`: the browser's button
      // is 30 px high. The text is the cap's (micro, 800) with the button's tracking.
      Box->SetMinDesiredWidth(CyberlaneKeyCap::ButtonMinWidth);
      Box->SetHeightOverride(Tokens.HControl);
      Box->SetPadding(FMargin(Tokens.S2 + CyberlaneKeyCap::Border, 0.f));
      LabelBlock->SetFont(Tokens.Text(Tokens.TMicro, CyberlaneKeyCap::CapWeight, CyberlaneKeyCap::ButtonTrackingEm));
      break;
    case ECyberlaneKeyCapVariant::Inline:
    default:
      Box->SetMinDesiredWidth(CyberlaneKeyCap::InlineSide);
      Box->SetHeightOverride(CyberlaneKeyCap::InlineSide);
      Box->SetPadding(FMargin(CyberlaneKeyCap::InlinePadding + CyberlaneKeyCap::Border, 0.f));
      LabelBlock->SetFont(Tokens.Text(Tokens.TMicro, CyberlaneKeyCap::CapWeight));
      break;
  }
  LabelBlock->SetText(bWaiting && Variant == ECyberlaneKeyCapVariant::Button ? WaitingText : Label);
}

void SCyberlaneKeyCap::SetLabel(const FText& InLabel) {
  if (Label.EqualTo(InLabel)) {
    return;
  }
  Label = InLabel;
  Relayout();
}

void SCyberlaneKeyCap::SetGuideTextPx(float InGuideTextPx) {
  if (GuideTextPx == InGuideTextPx) {
    return;
  }
  GuideTextPx = InGuideTextPx;
  Relayout();
}

void SCyberlaneKeyCap::SetIsWaitingForKey(bool bInIsWaitingForKey) {
  if (bWaiting == bInIsWaitingForKey) {
    return;
  }
  bWaiting = bInIsWaitingForKey;
  Relayout();
  Restyle();
}

// Inline and guide caps have one look. The key list's button is `button.key-bind.ui-key` (menu/keyPanel.ts:22): the
// cap's look at rest (void fill, strong line), and the base button's rules where they outweigh a class: under the
// pointer the hover fill with the strong line (also while it waits), pressed the panel fill, disabled the bare
// outline. Its own `:focus-visible` and `.is-waiting` rules give the accent border; waiting, the accent text, which
// it keeps when disabled (`.key-bind.is-waiting` outweighs `button:disabled`).
FCyberlaneControlTone SCyberlaneKeyCap::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  if (Variant == ECyberlaneKeyCapVariant::Inline) return {S.CVoid, S.CLineStrong, S.CInk};
  if (Variant == ECyberlaneKeyCapVariant::Guide) return {S.CVoid, S.CAccentDim, S.CAccent};
  if (!State.bEnabled) return {FLinearColor::Transparent, bWaiting ? S.CAccent : S.CLine, bWaiting ? S.CAccent : S.CInk3};
  const FLinearColor Ink = bWaiting ? S.CAccent : S.CInk;
  if (State.bPressed) return {S.CPanel, State.bHovered ? S.CLineStrong : bWaiting || State.bFocusRing ? S.CAccent : S.CLineStrong, Ink};
  if (State.bHovered) return {S.CHover, S.CLineStrong, Ink};
  return {S.CVoid, bWaiting || State.bFocusRing ? S.CAccent : S.CLineStrong, Ink};
}

void SCyberlaneKeyCap::OnActivated() {
  OnClicked.ExecuteIfBound();
}
