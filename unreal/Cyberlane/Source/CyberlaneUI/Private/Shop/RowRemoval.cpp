// Taking a block out of a Program: tile, "Remove <block>", the refund, and a − that carries the removal.
// Design: docs/unreal/modules/ui/shop.md, section RowRemoval.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (the removal rows of drawEquippedRow), ui/shop-drawers.css (.remove-row).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowRemoval {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    FShopRowOptions Options;
    Options.bSub = true;
    BeginRow(E, Options);
    Name = MakeName();
    Second = MakeSecondLine();
    ConstructRow(
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
            SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(E.Vh(16.f, 1.7f, 19.f)).Frame(EShopIconFrame::Sub)] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[MakeIdent(Name.ToSharedRef(), Second.ToSharedRef())] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(PriceBox, SBox)[SAssignNew(Price, SShopPrice).Env(InEnv)]] +
        // The + has nothing further to do; the − removes and does not repeat.
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv).IsSub(true)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    // A price only for a removal that costs.
    PriceBox->SetVisibility(Row.price.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    Price->Set(Row);
    Steps->Set(Row, false);
  }
  virtual void SetPopAbove(bool bAbove) override { Steps->SetPopAbove(bAbove); }

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Second;
  TSharedPtr<SBox> PriceBox;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
};
}  // namespace RowRemoval

TSharedRef<SShopRow> ShopRows::MakeRemoval(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowRemoval::SRow, &Env);
}
