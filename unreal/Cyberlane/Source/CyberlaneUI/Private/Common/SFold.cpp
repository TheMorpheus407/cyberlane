// A fold with a summary row. Design: docs/unreal/modules/ui/tokens.md, section SFold.
// Browser reference: ui/components.css:148-156.
#include "SFold.h"

#include "SControl.h"
#include "UiBrushes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace CyberlaneFold {
constexpr double ChevronSide = 7.;
constexpr double ChevronLine = 2.;
constexpr double ChevronShift = 2.;

/** The summary row: the caller's content, and the chevron painted at the right end. Line is the chevron's colour. */
class SSummary : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SSummary) : _Context(nullptr), _IsFocusable(true) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(bool, IsFocusable)
  SLATE_EVENT(FSimpleDelegate, OnToggled)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    OnToggled = InArgs._OnToggled;
    ConstructControl(InArgs._Context, InArgs._IsFocusable);
    // `margin-left: auto` on the chevron: the content takes the row, the chevron's room follows after the gap.
    ChildSlot[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[InArgs._Content.Widget] +
              SHorizontalBox::Slot().AutoWidth().Padding(FMargin(Style().S2, 0.f, 0.f, 0.f))[SNew(SBox).WidthOverride(ChevronSide)]];
  }

  void SetOpen(bool bInOpen) {
    bOpen = bInOpen;
    Invalidate(EInvalidateWidgetReason::Paint);
  }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override {
    const FCyberlaneUiStyle& S = Style();
    return {FLinearColor::Transparent, State.bEnabled && State.bHovered ? S.CInk : S.CInk2, State.bEnabled ? S.CInk : S.CInk3};
  }
  virtual void OnActivated() override { OnToggled.ExecuteIfBound(); }
  virtual bool ShiftsWhenPressed() const override { return false; }

  // The browser's chevron is a 7 px square with a 2 px right and bottom border, turned 45° (closed: the corner points
  // down, moved up 2 px) or 225° (open: points up, moved down 2 px). Drawn here as the two bars of that corner,
  // turned about the square's centre.
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& /*State*/) const override {
    const FVector2D Size(Paint.Geometry.GetLocalSize());
    const FVector2D Centre(Size.X - ChevronSide * 0.5, Size.Y * 0.5 + (bOpen ? ChevronShift : -ChevronShift));
    const double Turn = FMath::DegreesToRadians(bOpen ? 225. : 45.);
    const double Cos = FMath::Cos(Turn), Sin = FMath::Sin(Turn);
    const double H = ChevronSide * 0.5;
    const auto Turned = [&](double X, double Y) { return Centre + FVector2D(X * Cos - Y * Sin, X * Sin + Y * Cos); };
    // The centre lines of the right and bottom sides in the square's own axes, drawn as antialiased 2 px lines
    // (a turned polygon of plain triangles would show its steps).
    const double Mid = H - ChevronLine * 0.5;
    FLinearColor Tint = Tone.Line;
    Tint.A *= Paint.Opacity;
    // Each side as its own straight line, over the full side so that the two cover the corner's square together.
    for (const auto& Side : {MakeTuple(Turned(Mid, -H), Turned(Mid, H)), MakeTuple(Turned(-H, Mid), Turned(H, Mid))}) {
      TArray<FVector2f> Line;
      Line.Reserve(2);
      Line.Add(FVector2f(Side.Get<0>()));
      Line.Add(FVector2f(Side.Get<1>()));
      FSlateDrawElement::MakeLines(Paint.Out, Paint.Layer, Paint.Geometry.ToPaintGeometry(), MoveTemp(Line), ESlateDrawEffect::None, Tint, true, ChevronLine);
    }
    return Paint.Layer;
  }

  bool bOpen = false;
  FSimpleDelegate OnToggled;
};
}  // namespace CyberlaneFold

void SCyberlaneFold::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  bOpen = InArgs._IsOpen;
  OnOpenChanged = InArgs._OnOpenChanged;
  TSharedPtr<CyberlaneFold::SSummary> Summary;
  ChildSlot[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SAssignNew(Summary, CyberlaneFold::SSummary)
                                                                        .Context(Context)
                                                                        .IsFocusable(InArgs._IsFocusable)
                                                                        .OnToggled(FSimpleDelegate::CreateSP(this, &SCyberlaneFold::Toggle))[InArgs._Summary.Widget]] +
            SVerticalBox::Slot().AutoHeight()[SAssignNew(ContentBox, SBox).Visibility(bOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)[InArgs._Content.Widget]]];
  Summary->SetOpen(bOpen);
  SummaryRow = Summary;
}

void SCyberlaneFold::Toggle() {
  SetIsOpen(!bOpen);
}

void SCyberlaneFold::SetIsOpen(bool bInIsOpen) {
  if (bOpen == bInIsOpen) {
    return;
  }
  bOpen = bInIsOpen;
  StaticCastSharedPtr<CyberlaneFold::SSummary>(SummaryRow)->SetOpen(bOpen);
  ContentBox->SetVisibility(bOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  // The listener may drop the fold (a screen that rebuilds on the change).
  const TSharedRef<SWidget> Keep = AsShared();
  OnOpenChanged.ExecuteIfBound(bOpen);
}

void SCyberlaneFold::TakeFocus() {
  SummaryRow->TakeFocus();
}
