// The interface's drop-down. Design: docs/unreal/modules/ui/tokens.md, section SSelect.
// Browser reference: ui/components.css:79-84 over the field rules (70-78). The open list was the system's in the
// browser; its look here is the sheet's free part (rows of 30 px on the panel fill, hover fill, strong 1 px border).
#include "SSelect.h"

#include "UiBrushes.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace CyberlaneSelect {
// `padding-right: 26px`; the arrow: 10 x 5 px, its right corner 8 px from the right inner edge.
constexpr float ArrowRoom = 26.f;
constexpr double ArrowWidth = 10.;
constexpr double ArrowHeight = 5.;
constexpr double ArrowRight = 8.;
constexpr float Border = 1.f;

/** One option of the open list. Marked: the keyboard's mark, shown as hover. */
class SOption : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SOption) : _Context(nullptr) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  SLATE_EVENT(FSimpleDelegate, OnChosen)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    OnChosen = InArgs._OnChosen;
    // The focus stays on the select's box.
    ConstructControl(InArgs._Context, false);
    const FCyberlaneUiStyle& S = Style();
    ChildSlot[SNew(SBox).MinDesiredHeight(S.HControl).Padding(FMargin(S.S2, 0.f)).VAlign(VAlign_Center)
                  [SNew(STextBlock).Font(S.Text(S.TSmall)).ColorAndOpacity(FSlateColor::UseForeground()).Text(InArgs._Text)]];
  }

  void SetMarked(bool bInMarked) {
    if (bMarked != bInMarked) {
      bMarked = bInMarked;
      Restyle();
    }
  }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override {
    const FCyberlaneUiStyle& S = Style();
    return {State.bHovered || bMarked ? S.CHover : S.CPanel, FLinearColor::Transparent, S.CInk};
  }
  virtual void OnActivated() override { OnChosen.ExecuteIfBound(); }
  virtual bool ShiftsWhenPressed() const override { return false; }

  bool bMarked = false;
  FSimpleDelegate OnChosen;
};

/** The open list's surround. */
class SList : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SList) : _Context(nullptr), _MinWidth(0.f) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(float, MinWidth)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    Context = InArgs._Context;
    ChildSlot[SNew(SBox).MinDesiredWidth(InArgs._MinWidth).Padding(Border)[InArgs._Content.Widget]];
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
}  // namespace CyberlaneSelect

void SCyberlaneSelect::Construct(const FArguments& InArgs) {
  Options = InArgs._Options;
  SelectedIndex = Options.IsValidIndex(InArgs._SelectedIndex) ? InArgs._SelectedIndex : INDEX_NONE;
  OnSelectionChanged = InArgs._OnSelectionChanged;
  ConstructControl(InArgs._Context, InArgs._IsFocusable);
  const FCyberlaneUiStyle& S = Style();
  ChildSlot[SAssignNew(Anchor, SMenuAnchor)
                .Placement(MenuPlacement_ComboBox)
                .ShowMenuBackground(false)
                .OnGetMenuContent(this, &SCyberlaneSelect::MakeList)
                .OnMenuOpenChanged(this, &SCyberlaneSelect::HandleOpenChanged)
                    [SNew(SBox).MinDesiredHeight(S.HControl).Padding(FMargin(S.S2 + CyberlaneSelect::Border, 0.f, CyberlaneSelect::ArrowRoom + CyberlaneSelect::Border, 0.f)).VAlign(VAlign_Center)
                         [SAssignNew(Caption, STextBlock).Font(S.Text(S.TSmall)).ColorAndOpacity(FSlateColor::UseForeground())]]];
  Caption->SetText(Options.IsValidIndex(SelectedIndex) ? Options[SelectedIndex] : FText::GetEmpty());
}

void SCyberlaneSelect::SetOptions(const TArray<FText>& InOptions) {
  bool bSame = Options.Num() == InOptions.Num();
  for (int32 Index = 0; bSame && Index < Options.Num(); ++Index) {
    bSame = Options[Index].EqualTo(InOptions[Index]);
  }
  if (bSame) {
    return;
  }
  SetIsOpen(false);
  Options = InOptions;
  if (!Options.IsValidIndex(SelectedIndex)) {
    SelectedIndex = INDEX_NONE;
  }
  Caption->SetText(Options.IsValidIndex(SelectedIndex) ? Options[SelectedIndex] : FText::GetEmpty());
}

void SCyberlaneSelect::SetSelectedIndex(int32 InSelectedIndex) {
  const int32 Index = Options.IsValidIndex(InSelectedIndex) ? InSelectedIndex : INDEX_NONE;
  if (SelectedIndex == Index) {
    return;
  }
  SelectedIndex = Index;
  Caption->SetText(Index == INDEX_NONE ? FText::GetEmpty() : Options[Index]);
}

bool SCyberlaneSelect::IsOpen() const {
  return Anchor->IsOpen();
}

void SCyberlaneSelect::SetIsOpen(bool bInIsOpen) {
  if (Anchor->IsOpen() != bInIsOpen) {
    // The list is not given the focus: the box keeps it and moves the mark.
    Anchor->SetIsOpen(bInIsOpen, false);
  }
}

TSharedRef<SWidget> SCyberlaneSelect::MakeList() {
  const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
  Rows.Reset(Options.Num());
  for (int32 Index = 0; Index < Options.Num(); ++Index) {
    TSharedPtr<CyberlaneSelect::SOption> Row;
    List->AddSlot().AutoHeight()[SAssignNew(Row, CyberlaneSelect::SOption)
                                     .Context(&Ui())
                                     .Text(Options[Index])
                                     .OnChosen(FSimpleDelegate::CreateSP(this, &SCyberlaneSelect::Choose, Index))];
    Rows.Add(Row);
  }
  Marked = INDEX_NONE;
  Mark(SelectedIndex);
  return SNew(CyberlaneSelect::SList).Context(&Ui()).MinWidth(GetCachedGeometry().GetLocalSize().X)[List];
}

void SCyberlaneSelect::HandleOpenChanged(bool bNowOpen) {
  if (!bNowOpen) {
    Rows.Reset();
    Marked = INDEX_NONE;
  }
}

void SCyberlaneSelect::Mark(int32 Index) {
  if (Rows.IsValidIndex(Marked)) {
    StaticCastSharedPtr<CyberlaneSelect::SOption>(Rows[Marked])->SetMarked(false);
  }
  Marked = Rows.IsValidIndex(Index) ? Index : INDEX_NONE;
  if (Rows.IsValidIndex(Marked)) {
    StaticCastSharedPtr<CyberlaneSelect::SOption>(Rows[Marked])->SetMarked(true);
  }
}

void SCyberlaneSelect::Choose(int32 Index) {
  // The listener may drop the select (a screen that rebuilds on the change).
  const TSharedRef<SWidget> Keep = AsShared();
  SetIsOpen(false);
  if (!Options.IsValidIndex(Index) || Index == SelectedIndex) {
    return;
  }
  SelectedIndex = Index;
  Caption->SetText(Options[Index]);
  OnSelectionChanged.ExecuteIfBound(Index);
}

void SCyberlaneSelect::OnActivated() {
  SetIsOpen(!IsOpen());
}

bool SCyberlaneSelect::OnControlKey(const FKey& Key) {
  const int32 Step = Key == EKeys::Down ? 1 : Key == EKeys::Up ? -1 : 0;
  if (IsOpen()) {
    if (Step != 0) {
      Mark(FMath::Clamp((Marked == INDEX_NONE ? (Step > 0 ? -1 : Options.Num()) : Marked) + Step, 0, Options.Num() - 1));
      return true;
    }
    if (Key == EKeys::Enter || Key == EKeys::SpaceBar) {
      Choose(Marked);
      return true;
    }
    if (Key == EKeys::Escape) {
      SetIsOpen(false);
      return true;
    }
    return false;
  }
  if (Step != 0 && Options.Num() > 0) {
    Choose(FMath::Clamp((SelectedIndex == INDEX_NONE ? (Step > 0 ? -1 : Options.Num()) : SelectedIndex) + Step, 0, Options.Num() - 1));
    return true;
  }
  return false;
}

// The field's states: under the pointer the strong line outweighs the focus's accent (`input:hover:not(:disabled)`
// against `select:focus`).
FCyberlaneControlTone SCyberlaneSelect::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& S = Style();
  if (!State.bEnabled) return {FLinearColor::Transparent, S.CLine, S.CInk2};
  if (State.bHovered) return {S.CBg, S.CLineStrong, S.CInk};
  return {S.CBg, State.bFocused ? S.CAccent : S.CLine, S.CInk};
}

int32 SCyberlaneSelect::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  const int32 Layer = SCyberlaneControl::PaintFace(Paint, Tone, State);
  // `select:disabled { background: transparent }` takes the arrow away with the fill: it is a background image.
  if (!State.bEnabled) {
    return Layer;
  }
  const FVector2D Size(Paint.Geometry.GetLocalSize());
  // The arrow: (R - 18, y), (R - 8, y), (R - 13, y + 5), R the right inner edge, y = centre - 2.5.
  const double R = Size.X - CyberlaneSelect::Border;
  const double Y = Size.Y * 0.5 - CyberlaneSelect::ArrowHeight * 0.5;
  const FVector2D Arrow[] = {{R - CyberlaneSelect::ArrowRight - CyberlaneSelect::ArrowWidth, Y},
                             {R - CyberlaneSelect::ArrowRight, Y},
                             {R - CyberlaneSelect::ArrowRight - CyberlaneSelect::ArrowWidth * 0.5, Y + CyberlaneSelect::ArrowHeight}};
  return CyberlaneUiBrushes::Polygon({Paint.Out, Layer + 1, Paint.Geometry, Paint.Opacity}, Arrow, Style().CInk2);
}
