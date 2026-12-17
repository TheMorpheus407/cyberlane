// A Program or passive on offer in a drawer: image, name, facts, price, one buy button.
// Design: docs/unreal/modules/ui/shop.md, section RowStarter.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawStarterChoiceRow), ui/shop-drawers.css (.picker-row).
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowStarter {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    BeginRow(E, FShopRowOptions());
    Name = MakeName();
    Second = MakeSecondLine();
    ConstructRow(
        SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
                SAssignNew(Art, SShopIcon).Context(E.Ui).Size(E.Vh(22.f, 2.5f, 28.f)).Frame(EShopIconFrame::Art)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[MakeIdent(Name.ToSharedRef(), Second.ToSharedRef())] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(Buy, SShopStepButton).Env(InEnv).Glyph(EShopStepGlyph::Plus).OnStep_Lambda([this] { SendStep(true); })]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Art->Show(Row.icon, Row.iconTint);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    Price->Set(Row);
    Buy->Set(Row.up, Key(), false);
  }

  TSharedPtr<SShopIcon> Art;
  TSharedPtr<SShopLabel> Name, Second;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepButton> Buy;
};
}  // namespace RowStarter

TSharedRef<SShopRow> ShopRows::MakeStarter(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowStarter::SRow, &Env);
}
