// An empty Program slot: key cap, the dashed socket, "Empty slot", the cheapest starter's price, and a + that opens
// the starter drawer.
// Design: docs/unreal/modules/ui/shop.md, section RowEmptySlot.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (drawEmptySlotRow), ui/shop.css (.prog-row.empty).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowEmptySlot {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    const float Socket = E.Vw(26.f, 1.9f, 34.f);
    constexpr float PlusPx = 15.f;
    FShopBoxLook Dashed;
    Dashed.Border = FShopPalette::Get().Line;
    Dashed.bDashedBorder = true;
    Dashed.Round(4.f);
    FShopRowOptions Options;
    Options.bClickToggles = true;
    BeginRow(E, Options);
    Name = MakeName(true);
    Second = MakeSecondLine();
    ConstructRow(
        SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[MakeKeyCap(Hotkey, true)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
                SNew(SBox).WidthOverride(Socket).HeightOverride(Socket)[
                    SNew(SShopBox).Look(Dashed).HAlign(HAlign_Center).VAlign(VAlign_Center)[
                        SNew(STextBlock).Text(FText::FromString(TEXT("+"))).Font(Style.Text(PlusPx, 700)).ColorAndOpacity(Style.CInk3)]]] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[MakeIdent(Name.ToSharedRef(), Second.ToSharedRef())] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
            // The − is always off; the + opens the drawer, also under a lock.
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv).OnPlus_Lambda([this] { SendToggle(); })]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Hotkey->Show(Row.hotkey);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    Price->Set(Row);
    Steps->Set(Row, false, true);
  }
  // The + of an empty slot opens its drawer; there is nothing to step.
  virtual void OnPlusKey() override {
    if (!IsExpanded()) SendToggle();
  }
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopLabel> Hotkey, Name, Second;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
};
}  // namespace RowEmptySlot

TSharedRef<SShopRow> ShopRows::MakeEmptySlot(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowEmptySlot::SRow, &Env);
}
