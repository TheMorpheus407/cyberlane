// A strip of selector pills and one pill: label over value (side by side in the compact form), a click opens the
// selector's tray.
// Design: docs/unreal/modules/ui/shop.md, section RowSelector.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawSelectors), ui/shop-drawers.css (.selector-strip, .selector-pill).
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

namespace RowSelector {

// The strip draws nothing of its own: it lays the pills out that the panel hands it.
class SStrip final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SStrip) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, bool bInCompact) {
    bCompact = bInCompact;
    // Primary: a grid with gap 5 and 3 px under it; secondary: a wrapping row with gap 4 and 3 px above it.
    const float PillGap = bCompact ? 4.f : 5.f;
    FShopRowOptions Options;
    Options.Padding = bCompact ? FMargin(0.f, 3.f, 0.f, 0.f) : FMargin(0.f, 0.f, 0.f, 3.f);
    Options.BottomLine = FLinearColor::Transparent;
    Options.bHover = false;
    BeginRow(*InEnv, Options);
    ConstructRow(SAssignNew(Wrap, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(PillGap, PillGap)));
  }

private:
  virtual void Show(const cl::view::ShopRow&) override {}
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}
  virtual void SetStripPills(const TArray<TSharedRef<SShopRow>>& Pills) override {
    // Equal columns of at least 135 px in the primary strip; in both the pills share the line.
    constexpr float LeastColumn = 135.f;
    Wrap->ClearChildren();
    for (const TSharedRef<SShopRow>& Pill : Pills) {
      Wrap->AddSlot().FillEmptySpace(true)[SNew(SBox).MinDesiredWidth(bCompact ? 0.f : LeastColumn)[Pill]];
    }
  }

  TSharedPtr<SWrapBox> Wrap;
  bool bCompact = false;
};

class SPill final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SPill) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, bool bCompact) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    const FShopPalette& P = FShopPalette::Get();
    constexpr float TileSide = 17.f, LabelPx = 8.5f, CompactLabelPx = 8.f, LabelTracking = 0.09f, CompactTracking = 0.05f;
    FShopButtonLook Look;
    Look.Normal = {bCompact ? P.PillCompactFill : P.PillFill, bCompact ? P.PillCompactBorder : P.Line, Style.CInk};
    Look.Hovered = {P.PillOpenFill, P.RimHi, Style.CInk};
    Look.Selected = Look.Hovered;
    Look.Disabled = Look.Normal;
    Look.HoveredGlow = &P.PillGlow;
    Look.SelectedGlow = &P.PillGlow;
    Look.Radius = 3.f;
    Look.Padding = bCompact ? FMargin(6.f, 1.f) : FMargin(7.f, 2.f);
    Look.MinSize = FVector2D(0., bCompact ? 19. : 26.);
    Look.Align = HAlign_Fill;
    const float PartGap = bCompact ? 4.f : 6.f;
    const TSharedRef<SShopLabel> LabelRef = SAssignNew(Label, SShopLabel)
                                                .Font(Style.Text(bCompact ? CompactLabelPx : LabelPx, 750, bCompact ? CompactTracking : LabelTracking))
                                                .ColorAndOpacity(Style.CAccent)
                                                .TransformPolicy(ETextTransformPolicy::ToUpper);
    const TSharedRef<SShopLabel> ValueRef = SAssignNew(Value, SShopLabel)
                                                .Font(Style.Text(E.Vw(10.f, 0.7f, 11.5f), 650))
                                                .ColorAndOpacity(Style.CInk)
                                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis);
    TSharedRef<SWidget> Texts = SNullWidget::NullWidget;
    if (bCompact) {
      Texts = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)[LabelRef] +
              SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ValueRef];
    } else {
      Texts = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[LabelRef] + SVerticalBox::Slot().AutoHeight()[ValueRef];
    }
    const TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
    if (!bCompact) {
      Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[
          SAssignNew(Tile, SShopIcon).Context(E.Ui).Size(TileSide).Frame(EShopIconFrame::Sub)];
    }
    Parts->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Texts];
    Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(PartGap, 0.f, 0.f, 0.f)[SAssignNew(Chevron, SShopChevron).Context(E.Ui)];
    FShopRowOptions Options;
    Options.Padding = FMargin(0.f);
    Options.BottomLine = FLinearColor::Transparent;
    Options.bHover = false;
    BeginRow(E, Options);
    ConstructRow(SAssignNew(Face, SShopButton).Context(E.Ui).Look(Look).IsFocusable(false).OnClicked_Lambda([this] {
      // A press on the pill gives it the cursor and opens or closes its tray.
      Env().MoveCursor(cl::view::ShopFocusRow{Key()}, true);
      SendToggle();
    })[Parts]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    if (Tile) Tile->Show(Row.icon);
    Label->Show(Row.name);
    Value->Show(Row.now);
    Chevron->SetIsOpen(Row.expanded);
    Face->SetIsSelected(Row.expanded);
  }
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopButton> Face;
  TSharedPtr<SShopIcon> Tile;
  TSharedPtr<SShopLabel> Label, Value;
  TSharedPtr<SShopChevron> Chevron;
};
}  // namespace RowSelector

TSharedRef<SShopRow> ShopRows::MakeSelectorStrip(FShopEnv& Env, const cl::view::ShopRow& Row) {
  return SNew(RowSelector::SStrip, &Env, Row.compact);
}

TSharedRef<SShopRow> ShopRows::MakeSelector(FShopEnv& Env, const cl::view::ShopRow& Row) {
  return SNew(RowSelector::SPill, &Env, Row.compact);
}
