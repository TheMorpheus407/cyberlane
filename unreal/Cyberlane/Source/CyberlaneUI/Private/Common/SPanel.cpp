// The interface's passive pieces. Design: docs/unreal/modules/ui/tokens.md, section SPanel.
// Browser reference: ui/components.css:10-37, 134-145, 162-163.
#include "SPanel.h"

#include "UiBrushes.h"
#include "UiText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlanePanel {
constexpr int32 LabelWeight = 700;
constexpr float HeadHeight = 28.f;
constexpr float HeadMark = 6.f;
constexpr float RowHeight = 32.f;
constexpr float ChosenBar = 2.f;
constexpr float NoteLine = 2.f;
constexpr int32 AlertWeight = 600;
constexpr float BarHeight = 14.f;
constexpr float BarTrackingEm = 0.04f;

/** The text style of a kind's own text. */
FSlateFontInfo KindFont(const FCyberlaneUiStyle& S, ECyberlanePanelKind Kind) {
  return S.Text(S.TSmall, Kind == ECyberlanePanelKind::Alert ? AlertWeight : 400);
}

FLinearColor KindInk(const FCyberlaneUiStyle& S, ECyberlanePanelKind Kind) {
  switch (Kind) {
    case ECyberlanePanelKind::Note:
      return S.CInk2;
    case ECyberlanePanelKind::Alert:
      return S.CBad;
    default:
      return S.CInk;
  }
}

FMargin KindPadding(const FCyberlaneUiStyle& S, ECyberlanePanelKind Kind) {
  switch (Kind) {
    case ECyberlanePanelKind::Card:
      return FMargin(S.S3);
    case ECyberlanePanelKind::Note:
      // The 2 px line, then 8 px.
      return FMargin(NoteLine + S.S2, 0.f, 0.f, 0.f);
    case ECyberlanePanelKind::Alert:
      return FMargin(S.S3, S.S2);
    default:
      // Panel and frame: the 1 px border is part of the box, as with `box-sizing: border-box`.
      return FMargin(1.f);
  }
}

TSharedRef<STextBlock> Label(const FCyberlaneUiContext& Context, const FText& Text) {
  const FCyberlaneUiStyle& S = *Context.Style;
  return SNew(STextBlock).Font(S.Label()).ColorAndOpacity(S.CInk3).Text(CyberlaneUiText::Upper(Text));
}

TSharedRef<STextBlock> Small(const FCyberlaneUiContext& Context, const FText& Text) {
  const FCyberlaneUiStyle& S = *Context.Style;
  return SNew(STextBlock).Font(S.Text(S.TSmall)).ColorAndOpacity(FSlateColor::UseForeground()).LineHeightPercentage(CyberlaneUiText::LineHeight()).Text(Text);
}

TSharedRef<SWidget> Body(const FCyberlaneUiContext& Context, const TSharedRef<SWidget>& Content) {
  return SNew(SBox).Padding(Context.Style->S3)[Content];
}
}  // namespace CyberlanePanel

// ---- the surround -----------------------------------------------------------------------------------------------------

void SCyberlanePanel::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  Kind = InArgs._Kind;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  ChildSlot[SAssignNew(Box, SBox).Padding(CyberlanePanel::KindPadding(*Context->Style, Kind))];
  if (InArgs._Content.Widget != SNullWidget::NullWidget) {
    SetContent(InArgs._Content.Widget);
  } else {
    SetText(InArgs._Text);
  }
}

void SCyberlanePanel::SetText(const FText& InText) {
  if (TextBlock && Text.EqualTo(InText)) {
    return;
  }
  Text = InText;
  if (!TextBlock) {
    const FCyberlaneUiStyle& S = *Context->Style;
    Box->SetContent(SAssignNew(TextBlock, STextBlock).Font(CyberlanePanel::KindFont(S, Kind)).ColorAndOpacity(FSlateColor::UseForeground()).LineHeightPercentage(CyberlaneUiText::LineHeight()).AutoWrapText(true));
  }
  TextBlock->SetText(Text);
}

void SCyberlanePanel::SetContent(const TSharedRef<SWidget>& InContent) {
  TextBlock.Reset();
  Box->SetContent(InContent);
}

int32 SCyberlanePanel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                               int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  using namespace CyberlaneUiBrushes;
  const FCyberlaneUiStyle& S = *Context->Style;
  const FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  int32 Layer = LayerId;
  switch (Kind) {
    case ECyberlanePanelKind::Panel:
      Layer = CutPanel(Paint, S.CPanel, S.CLine);
      break;
    case ECyberlanePanelKind::Frame:
      Layer = CutPanel(Paint, S.CPanelGlass, S.CLine);
      break;
    case ECyberlanePanelKind::Card:
      Fill(Paint, S.CPanel);
      Layer = Outline({OutDrawElements, LayerId + 1, AllottedGeometry, Paint.Opacity}, 1.f, S.CLineStrong);
      break;
    case ECyberlanePanelKind::Note:
      Layer = FillRect(Paint, FVector2D::ZeroVector, FVector2D(CyberlanePanel::NoteLine, AllottedGeometry.GetLocalSize().Y), S.CLineStrong);
      break;
    case ECyberlanePanelKind::Alert:
      Fill(Paint, S.CBadWash);
      Layer = Outline({OutDrawElements, LayerId + 1, AllottedGeometry, Paint.Opacity}, 1.f, S.CBadLineAlert);
      break;
  }
  // The content's text inherits the kind's ink. A panel's content is not clipped to the cut corner: the corner is
  // 10 px of the border's own room, and a diagonal clip would cost a stencil pass per panel; a
  // screen whose content could reach into the corner keeps it out by its padding, as every panel of the sheets does.
  const FWidgetStyle ContentStyle = FWidgetStyle(InWidgetStyle).SetForegroundColor(CyberlanePanel::KindInk(S, Kind));
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Layer + 1, ContentStyle, bParentEnabled);
}

// ---- the head -----------------------------------------------------------------------------------------------------------

void SCyberlanePanelHead::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  const FCyberlaneUiStyle& S = *Context->Style;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  // Left padding, the 6 px mark (painted), the gap, then the title and what follows it, each a gap apart.
  ChildSlot[SNew(SBox).MinDesiredHeight(CyberlanePanel::HeadHeight).Padding(FMargin(S.S3 + CyberlanePanel::HeadMark + S.S2, 0.f, S.S3, 0.f))
                [SNew(SHorizontalBox) +
                 SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Title, STextBlock)
                                                                              .Font(S.Text(S.TMicro, CyberlanePanel::LabelWeight, S.TrackLabel))
                                                                              .ColorAndOpacity(S.CInk2)
                                                                              .Text(CyberlaneUiText::Upper(InArgs._Text))] +
                 SHorizontalBox::Slot().FillWidth(1.f).HAlign(InArgs._ContentAlign).VAlign(VAlign_Center).Padding(FMargin(S.S2, 0.f, 0.f, 0.f))[InArgs._Content.Widget]]];
}

void SCyberlanePanelHead::SetText(const FText& InText) {
  const FText Upper = CyberlaneUiText::Upper(InText);
  if (!Title->GetText().EqualTo(Upper)) {
    Title->SetText(Upper);
  }
}

int32 SCyberlanePanelHead::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                   int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  using namespace CyberlaneUiBrushes;
  const FCyberlaneUiStyle& S = *Context->Style;
  const FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const FVector2D Size(AllottedGeometry.GetLocalSize());
  Outline(Paint, 1.f, S.CLine, ESides::Bottom);
  // The mark is centred in the row above the hairline.
  FillRect(Paint, FVector2D(S.S3, FMath::RoundToDouble((Size.Y - 1. - CyberlanePanel::HeadMark) * 0.5)), FVector2D(CyberlanePanel::HeadMark, CyberlanePanel::HeadMark),
           S.CAccent);
  const FWidgetStyle ContentStyle = FWidgetStyle(InWidgetStyle).SetForegroundColor(S.CInk2);
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, ContentStyle, bParentEnabled);
}

// ---- the row ------------------------------------------------------------------------------------------------------------

void SCyberlaneRow::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  bFirst = InArgs._IsFirst;
  bChosen = InArgs._IsChosen;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  ChildSlot[SNew(SBox).MinDesiredHeight(CyberlanePanel::RowHeight).Padding(FMargin(Context->Style->S2, 0.f)).VAlign(VAlign_Center)[InArgs._Content.Widget]];
}

void SCyberlaneRow::SetIsFirst(bool bInIsFirst) {
  if (bFirst != bInIsFirst) {
    bFirst = bInIsFirst;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneRow::SetIsChosen(bool bInIsChosen) {
  if (bChosen != bInIsChosen) {
    bChosen = bInIsChosen;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

int32 SCyberlaneRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                             int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  using namespace CyberlaneUiBrushes;
  const FCyberlaneUiStyle& S = *Context->Style;
  const FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  if (bChosen) {
    Fill(Paint, S.CAccentWash);
    // `box-shadow: inset 2px 0 0`: inside the left edge, over the wash.
    FillRect({OutDrawElements, LayerId + 1, AllottedGeometry, Paint.Opacity}, FVector2D::ZeroVector, FVector2D(CyberlanePanel::ChosenBar, AllottedGeometry.GetLocalSize().Y),
             S.CAccent);
  }
  if (!bFirst) {
    Outline({OutDrawElements, LayerId + 1, AllottedGeometry, Paint.Opacity}, 1.f, S.CLine, ESides::Top);
  }
  return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

// ---- the bar ------------------------------------------------------------------------------------------------------------

void SCyberlaneBar::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  Fraction = FMath::Clamp(InArgs._Fraction, 0.f, 1.f);
  FillColour = InArgs._FillColour;
  SetVisibility(EVisibility::HitTestInvisible);
  SetText(InArgs._Text);
}

void SCyberlaneBar::SetFraction(float InFraction) {
  const float Clamped = FMath::Clamp(InFraction, 0.f, 1.f);
  if (Fraction != Clamped) {
    Fraction = Clamped;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneBar::SetFillColour(const FLinearColor& InFillColour) {
  if (FillColour != InFillColour) {
    FillColour = InFillColour;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneBar::SetText(const FText& InText) {
  if (Text.EqualTo(InText) && !TextSize.IsZero()) {
    return;
  }
  Text = InText;
  const FCyberlaneUiStyle& S = *Context->Style;
  TextSize = Text.IsEmpty() ? FVector2D::ZeroVector : CyberlaneUiBrushes::TextSize(Text, S.Text(S.TMicro, CyberlanePanel::LabelWeight, CyberlanePanel::BarTrackingEm));
  Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SCyberlaneBar::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  return FVector2D(TextSize.X + 2. * Context->Style->S2, CyberlanePanel::BarHeight);
}

int32 SCyberlaneBar::OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/, FSlateWindowElementList& OutDrawElements,
                             int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const {
  using namespace CyberlaneUiBrushes;
  const FCyberlaneUiStyle& S = *Context->Style;
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const FVector2D Size(AllottedGeometry.GetLocalSize());
  // The fill and the text lie inside the 1 px border (the browser's padding box).
  const FVector2D Inner = Size - FVector2D(2., 2.);
  Fill({OutDrawElements, LayerId, AllottedGeometry, Opacity}, S.CVoid);
  FillRect({OutDrawElements, LayerId + 1, AllottedGeometry, Opacity}, FVector2D(1., 1.), FVector2D(Inner.X * Fraction, Inner.Y), FillColour);
  Outline({OutDrawElements, LayerId + 2, AllottedGeometry, Opacity}, 1.f, S.CLine);
  if (Text.IsEmpty()) {
    return LayerId + 2;
  }
  const FSlateFontInfo Font = S.Text(S.TMicro, CyberlanePanel::LabelWeight, CyberlanePanel::BarTrackingEm);
  const FVector2D At((Size - TextSize) * 0.5);
  // `text-shadow: 0 0 2px void, 0 1px 0 void`: the hard one below, and the soft one as a ring of four half-strength copies.
  FLinearColor Soft = S.CVoid;
  Soft.A *= 0.5f;
  const FPaint Shadow{OutDrawElements, LayerId + 3, AllottedGeometry, Opacity};
  for (const FVector2D& Offset : {FVector2D(-1., 0.), FVector2D(1., 0.), FVector2D(0., -1.), FVector2D(0., 1.)}) {
    CyberlaneUiBrushes::Text(Shadow, At + Offset, Text, Font, Soft);
  }
  CyberlaneUiBrushes::Text(Shadow, At + FVector2D(0., 1.), Text, Font, S.CVoid);
  return CyberlaneUiBrushes::Text({OutDrawElements, LayerId + 4, AllottedGeometry, Opacity}, At, Text, Font, FLinearColor::White);
}
