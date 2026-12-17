// A recharge source of a Program: tile, name and value on one line, price and steps where it has a step, and the
// button that removes it.
// Design: docs/unreal/modules/ui/shop.md, section RowRecharge.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawRechargeSection), ui/shop-drawers.css (.recharge-row).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowRecharge {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    constexpr float NameGap = 6.f, RemoveGap = 2.f;
    FShopRowOptions Options;
    Options.bSub = true;
    Options.Padding = FMargin(4.f, 1.f);
    BeginRow(E, Options);
    ConstructRow(
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
            SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(E.Vh(16.f, 1.7f, 19.f)).Frame(EShopIconFrame::Sub)] +
        // Name and value share one line; the name may wrap, the value never shrinks.
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, NameGap, 0.f)[
                SAssignNew(Name, SShopLabel).Font(NameFont()).ColorAndOpacity(Style.CInk).AutoWrapText(true)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(Value, SShopLabel).Font(Style.Text(E.Vw(9.5f, 0.65f, 10.5f), 550)).ColorAndOpacity(FShopPalette::Get().SubText)]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SAssignNew(Stepping, SBox)[
                SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Gap(), 0.f)[SAssignNew(Price, SShopPrice).Env(InEnv)] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Steps, SShopStepPair).Env(InEnv).IsSub(true)]]] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(RemoveGap + 4.f, 0.f, 0.f, 0.f)[
            SAssignNew(Remove, SShopStepButton)
                .Env(InEnv)
                .Glyph(EShopStepGlyph::Remove)
                .IsSub(true)
                .Width(E.Vw(20.f, 1.45f, 24.f))
                .OnStep_Lambda([this] { SendChoice(RemoveId); })]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Value->Show(Row.sub);
    // Price and steps only for a source that has a step.
    const bool bSteps = Row.up.exists || Row.down.exists;
    Stepping->SetVisibility(bSteps ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (bSteps) {
      Price->Set(Row);
      Steps->Set(Row, true);
    }
    bRemovable = !Row.choices.empty();
    Remove->SetVisibility(bRemovable ? EVisibility::Visible : EVisibility::Collapsed);
    if (bRemovable) {
      const cl::view::RowChoice& Choice = Row.choices[0];
      if (RemoveId != Choice.id) RemoveId.assign(Choice.id);
      bRemoveEnabled = Choice.enabled;
      Remove->SetChoice(Choice);
    }
    bStepDown = Row.down.exists;
  }
  // On the keyboard `-` on a source without a step down removes it.
  virtual void OnMinusKey() override {
    if (bStepDown) {
      SShopRow::OnMinusKey();
    } else if (bRemovable && bRemoveEnabled) {
      SendChoice(RemoveId);
    }
  }
  virtual void SetPopAbove(bool bAbove) override {
    Steps->SetPopAbove(bAbove);
    Remove->SetPopAbove(bAbove);
  }

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Value;
  TSharedPtr<SBox> Stepping;
  TSharedPtr<SShopPrice> Price;
  TSharedPtr<SShopStepPair> Steps;
  TSharedPtr<SShopStepButton> Remove;
  std::string RemoveId;
  bool bRemovable = false;
  bool bRemoveEnabled = false;
  bool bStepDown = false;
};
}  // namespace RowRecharge

TSharedRef<SShopRow> ShopRows::MakeRechargeSource(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowRecharge::SRow, &Env);
}
