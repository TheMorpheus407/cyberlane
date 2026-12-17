// A body stat: icon, name, level and pips, now and next, price, − and +.
// Design: docs/unreal/modules/ui/shop.md, section RowStat.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (drawStatRow), ui/shop.css (.stat-row).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowStat {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    const bool bLow = E.IsLow();
    const float ValuePx = E.Vw(11.f, 0.82f, 14.f);
    constexpr float ArrowShare = 0.86f, ColumnGap = 5.f, NowLeast = 38.f, NextLeast = 42.f;
    ValueFont = Style.Text(ValuePx, 650);
    const FString Arrowhead = TEXT("→");
    const FSlateFontInfo ArrowFont = Style.Text(ValuePx * ArrowShare);
    const float ColumnWidth = (E.Vw(92.f, 7.6f, 132.f) - 2.f * ColumnGap - static_cast<float>(ShopPaint::Measure(Arrowhead, ArrowFont).X)) * 0.5f;
    FShopRowOptions Options;
    if (bLow) Options.Padding = FMargin(5.f, 1.f);
    BeginRow(E, Options);
    Name = MakeName();
    Hint = SShopLabel::Line(Style.Text(bLow ? 8.f : E.Vw(8.5f, 0.58f, 10.f), 550), FShopPalette::Get().StatHint);
    Hint->CollapseWhenEmpty(true);
    ConstructRow(
        SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
                SAssignNew(Icon, SShopIcon).Context(E.Ui).Size(bLow ? 19.f : E.Vh(20.f, 2.65f, 29.f)).Frame(EShopIconFrame::Stat)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Name.ToSharedRef()] +
                SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[
                    SNew(SHorizontalBox) +
                    SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)[
                        SAssignNew(Level, SShopLabel).Font(Style.Text(E.Vw(9.5f, 0.68f, 11.f))).ColorAndOpacity(Style.CInk2)] +
                    SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Pips, SShopPips).Env(InEnv)]] +
                SVerticalBox::Slot().AutoHeight()[Hint.ToSharedRef()]] +
            // Now, the arrow, next: the first and third column share the block's width.
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f, E.Vw(4.f, 0.65f, 12.f) + Gap(), 0.f)[
                // Both value columns have the same least width (their share of the block), so the arrows of all rows
                // stand in one line; a value wider than its column widens its row's block, as it overflowed in the browser.
                SNew(SHorizontalBox) +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[
                    SNew(SBox).MinDesiredWidth(FMath::Max(NowLeast, ColumnWidth)).HAlign(HAlign_Right)[
                        SAssignNew(Now, SShopLabel).Font(Style.Text(ValuePx, 750)).ColorAndOpacity(Style.CInk)]] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(ColumnGap, 0.f)[
                    SAssignNew(Arrow, STextBlock).Text(FText::FromString(Arrowhead)).Font(ArrowFont).ColorAndOpacity(Style.CInk3)] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[
                    SNew(SBox).MinDesiredWidth(FMath::Max(NextLeast, ColumnWidth))[SAssignNew(Next, SShopLabel).Font(ValueFont).ColorAndOpacity(Style.TerminalBlue)]]] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    const FCyberlaneUiStyle& Style = Env().Style();
    Icon->Show(Row.icon);
    Name->Show(Row.name);
    Name->ShowTip(Row.tip);
    Level->Show(Row.level);
    Pips->Set(Row.pips);
    Hint->Show(Row.sub);
    Now->Show(Row.now);
    Next->Show(Row.next);
    // Without a step up the arrow goes and the view's `Max` stands small in its place.
    if (const bool bMax = !Row.up.exists; bMax != bShownMax || !bStyled) {
      bShownMax = bMax;
      bStyled = true;
      constexpr float MaxPx = 10.5f, MaxTracking = 0.06f;
      // Hidden, not collapsed: `Max` stands where the arrow and the next value stood.
      Arrow->SetVisibility(bMax ? EVisibility::Hidden : EVisibility::HitTestInvisible);
      Next->SetFont(bMax ? Style.Text(MaxPx, 400, MaxTracking) : ValueFont);
      Next->SetColorAndOpacity(bMax ? Style.CInk3 : Style.TerminalBlue);
      Next->SetTransformPolicy(bMax ? ETextTransformPolicy::ToUpper : ETextTransformPolicy::None);
    }
    Price->Set(Row);
    Steps->Set(Row, true);
  }
  virtual void SetPopAbove(bool bAbove) override { Steps->SetPopAbove(bAbove); }

  TSharedPtr<SShopIcon> Icon;
  TSharedPtr<SShopLabel> Name, Level, Hint, Now, Next;
  TSharedPtr<STextBlock> Arrow;
  TSharedPtr<SShopPips> Pips;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
  FSlateFontInfo ValueFont;
  bool bShownMax = false;
  bool bStyled = false;
};
}  // namespace RowStat

TSharedRef<SShopRow> ShopRows::MakeStat(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowStat::SRow, &Env);
}
