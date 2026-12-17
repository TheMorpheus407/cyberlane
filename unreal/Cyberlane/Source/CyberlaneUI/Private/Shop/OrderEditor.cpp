// The left column of the build-order editor: the order's name and figure, the purchase order with its running
// total, the footer with `Undo last`, and the two export buttons. The window around it (the shop's, on a void
// backdrop, with its own top bar and hint line) is ShopWindow.cpp's, which shows this column in the hero's place.
// Design: docs/unreal/modules/ui/shop.md, section OrderEditor.cpp ("Left column").
// Browser reference: packages/client/src/presets/editorView.ts, orderList.ts, ui/presets.css (.preset-order*).
#include "Common/SField.h"
#include "Common/SScroll.h"
#include "Common/SSelect.h"
#include "Common/STooltip.h"
#include "OrderShare.h"
#include "ShopViews.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace OrderEditor {
namespace {
constexpr float ColumnPadding = 12.f;  // --s-3
constexpr float PartGap = 8.f;         // --s-2
constexpr float RowGap = 2.f;
constexpr float SmallPx = 12.f;        // --t-small, the size the row's em columns are measured in
constexpr float IndexWidth = 2.2f * SmallPx;
constexpr float TotalWidth = 3.6f * SmallPx;
constexpr float RemoveSide = 22.f;
constexpr float RemoveGlyphPx = 15.f;
constexpr float RowRadius = 3.f;
constexpr float ProblemLineHeight = 1.35f;
constexpr float EmptyLineHeight = 1.45f;
constexpr int32 NameLength = 40;
// The list counts as scrolled to its end within this distance; a new frame then keeps it at its end.
constexpr float EndSlack = 4.f;

uint32 HashOf(cl::view::Text Value) {
  return FCrc::MemCrc32(Value.data(), static_cast<int32>(Value.size()));
}

FText Own(const TCHAR* Words) {
  return FText::FromString(Words);
}

// `Keep as a second copy`: the default button's colours at the row's own size (at least 20 px high, padding 0 8 px).
FShopButtonLook KeepLook(const FCyberlaneUiStyle& Style) {
  FShopButtonLook Look;
  Look.Normal = {Style.CRaised, Style.CLine, Style.CInk};
  Look.Hovered = {Style.CHover, Style.CLineStrong, Style.CInk};
  Look.Disabled = {FLinearColor::Transparent, Style.CLine, Style.CInk3};
  Look.Selected = Look.Normal;
  Look.Padding = FMargin(8.f, 0.f);
  Look.MinSize = FVector2D(0., 20.);
  Look.Font = Style.Text(SmallPx, 600);
  return Look;
}

// One entry of the order. It is kept by its place in the list and shows whatever entry stands there.
class SEntry final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEntry) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, int32 InIndex) {
    Env = InEnv;
    Index = InIndex;
    const FCyberlaneUiStyle& Style = Env->Style();
    const FSlateFontInfo Small = Style.Text(SmallPx);
    const TSharedRef<SShopLabel> ProblemRef = SShopLabel::Wrapped(Small, Style.CWarn, ProblemLineHeight);
    ProblemRef->CollapseWhenEmpty(true);
    Problem = ProblemRef;
    const TSharedRef<SShopButton> RemoveRef =
        SNew(SShopButton)
            .Context(Env->Ui)
            .Look(ShopParts::GlyphLook(*Env->Ui, RemoveSide, RemoveGlyphPx, Style.CInk3, Style.CBad))
            .Text(Own(TEXT("×")))
            .OnClicked_Lambda([this] { Env->Send(cl::view::OrderRemoveEntry{Index}); });
    CyberlaneTooltip::SetText(*RemoveRef, Own(TEXT("Remove this entry")));
    const TSharedRef<SShopButton> KeepRef =
        SNew(SShopButton).Context(Env->Ui).Look(KeepLook(Style)).Text(Own(TEXT("Keep as a second copy"))).OnClicked_Lambda([this] {
          Env->Send(cl::view::OrderKeepCopy{Index});
        });
    CyberlaneTooltip::SetText(*KeepRef, Own(TEXT("Keep this purchase: the match buys a second copy of the Program")));
    Keep = KeepRef;
    ChildSlot.Padding(FMargin(PartGap, 3.f))[
        SNew(SHorizontalBox) +
        // The entry's number, from 1.
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SNew(SBox).WidthOverride(IndexWidth).HAlign(HAlign_Right)[
                SNew(STextBlock).Text(FText::AsNumber(Index + 1, &FNumberFormattingOptions::DefaultNoGrouping())).Font(Small).ColorAndOpacity(Style.CInk3)]] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(PartGap, 0.f)[
            SNew(SVerticalBox) +
            SVerticalBox::Slot().AutoHeight()[
                SAssignNew(Label, SShopLabel).Font(Style.Text(SmallPx, 650)).ColorAndOpacity(Style.CInk).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
            SVerticalBox::Slot().AutoHeight()[SAssignNew(Detail, SShopLabel).Font(Small).ColorAndOpacity(Style.CInk2).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
            SVerticalBox::Slot().AutoHeight()[ProblemRef] + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 2.f, 0.f, 0.f)[KeepRef]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Cost, SShopLabel).Font(Small).ColorAndOpacity(Style.CGold)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PartGap, 0.f)[
            SNew(SBox).WidthOverride(TotalWidth).HAlign(HAlign_Right)[SAssignNew(Total, SShopLabel).Font(Small).ColorAndOpacity(Style.CInk3)]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RemoveRef]];
    Detail->CollapseWhenEmpty(true);
    Keep->SetVisibility(EVisibility::Collapsed);
  }

  void Show(const cl::view::OrderEntry& Entry) {
    const FCyberlaneUiStyle& Style = Env->Style();
    Label->Show(Entry.label);
    Detail->Show(Entry.detail);
    Problem->Show(Entry.problem);
    Cost->Show(Entry.cost);
    Total->Show(Entry.total);
    // Three looks of the row follow the entry; each is applied when it changes.
    if (const bool bNow = !Entry.problem.empty(); bNow != bProblem || !bShown) {
      bProblem = bNow;
      Cost->SetColorAndOpacity(bProblem ? Style.CInk3 : Style.CGold);
      Invalidate(EInvalidateWidgetReason::Paint);
    }
    if (Entry.furtherCopy != bFurtherCopy || !bShown) {
      bFurtherCopy = Entry.furtherCopy;
      Label->SetColorAndOpacity(bFurtherCopy ? Style.CWarn : Style.CInk);
    }
    if (Entry.waiting != bWaiting || !bShown) {
      bWaiting = Entry.waiting;
      Keep->SetVisibility(bWaiting ? EVisibility::Visible : EVisibility::Collapsed);
    }
    bShown = true;
  }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
    const FShopPalette& P = FShopPalette::Get();
    // The inset fill; a border only for an entry with a problem (warn) or under the pointer (the shop's line).
    const FLinearColor Border = bProblem ? Env->Style().CWarn : IsHovered() ? P.Line : FLinearColor::Transparent;
    ShopPaint::Box({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, ShopPaint::Whole(AllottedGeometry), P.Inset, Border,
                   1.f, RowRadius);
    return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
  }

  FShopEnv* Env = nullptr;
  int32 Index = 0;
  TSharedPtr<SShopLabel> Label, Detail, Problem, Cost, Total;
  TSharedPtr<SShopButton> Keep;
  bool bShown = false;
  bool bProblem = false;
  bool bFurtherCopy = false;
  bool bWaiting = false;
};

class SColumn final : public SShopView {
public:
  SLATE_BEGIN_ARGS(SColumn) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    Env = InEnv;
    const FCyberlaneUiContext* Ui = Env->Ui;
    const FCyberlaneUiStyle& Style = Env->Style();
    const FShopPalette& P = FShopPalette::Get();
    constexpr float TitleTracking = 0.14f;
    FShopBoxLook Column;
    Column.Gradient = &P.PanelBg;
    Column.Border = P.Line;
    Column.Round(4.f);
    FShopBoxLook Foot;
    Foot.TopLine = P.Line;
    const TSharedRef<SShopLabel> EmptyRef = SShopLabel::Wrapped(Style.Text(SmallPx), Style.CInk2, EmptyLineHeight);
    Empty = EmptyRef;
    const FShopButtonLook Link = ShopParts::EditorLinkLook(*Ui);
    const TSharedRef<SShopButton> ExportFile = SNew(SShopButton).Context(Ui).Look(Link).Text(Own(TEXT("Export file"))).OnClicked_Lambda([this] {
      // An empty id names the order as it stands in the editor.
      Env->Send(cl::view::OrderExport{std::string(), true});
    });
    const TSharedRef<SShopButton> CopyText = SNew(SShopButton).Context(Ui).Look(Link).Text(Own(TEXT("Copy as text"))).OnClicked_Lambda([this] {
      Env->Send(cl::view::OrderExport{std::string(), false});
    });
    CyberlaneTooltip::SetText(*ExportFile, Own(TEXT("Save this build order as a file to pass on")));
    CyberlaneTooltip::SetText(*CopyText, Own(TEXT("Copy this build order to the clipboard")));

    ChildSlot[SNew(SShopBox).Look(Column).Padding(FMargin(ColumnPadding))[
        SNew(SVerticalBox) +
        // 1. The order's name.
        SVerticalBox::Slot().AutoHeight()[
            SAssignNew(Name, SCyberlaneField).Context(Ui).MaxLength(NameLength).OnTextChanged_Lambda([this](const FText& Text) {
              Env->Send(cl::view::OrderName{std::string(TCHAR_TO_UTF8(*Text.ToString()))});
            })] +
        // 2. The Operative it is for; the first entry ("Any Operative") carries an empty id.
        SVerticalBox::Slot().AutoHeight().Padding(0.f, PartGap, 0.f, 0.f)[
            SAssignNew(Figure, SCyberlaneSelect).Context(Ui).OnSelectionChanged_Lambda([this](int32 Chosen) {
              if (FigureIds.IsValidIndex(Chosen)) Env->Send(cl::view::OrderFigure{FigureIds[Chosen]});
            })] +
        // 3. The list's title.
        SVerticalBox::Slot().AutoHeight().Padding(0.f, PartGap + 4.f, 0.f, 0.f)[
            SNew(STextBlock)
                .Text(Own(TEXT("Purchase order")))
                .Font(Style.Text(SmallPx, 750, TitleTracking))
                .ColorAndOpacity(Style.CAccent)
                .TransformPolicy(ETextTransformPolicy::ToUpper)] +
        // 4. The purchase order: it takes the rest of the height and scrolls.
        SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, PartGap, 0.f, 0.f)[
            SAssignNew(Scroll, SCyberlaneScroll).Context(Ui).IsContained(true)[
                SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, PartGap)[EmptyRef] + SVerticalBox::Slot().AutoHeight()[SAssignNew(List, SVerticalBox)]]] +
        // 5. The footer: the order's size and worth, and the undo.
        SVerticalBox::Slot().AutoHeight().Padding(0.f, PartGap, 0.f, 0.f)[
            SNew(SShopBox).Look(Foot).Padding(FMargin(0.f, PartGap, 0.f, 0.f))[
                SNew(SHorizontalBox) +
                SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SAssignNew(Footer, SShopLabel).Font(Style.Text(SmallPx, 700)).ColorAndOpacity(Style.CGold)] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PartGap, 0.f, 0.f, 0.f)[
                    SNew(SShopButton).Context(Ui).Look(Link).Text(Own(TEXT("Undo last"))).OnClicked_Lambda([this] { Env->Send(cl::view::OrderUndo{}); })]]] +
        // 6. Passing the order on: two buttons of equal width.
        SVerticalBox::Slot().AutoHeight().Padding(0.f, PartGap, 0.f, 0.f)[
            SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f)[ExportFile] + SHorizontalBox::Slot().FillWidth(1.f).Padding(PartGap, 0.f, 0.f, 0.f)[CopyText]]]];
  }

  virtual void Update(const cl::view::Frame& Frame) override {
    const cl::view::OrderEditor& Order = Frame.orderEditor;
    OrderShare::Follow(*Env->Ui);

    // What the player types stands in the field already; the view's name arrives from outside it (opening, an import).
    if (!Name->HasFieldFocus() && KeptName.Set(Order.name)) Name->SetText(KeptName.Get());

    uint32 FiguresNow = static_cast<uint32>(Order.figures.size());
    int32 Selected = INDEX_NONE;
    for (int32 At = 0; At < static_cast<int32>(Order.figures.size()); ++At) {
      const cl::view::RowChoice& Choice = Order.figures[At];
      FiguresNow = HashCombineFast(FiguresNow, HashCombineFast(HashOf(Choice.id), HashOf(Choice.label)));
      if (Choice.selected) Selected = At;
    }
    if (!bFiguresBuilt || FiguresNow != FiguresBuilt) {
      bFiguresBuilt = true;
      FiguresBuilt = FiguresNow;
      TArray<FText> Labels;
      Labels.Reserve(static_cast<int32>(Order.figures.size()));
      FigureIds.Reset();
      for (const cl::view::RowChoice& Choice : Order.figures) {
        Labels.Add(CyberlaneUiText::Text(Choice.label));
        FigureIds.Emplace(Choice.id);
      }
      Figure->SetOptions(Labels);
    }
    Figure->SetSelectedIndex(Selected);

    // The rows are kept by their place: only the tail grows or shrinks, and a row whose entry reads the same does
    // nothing (300 entries cost 300 x 5 comparisons of bytes per frame).
    const int32 Count = static_cast<int32>(Order.entries.size());
    // Asked before the list changes: a list that stood at its end stays at its end.
    const bool bWasAtEnd = Scroll->IsAtEnd(EndSlack);
    const bool bResized = Count != Rows.Num();
    while (Rows.Num() > Count) {
      List->RemoveSlot(Rows.Last().ToSharedRef());
      Rows.Pop();
    }
    while (Rows.Num() < Count) {
      TSharedPtr<SEntry> Row;
      List->AddSlot().AutoHeight().Padding(0.f, Rows.IsEmpty() ? 0.f : RowGap, 0.f, 0.f)[SAssignNew(Row, SEntry, Env, Rows.Num())];
      Rows.Add(Row);
    }
    for (int32 At = 0; At < Count; ++At) Rows[At]->Show(Order.entries[At]);
    if (bResized && bWasAtEnd) Scroll->ScrollToEnd();

    Empty->Show(Order.emptyText);
    if (const bool bEmpty = Count == 0; bEmpty != bShownEmpty || bResized) {
      bShownEmpty = bEmpty;
      Empty->SetVisibility(bEmpty ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
    }
    Footer->Show(Order.footer);
  }

private:
  FShopEnv* Env = nullptr;
  TSharedPtr<SCyberlaneField> Name;
  TSharedPtr<SCyberlaneSelect> Figure;
  TSharedPtr<SCyberlaneScroll> Scroll;
  TSharedPtr<SVerticalBox> List;
  TSharedPtr<SShopLabel> Empty, Footer;
  TArray<TSharedPtr<SEntry>> Rows;
  /** The figures as the intent names them, in the select's order. */
  TArray<std::string> FigureIds;
  CyberlaneUiText::FKept KeptName;
  uint32 FiguresBuilt = 0;
  bool bFiguresBuilt = false;
  bool bShownEmpty = false;
};
}  // namespace
}  // namespace OrderEditor

TSharedRef<SShopView> ShopViews::MakeOrderColumn(FShopEnv& Env) {
  return SNew(OrderEditor::SColumn, &Env);
}
