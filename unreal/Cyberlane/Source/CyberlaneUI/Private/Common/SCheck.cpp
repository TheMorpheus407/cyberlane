// The interface's checkbox with its label. Design: docs/unreal/modules/ui/tokens.md, section SCheck.
// Browser reference: ui/components.css:87-92; the label beside it ui/menu.css:138 (`.menu-setting`: gap 8 px, centred).
#include "SCheck.h"

#include "UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneCheck {
constexpr float Side = 14.f;
constexpr float Border = 1.f;
// `box-shadow: inset 0 0 0 2px var(--c-bg)` lies inside the border: the ring ends 3 px from the edge.
constexpr float Ring = 2.f;
}  // namespace CyberlaneCheck

void SCyberlaneCheck::Construct(const FArguments& InArgs) {
  bChecked = InArgs._IsChecked;
  OnCheckChanged = InArgs._OnCheckChanged;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);
  const FCyberlaneUiStyle& Tokens = Style();
  // The box is painted by PaintFace at the left; the content keeps its room and holds the label right of it.
  ChildSlot[SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(CyberlaneCheck::Side).HeightOverride(CyberlaneCheck::Side)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(LabelBlock, STextBlock)
                                                                         .Font(Tokens.Text(Tokens.TSmall))
                                                                         .ColorAndOpacity(FSlateColor::UseForeground())
                                                                         .Margin(FMargin(Tokens.S2, 0.f, 0.f, 0.f))]];
  SetLabel(InArgs._Label);
}

void SCyberlaneCheck::SetIsChecked(bool bInIsChecked) {
  if (bChecked == bInIsChecked) {
    return;
  }
  bChecked = bInIsChecked;
  Restyle();
}

void SCyberlaneCheck::SetLabel(const FText& InLabel) {
  if (!LabelBlock->GetText().EqualTo(InLabel)) {
    LabelBlock->SetText(InLabel);
  }
  LabelBlock->SetVisibility(InLabel.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

// Fill is the box's ground, Line its border, Ink the label's colour. In the browser's cascade the checkbox rules
// stand after the field rules with equal weight: a checked box keeps its accent border under the pointer, a
// disabled one takes the hairline and keeps its centre; neither hover nor focus changes an unchecked box.
FCyberlaneControlTone SCyberlaneCheck::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  const FLinearColor Border = !State.bEnabled ? S.CLine : bChecked ? S.CAccent : S.CLineStrong;
  return {S.CBg, Border, S.CInk};
}

int32 SCyberlaneCheck::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& /*State*/) const {
  using namespace CyberlaneUiBrushes;
  const FVector2D Size(Paint.Geometry.GetLocalSize());
  const FVector2D Side(CyberlaneCheck::Side, CyberlaneCheck::Side);
  const FVector2D Corner(0., FMath::RoundToDouble((Size.Y - Side.Y) * 0.5));
  FGeometry BoxGeometry;
  const FPaint Box = Inset(Paint, Corner, Side, BoxGeometry);
  Fill(Box, Tone.Line);
  const double Inner = CyberlaneCheck::Border;
  FillRect({Box.Out, Box.Layer + 1, Box.Geometry, Box.Opacity}, FVector2D(Inner, Inner), Side - FVector2D(2 * Inner, 2 * Inner), Tone.Fill);
  if (bChecked) {
    const double Centre = CyberlaneCheck::Border + CyberlaneCheck::Ring;
    FillRect({Box.Out, Box.Layer + 2, Box.Geometry, Box.Opacity}, FVector2D(Centre, Centre), Side - FVector2D(2 * Centre, 2 * Centre), Style().CAccent);
  }
  return Paint.Layer + 2;
}

// `input:focus { outline: none }` stands after the shared `:focus-visible` outline with equal weight: the browser's
// checkbox shows no ring. The game has no other mark of where the keyboard is, so the box gets the sheet's ring
// (2 px at 1 px) around the whole control.
FCyberlaneFocusRing SCyberlaneCheck::FocusRing() const {
  return {2.f, 1.f};
}

void SCyberlaneCheck::OnActivated() {
  bChecked = !bChecked;
  Restyle();
  OnCheckChanged.ExecuteIfBound(bChecked);
}
