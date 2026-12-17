// An equipped Program (with its key cap) or passive (without): image, name and chevron, level, pips and summary,
// price, − and +. A click opens its drawer.
// Design: docs/unreal/modules/ui/shop.md, section RowEquipped.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (drawEquippedRow), ui/shop.css (.prog-row).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowEquipped {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    constexpr float PartGap = 5.f;
    FShopRowOptions Options;
    Options.bClickToggles = true;
    BeginRow(E, Options);
    Name = MakeName();
    ConstructRow(
        SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(CapBox, SBox).Padding(FMargin(0.f, 0.f, Gap(), 0.f))[MakeKeyCap(Hotkey)]] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
                SAssignNew(Art, SShopIcon).Context(E.Ui).Size(E.Vh(24.f, 2.8f, 32.f)).Frame(EShopIconFrame::Art)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                SNew(SVerticalBox) +
                SVerticalBox::Slot().AutoHeight()[
                    SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[Name.ToSharedRef()] +
                    SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Chevron, SShopChevron).Context(E.Ui)]] +
                SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[
                    SNew(SHorizontalBox) +
                    SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[
                        SAssignNew(Level, SShopLabel).Font(Style.Text(E.Vw(9.5f, 0.68f, 11.f))).ColorAndOpacity(Style.CInk2)] +
                    SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[SAssignNew(Pips, SShopPips).Env(InEnv)] +
                    SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                        SAssignNew(Summary, SShopLabel)
                            .Font(Style.Text(E.Vw(9.5f, 0.66f, 11.f)))
                            .ColorAndOpacity(Style.CInk3)
                            .OverflowPolicy(ETextOverflowPolicy::Ellipsis)]]] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    // A passive has no key: its cap is not drawn.
    CapBox->SetVisibility(Row.hotkey.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    Hotkey->Show(Row.hotkey);
    Art->Show(Row.icon, Row.iconTint);
    Name->Show(Row.name);
    Chevron->SetIsOpen(Row.expanded);
    Level->Show(Row.level);
    Pips->Set(Row.pips);
    Summary->Show(Row.sub);
    Price->Set(Row);
    Steps->Set(Row, true);
  }
  virtual void SetPopAbove(bool bAbove) override { Steps->SetPopAbove(bAbove); }

  TSharedPtr<SBox> CapBox;
  TSharedPtr<SShopIcon> Art;
  TSharedPtr<SShopChevron> Chevron;
  TSharedPtr<SShopLabel> Hotkey, Name, Level, Summary;
  TSharedPtr<SShopPips> Pips;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
};
}  // namespace RowEquipped

TSharedRef<SShopRow> ShopRows::MakeEquipped(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowEquipped::SRow, &Env);
}
