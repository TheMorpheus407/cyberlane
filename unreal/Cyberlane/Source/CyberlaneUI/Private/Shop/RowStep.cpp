// A parameter or a scaling part of a Program: tile, name, the readout, price, − and +.
// Design: docs/unreal/modules/ui/shop.md, section RowStep.cpp.
// Browser reference: packages/client/src/shop/sheetEffectRows.ts (drawStepPairRow), ui/shop-drawers.css (.sub-row, .scaling-row).
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowStep {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, bool bScaling) {
    FShopEnv& E = *InEnv;
    FShopRowOptions Options;
    Options.bSub = true;
    BeginRow(E, Options);
    Name = MakeName();
    // A scaling part's name is in the accent colour.
    if (bScaling) Name->SetColorAndOpacity(E.Style().CAccent);
    Readout = MakeSecondLine();
    ConstructRow(
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
            SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(E.Vh(16.f, 1.7f, 19.f)).Frame(EShopIconFrame::Sub)] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[MakeIdent(Name.ToSharedRef(), Readout.ToSharedRef())] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv).IsSub(true)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Readout->Show(Row.sub);
    Readout->ShowTip(Row.tip);
    Price->Set(Row);
    Steps->Set(Row, true);
  }
  virtual void SetPopAbove(bool bAbove) override { Steps->SetPopAbove(bAbove); }

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Readout;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
};
}  // namespace RowStep

TSharedRef<SShopRow> ShopRows::MakeStepRow(FShopEnv& Env, const cl::view::ShopRow& Row) {
  return SNew(RowStep::SRow, &Env, Row.scaling);
}
