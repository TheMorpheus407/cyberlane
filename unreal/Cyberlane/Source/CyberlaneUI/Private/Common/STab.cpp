// A tab of a row of tabs. Design: docs/unreal/modules/ui/tokens.md, section STab.
// Browser reference: ui/components.css:115-120 over the rules of `button` (40-51).
#include "STab.h"

#include "UiBrushes.h"
#include "UiText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneTab {
constexpr int32 Weight = 700;
constexpr float TrackingEm = 0.08f;
constexpr float LineHeight = 2.f;
}  // namespace CyberlaneTab

void SCyberlaneTab::Construct(const FArguments& InArgs) {
  bCurrent = InArgs._IsCurrent;
  OnClicked = InArgs._OnClicked;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);
  const FCyberlaneUiStyle& Tokens = Style();
  ChildSlot[SNew(SBox)
                .MinDesiredHeight(Tokens.HControl)
                .Padding(FMargin(Tokens.S3, 0.f))
                .HAlign(HAlign_Center)
                .VAlign(VAlign_Center)[SAssignNew(Label, STextBlock)
                                           .Font(Tokens.Text(Tokens.TSmall, CyberlaneTab::Weight, CyberlaneTab::TrackingEm))
                                           .ColorAndOpacity(FSlateColor::UseForeground())
                                           .Text(CyberlaneUiText::Upper(InArgs._Text))]];
}

void SCyberlaneTab::SetText(const FText& InText) {
  const FText Upper = CyberlaneUiText::Upper(InText);
  if (!Label->GetText().EqualTo(Upper)) {
    Label->SetText(Upper);
  }
}

void SCyberlaneTab::SetIsCurrent(bool bInIsCurrent) {
  if (bCurrent == bInIsCurrent) {
    return;
  }
  bCurrent = bInIsCurrent;
  Restyle();
}

// The states as the browser's cascade resolves them. `Line` is the 2 px line under the tab.
// - `.ui-tab:hover:not(:disabled)` outweighs every other rule that touches fill, ink or the line: under the pointer a
//   tab is raised with the strong line, also the current one and also while pressed.
// - `.ui-tab.on` outweighs `button:disabled`: a disabled current tab keeps ink and accent line.
// - `button:disabled` gives a disabled tab the hairline colour for its line; `button:active` gives a tab pressed by
//   key (not hovered) the panel fill.
FCyberlaneControlTone SCyberlaneTab::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  const FLinearColor None = FLinearColor::Transparent;
  if (!State.bEnabled) {
    return bCurrent ? FCyberlaneControlTone{None, S.CAccent, S.CInk} : FCyberlaneControlTone{None, S.CLine, S.CInk3};
  }
  if (State.bHovered) {
    return {S.CRaised, S.CLineStrong, S.CInk};
  }
  const FLinearColor Fill = State.bPressed ? S.CPanel : None;
  return bCurrent ? FCyberlaneControlTone{Fill, S.CAccent, S.CInk} : FCyberlaneControlTone{Fill, None, S.CInk2};
}

int32 SCyberlaneTab::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& /*State*/) const {
  CyberlaneUiBrushes::Fill(Paint, Tone.Fill);
  return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, CyberlaneTab::LineHeight, Tone.Line,
                                     CyberlaneUiBrushes::ESides::Bottom);
}

void SCyberlaneTab::OnActivated() {
  OnClicked.ExecuteIfBound();
}
