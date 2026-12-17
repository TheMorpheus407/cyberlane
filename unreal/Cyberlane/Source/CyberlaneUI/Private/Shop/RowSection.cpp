// The headings inside a panel: a section title in its recharge form ("Recharge (2)" with its add toggle) and in its
// tray form ("Switch shape (current: ...)" with its close), and a family's heading in a drawer or scaling list.
// Design: docs/unreal/modules/ui/shop.md, section RowSection.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawSelectors, drawRechargeSection, drawFamilyGroups),
// ui/shop-drawers.css (.recharge-head, .selector-tray-head, .family-head).
#include "Common/STooltip.h"
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowSection {

class STitle final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(STitle) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, bool bInTray) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    bTray = bInTray;
    constexpr float RechargePx = 9.f, RechargeTracking = 0.12f, TrayPx = 10.f, TrayTracking = 0.04f, CloseSide = 18.f, ClosePx = 13.f;
    FShopRowOptions Options;
    Options.bHover = false;
    // Tray: padding 1 px 4 px 3 px over a soft line, 2 px under it. Recharge: padding 0 2 px 2 px, no line.
    Options.Padding = bTray ? FMargin(4.f, 1.f, 4.f, 5.f) : FMargin(2.f, 0.f, 2.f, 2.f);
    Options.BottomLine = bTray ? FShopPalette::Get().LineSoft : FLinearColor::Transparent;
    BeginRow(E, Options);
    const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
    Line->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[
        SAssignNew(Name, SShopLabel)
            .Font(bTray ? Style.Text(TrayPx, 700, TrayTracking) : Style.Text(RechargePx, 750, RechargeTracking))
            .ColorAndOpacity(Style.CAccent)
            .TransformPolicy(bTray ? ETextTransformPolicy::None : ETextTransformPolicy::ToUpper)
            .OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
    if (bTray) {
      // The tray's close: the client closes the tray on this row's toggle.
      Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[
          SAssignNew(Toggle, SShopButton)
              .Context(E.Ui)
              .Look(ShopParts::GlyphLook(*E.Ui, CloseSide, ClosePx, Style.CInk2, Style.CInk))
              .Text(FText::FromString(TEXT("×")))
              .OnClicked_Lambda([this] { SendToggle(); })];
      CyberlaneTooltip::SetText(*Toggle, FText::FromString(TEXT("Close choices")));
    } else {
      Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[
          SAssignNew(Toggle, SShopButton)
              .Context(E.Ui)
              .Look(ShopParts::TextLinkLook(*E.Ui, false, 20.f, 5.f, E.Vw(10.f, 0.7f, 11.5f)))
              .OnClicked_Lambda([this] { SendToggle(); })];
    }
    ConstructRow(Line);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Name->Show(Row.name);
    if (bTray) return;
    // "+ add source (3)": only while there is something to add.
    Toggle->SetVisibility(Row.expandable ? EVisibility::Visible : EVisibility::Collapsed);
    Toggle->Show(Row.tag);
  }
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopLabel> Name;
  TSharedPtr<SShopButton> Toggle;
  bool bTray = false;
};

class SFamily final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SFamily) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    constexpr float TileSide = 13.f, HeadingPx = 9.f, HeadingTracking = 0.12f, PartGap = 5.f;
    FShopRowOptions Options;
    Options.bHover = false;
    Options.Padding = FMargin(3.f, 2.f);
    Options.BottomLine = FShopPalette::Get().LineSoft;
    BeginRow(E, Options);
    ConstructRow(
        SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[
            SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(TileSide).Frame(EShopIconFrame::Family)] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
            SAssignNew(Name, SShopLabel)
                .Font(Style.Text(HeadingPx, 750, HeadingTracking))
                .ColorAndOpacity(Style.CAccent)
                .TransformPolicy(ETextTransformPolicy::ToUpper)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Count, SShopLabel).Font(Style.Text(HeadingPx)).ColorAndOpacity(Style.CInk3)]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    // A scaling list's headings have no tile.
    Tile->SetVisibility(Row.icon.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    Tile->Show(Row.icon);
    Name->Show(Row.name);
    Count->Show(Row.tag);
  }
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Name, Count;
};
}  // namespace RowSection

TSharedRef<SShopRow> ShopRows::MakeSectionTitle(FShopEnv& Env, const cl::view::ShopRow& Row) {
  return SNew(RowSection::STitle, &Env, ShopRows::InTray(Row));
}

TSharedRef<SShopRow> ShopRows::MakeFamilyHeading(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowSection::SFamily, &Env);
}
