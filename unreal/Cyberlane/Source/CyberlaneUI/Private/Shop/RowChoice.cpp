// A row of an add list (an effect or a recharge source to add): tile, name, the value it starts with, price, one
// buy button.
// Design: docs/unreal/modules/ui/shop.md, section RowChoice.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (the add lists), ui/shop-drawers.css (.add-choice-row).
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowChoice {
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
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SAssignNew(Buy, SShopStepButton).Env(InEnv).Glyph(EShopStepGlyph::Plus).IsSub(true).OnStep_Lambda([this] { SendStep(true); })]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    Price->Set(Row);
    Buy->Set(Row.up, Key(), false);
  }
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Second;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepButton> Buy;
};
}  // namespace RowChoice

TSharedRef<SShopRow> ShopRows::MakeChoice(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowChoice::SRow, &Env);
}
