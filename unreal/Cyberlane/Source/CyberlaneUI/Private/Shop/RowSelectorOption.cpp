// One choice in an open selector tray: tile, name, summary, the price's delta, and the button that takes it.
// Design: docs/unreal/modules/ui/shop.md, section RowSelectorOption.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawSelectorOption), ui/shop-drawers.css (.selector-option).
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowSelectorOption {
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
            SAssignNew(Take, SShopStepButton).Env(InEnv).Glyph(EShopStepGlyph::Check).IsSub(true).OnStep_Lambda([this] { SendStep(true); })]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    Price->Set(Row);
    // A switch that pays back is taken with the return arrow on the minus look; any other with the check mark.
    Take->SetGlyph(Row.priceLook == cl::view::ShopRow::PriceLook::Refund ? EShopStepGlyph::Back : EShopStepGlyph::Check);
    Take->Set(Row.up, Key(), false);
  }
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Second;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepButton> Take;
};
}  // namespace RowSelectorOption

TSharedRef<SShopRow> ShopRows::MakeSelectorOption(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowSelectorOption::SRow, &Env);
}
