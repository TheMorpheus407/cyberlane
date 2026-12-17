// The header of a body stat group: chevron, label, count; a click opens and closes the group.
// Design: docs/unreal/modules/ui/shop.md, section RowGroup.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (drawGroupHeader), ui/shop.css (.group-toggle).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowGroup {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    const FShopPalette& P = FShopPalette::Get();
    const bool bLow = E.IsLow();
    constexpr float LabelTracking = 0.14f, CountPx = 9.5f, PartGap = 5.f;
    FShopRowOptions Options;
    Options.Padding = FMargin(4.f, bLow ? 0.f : 1.f);
    Options.BottomLine = P.LineSoft;
    Options.HoveredBottomLine = P.Line;
    Options.bClickToggles = true;
    BeginRow(E, Options);
    ConstructRow(
        SNew(SBox).MinDesiredHeight(bLow ? 14.f : 16.f).VAlign(VAlign_Center)[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[SAssignNew(Chevron, SShopChevron).Context(E.Ui)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                SAssignNew(Name, SShopLabel)
                    .Font(Style.Text(E.Vw(8.5f, 0.56f, 10.f), 750, LabelTracking))
                    .ColorAndOpacity(Style.CAccent)
                    .TransformPolicy(ETextTransformPolicy::ToUpper)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Count, SShopLabel).Font(Style.Text(CountPx)).ColorAndOpacity(Style.CInk3)]]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Chevron->SetIsOpen(Row.expanded);
    Name->Show(Row.name);
    Count->Show(Row.tag);
  }

  TSharedPtr<SShopChevron> Chevron;
  TSharedPtr<SShopLabel> Name, Count;
};
}  // namespace RowGroup

TSharedRef<SShopRow> ShopRows::MakeGroupHeader(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowGroup::SRow, &Env);
}
