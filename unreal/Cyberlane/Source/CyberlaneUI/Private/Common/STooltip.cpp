// The interface's one tooltip. Design: docs/unreal/modules/ui/tokens.md, section STooltip.
// Browser reference: game/virtualPointer.ts:80-90 (the wait), ui/menu.css:193-207 (the box and its place).
#include "STooltip.h"

#include "CyberlaneScreenRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Types/ISlateMetaData.h"
#include "UiBrushes.h"
#include "UiText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneTooltip {
// The box's place by the pointer: `left: 15px; top: 23px`, mirrored as `right: 24px` and `bottom: 27px` inside the
// cursor's 19 x 24 px box, which makes the right edge 5 px left of the pointer and the bottom edge 3 px above it.
constexpr double Right = 15.;
constexpr double Below = 23.;
constexpr double Left = 5.;
constexpr double Above = 3.;
constexpr float MaxWidth = 240.f;
constexpr float MaxWidthVw = 36.f;
constexpr float Border = 1.f;
constexpr int32 Layer = 100;

/** A widget's tooltip text, kept on the widget. */
class FTipText : public ISlateMetaData {
public:
  SLATE_METADATA_TYPE(FTipText, ISlateMetaData)
  explicit FTipText(const FText& InText) : Text(InText) {}
  FText Text;
};

void SetText(SWidget& Widget, const FText& Text) {
  if (const TSharedPtr<FTipText> Kept = Widget.GetMetaData<FTipText>()) {
    if (!Kept->Text.EqualTo(Text)) {
      Kept->Text = Text;
    }
  } else if (!Text.IsEmpty()) {
    Widget.AddMetadata(MakeShared<FTipText>(Text));
  }
}

FText TextOf(const SWidget& Widget) {
  const TSharedPtr<FTipText> Kept = Widget.GetMetaData<FTipText>();
  return Kept ? Kept->Text : FText::GetEmpty();
}

/** The box: panel fill, strong 1 px border, the padding of the sheet around the text. */
class SBody : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SBody) : _Context(nullptr) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Context = InArgs._Context;
    const FCyberlaneUiStyle& S = *Context->Style;
    ChildSlot[SNew(SBox).Padding(FMargin(S.S2 + Border, S.S1 + Border))[InArgs._Content.Widget]];
  }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
    CyberlaneUiBrushes::Fill({OutDrawElements, LayerId, AllottedGeometry, Opacity}, Context->Style->CPanel);
    CyberlaneUiBrushes::Outline({OutDrawElements, LayerId + 1, AllottedGeometry, Opacity}, Border, Context->Style->CLineStrong);
    return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
  }

  const FCyberlaneUiContext* Context = nullptr;
};
}  // namespace CyberlaneTooltip

void SCyberlaneTooltip::Construct(const FArguments& InArgs) {
  check(InArgs._Context && InArgs._Context->Style);
  Context = InArgs._Context;
  const FCyberlaneUiStyle& S = *Context->Style;
  SetVisibility(EVisibility::HitTestInvisible);
  // `white-space: pre-line`: the text's own line breaks are kept, long lines wrap.
  ChildSlot[SNew(CyberlaneTooltip::SBody).Context(Context).Visibility(EVisibility::Collapsed)
                [SAssignNew(Label, STextBlock).Font(S.Text(S.TSmall)).ColorAndOpacity(S.CInk).LineHeightPercentage(CyberlaneUiText::LineHeight()).AutoWrapText(false)]];
}

void SCyberlaneTooltip::ShowAt(const FText& Text, FVector2D InPointer) {
  if (Text.IsEmpty()) {
    Hide();
    return;
  }
  const FCyberlaneUiStyle& S = *Context->Style;
  const float MaxBox = FMath::Min(CyberlaneTooltip::MaxWidth, Context->Scale.Vw(CyberlaneTooltip::MaxWidthVw));
  const float MaxText = FMath::Max(1.f, MaxBox - 2.f * (S.S2 + CyberlaneTooltip::Border));
  Label->SetWrapTextAt(MaxText);
  Label->SetText(Text);
  // `width: max-content` under a `max-width`: a text that has to wrap leaves the box at its full width.
  Label->SetMinDesiredWidth(CyberlaneUiBrushes::TextSize(Text, S.Text(S.TSmall)).X > MaxText ? MaxText : 0.f);
  Pointer = InPointer;
  bShown = true;
  ChildSlot.GetWidget()->SetVisibility(EVisibility::HitTestInvisible);
  Invalidate(EInvalidateWidgetReason::Layout);
}

void SCyberlaneTooltip::Hide() {
  if (bShown) {
    bShown = false;
    ChildSlot.GetWidget()->SetVisibility(EVisibility::Collapsed);
  }
}

void SCyberlaneTooltip::Follow() {
  if (!FSlateApplication::IsInitialized()) {
    return;
  }
  FSlateApplication& Slate = FSlateApplication::Get();
  const FVector2D Cursor = Slate.GetCursorPos();
  // The nearest widget with a text, from the one under the pointer upwards.
  TSharedPtr<SWidget> Target;
  const FWidgetPath Under = Slate.LocateWindowUnderMouse(Cursor, Slate.GetInteractiveTopLevelWindows(), true);
  for (int32 Index = Under.Widgets.Num() - 1; Under.IsValid() && Index >= 0 && !Target; --Index) {
    const TSharedRef<SWidget>& Widget = Under.Widgets[Index].Widget;
    if (!CyberlaneTooltip::TextOf(*Widget).IsEmpty()) {
      Target = Widget;
    }
  }
  const FVector2D Local = GetCachedGeometry().AbsoluteToLocal(Cursor);
  const double Now = Slate.GetCurrentTime();
  if (Target != RestingOn.Pin()) {
    // Another element (or none): the wait starts anew and the box hides at once.
    RestingOn = Target;
    RestingSince = Now;
    Hide();
    return;
  }
  if (!Target) {
    return;
  }
  if (bShown) {
    // The box goes with the pointer; its text is the one taken when the wait ended.
    if (Pointer != Local) {
      Pointer = Local;
      Invalidate(EInvalidateWidgetReason::Layout);
    }
  } else if (Now - RestingSince >= Context->Style->TooltipDelay) {
    ShowAt(CyberlaneTooltip::TextOf(*Target), Local);
  }
}

void SCyberlaneTooltip::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const {
  const TSharedRef<SWidget> Body = ChildSlot.GetWidget();
  if (!bShown || !ArrangedChildren.Accepts(Body->GetVisibility())) {
    return;
  }
  const FVector2D View(AllottedGeometry.GetLocalSize());
  const FVector2D Size(Body->GetDesiredSize());
  // Right of and below the pointer; in the right half to its left, in the lower half above it.
  const double X = Pointer.X > View.X * 0.5 ? Pointer.X - CyberlaneTooltip::Left - Size.X : Pointer.X + CyberlaneTooltip::Right;
  const double Y = Pointer.Y > View.Y * 0.5 ? Pointer.Y - CyberlaneTooltip::Above - Size.Y : Pointer.Y + CyberlaneTooltip::Below;
  ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Body, FVector2f(Size), FSlateLayoutTransform(FVector2f(FMath::RoundToDouble(X), FMath::RoundToDouble(Y)))));
}

CYBERLANE_REGISTER(Screen, Tooltip) {
  FCyberlaneScreenEntry Entry;
  Entry.Layer = CyberlaneTooltip::Layer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(SCyberlaneTooltip).Context(&Context); };
  // Wherever the interface shows a screen, an element of it may carry a tooltip.
  Entry.Shown = [](const cl::view::Frame&) { return true; };
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext&) { static_cast<SCyberlaneTooltip&>(Screen).Follow(); };
  Registry.Add(TEXT("Tooltip"), MoveTemp(Entry));
}
