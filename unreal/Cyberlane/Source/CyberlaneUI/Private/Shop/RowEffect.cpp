// The header of an effect block: tile, name and chevron, the summary (which may wrap), price, − and +. A click
// opens the block.
// Design: docs/unreal/modules/ui/shop.md, section RowEffect.cpp.
// Browser reference: packages/client/src/shop/sheetEffectRows.ts (drawEffectBlock), ui/shop-drawers.css (.effect-head).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowEffect {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    constexpr float PartGap = 5.f, SummaryLineHeight = 1.2f;
    FShopRowOptions Options;
    Options.bSub = true;
    Options.bClickToggles = true;
    BeginRow(E, Options);
    Name = MakeName();
    Summary = SShopLabel::Wrapped(SecondLineFont(), FShopPalette::Get().SubText, SummaryLineHeight);
    Summary->CollapseWhenEmpty(true);
    ConstructRow(
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
            SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(E.Vh(16.f, 1.7f, 19.f)).Frame(EShopIconFrame::Sub)] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
            SNew(SVerticalBox) +
            SVerticalBox::Slot().AutoHeight()[
                SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[Name.ToSharedRef()] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Chevron, SShopChevron).Context(E.Ui)]] +
            SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[Summary.ToSharedRef()]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(PriceBox, SBox)[SAssignNew(Price, SShopPrice).Env(InEnv)]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv).IsSub(true)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Chevron->SetIsOpen(Row.expanded);
    Summary->Show(Row.sub);
    // The price column only where the effect has a step up.
    PriceBox->SetVisibility(Row.up.exists ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
    Price->Set(Row);
    Steps->Set(Row, true);
  }
  virtual void SetPopAbove(bool bAbove) override { Steps->SetPopAbove(bAbove); }

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopChevron> Chevron;
  TSharedPtr<SShopLabel> Name, Summary;
  TSharedPtr<SBox> PriceBox;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
};
}  // namespace RowEffect

TSharedRef<SShopRow> ShopRows::MakeEffect(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowEffect::SRow, &Env);
}
