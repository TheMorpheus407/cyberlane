// An inline chip. Design: docs/unreal/modules/ui/tokens.md, section SChip.
// Browser reference: ui/components.css:123-126.
#include "SChip.h"

#include "UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneChip {
constexpr float Height = 18.f;
constexpr float Padding = 6.f;
// `font-size: 11px`: a size the style has no token for.
constexpr float TextPx = 11.f;
constexpr int32 Weight = 700;
constexpr float TrackingEm = 0.04f;
}  // namespace CyberlaneChip

void SCyberlaneChip::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  const FCyberlaneUiStyle& Tokens = *Context->Style;
  const bool bHasContent = InArgs._Content.Widget != SNullWidget::NullWidget;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  ChildSlot[SNew(SBox)
                .HeightOverride(CyberlaneChip::Height)
                .Padding(FMargin(CyberlaneChip::Padding + 1.f, 0.f))[SNew(SHorizontalBox) +
                                                                SHorizontalBox::Slot()
                                                                    .AutoWidth()
                                                                    .VAlign(VAlign_Center)
                                                                    .Padding(FMargin(0.f, 0.f, bHasContent ? Tokens.S1 : 0.f, 0.f))[InArgs._Content.Widget] +
                                                                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Label, STextBlock)
                                                                                                                             .Font(Tokens.Text(CyberlaneChip::TextPx, CyberlaneChip::Weight, CyberlaneChip::TrackingEm))
                                                                                                                             .ColorAndOpacity(Tokens.CInk2)
                                                                                                                             .Text(InArgs._Text)]]];
}

void SCyberlaneChip::SetText(const FText& InText) {
  if (!Label->GetText().EqualTo(InText)) {
    Label->SetText(InText);
  }
}

int32 SCyberlaneChip::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                              int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const int32 Layer = CyberlaneUiBrushes::Outline({OutDrawElements, LayerId, AllottedGeometry, Opacity}, 1.f, Context->Style->CLineStrong);
  // Content the caller put in (an icon) takes the chip's ink as its foreground colour.
  const FWidgetStyle ContentStyle = FWidgetStyle(InWidgetStyle).SetForegroundColor(Context->Style->CInk2);
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Layer + 1, ContentStyle, bParentEnabled);
}
