// The body of the menu's "Build orders" tile (OrderTile.h).
// Design: docs/unreal/modules/ui/shop.md, section OrderTile.cpp.
// Browser reference: packages/client/src/presets/menuPanel.ts, ui/presets.css (.preset-menu, .preset-item, .preset-actions).
#include "OrderTile.h"

#include "Common/SButton.h"
#include "Common/SSelect.h"
#include "Common/STooltip.h"
#include "OrderShare.h"
#include "ShopParts.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace OrderTile {
namespace {
constexpr float SectionGap = 12.f;   // --s-3 between the body's parts
constexpr float ItemGap = 4.f;       // --s-1 between two saved orders
constexpr float ButtonGap = 8.f;     // --s-2
constexpr float SmallPx = 12.f;      // --t-small
constexpr float WarningLineHeight = 1.35f;
constexpr float ChooserMaxWidth = 420.f;
constexpr float ItemRadius = 3.f;

uint32 HashOf(cl::view::Text Value) {
  return FCrc::MemCrc32(Value.data(), static_cast<int32>(Value.size()));
}

FText Own(const TCHAR* Words) {
  return FText::FromString(Words);
}

// A saved order's box: the panel's, and the accent's wash and dim edge for the one in force.
FShopBoxLook ItemLook(const FCyberlaneUiStyle& Style, bool bInForce) {
  FShopBoxLook Look;
  Look.Fill = bInForce ? Style.CAccentWash : Style.CPanel;
  Look.Border = bInForce ? Style.CAccentDim : Style.CLine;
  Look.Round(ItemRadius);
  return Look;
}
}  // namespace
}  // namespace OrderTile

/** One saved order: its texts and the buttons that depend on the frame. Its id is what its buttons send. */
struct SCyberlaneOrderTile::FItem {
  std::string Id;
  TSharedPtr<SShopBox> Box;
  TSharedPtr<SShopLabel> Name, Meta, Warning;
  TSharedPtr<SCyberlaneButton> Duplicate;
  bool bInForce = false;
};

void SCyberlaneOrderTile::Construct(const FArguments& InArgs) {
  using namespace OrderTile;
  Context = InArgs._Context;
  check(Context && Context->Style);
  const FCyberlaneUiContext& Ui = *Context;
  const FCyberlaneUiStyle& Style = *Ui.Style;
  const FSlateFontInfo Small = Style.Text(SmallPx);
  FShopBoxLook StatusLook;
  StatusLook.Fill = Style.CAccentWash;
  StatusLook.Border = Style.CAccentDim;
  StatusLook.Round(ItemRadius);

  ChildSlot[
      SNew(SVerticalBox) +
      // 1. What a build order is.
      SVerticalBox::Slot().AutoHeight()[SAssignNew(Intro, SShopLabel).Font(Small).ColorAndOpacity(Style.CInk2).AutoWrapText(true)] +
      // 2. The order in force for the picked Operative; absent while none is picked.
      SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, SectionGap, 0.f, 0.f)[
          SAssignNew(ChooserBox, SBox).WidthOverride(ChooserMaxWidth).Visibility(EVisibility::Collapsed)[
              SNew(SVerticalBox) +
              SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, ItemGap)[
                  SAssignNew(ChooserLabel, SShopLabel).Font(Style.Label()).ColorAndOpacity(Style.CInk3).TransformPolicy(ETextTransformPolicy::ToUpper)] +
              SVerticalBox::Slot().AutoHeight()[
                  SAssignNew(Chooser, SCyberlaneSelect).Context(Context).OnSelectionChanged_Lambda([this](int32 Index) {
                    // The first entry ("Off: buy by hand") carries an empty id.
                    if (ChooserIds.IsValidIndex(Index)) Context->Send(cl::view::OrderChoose{Figure, ChooserIds[Index]});
                  })]]] +
      // 3. The saved orders.
      SVerticalBox::Slot().AutoHeight().Padding(0.f, SectionGap - ItemGap, 0.f, 0.f)[SAssignNew(Items, SVerticalBox)] +
      // 4. New, import, paste.
      SVerticalBox::Slot().AutoHeight().Padding(0.f, SectionGap, 0.f, 0.f)[
          SNew(SHorizontalBox) +
          SHorizontalBox::Slot().AutoWidth()[
              SAssignNew(NewOrder, SCyberlaneButton)
                  .Context(Context)
                  .Variant(ECyberlaneButtonVariant::Primary)
                  .Text(Own(TEXT("New build order")))
                  .OnClicked_Lambda([this] { Context->Send(cl::view::OrderNew{}); })] +
          SHorizontalBox::Slot().AutoWidth().Padding(ButtonGap, 0.f, 0.f, 0.f)[
              SAssignNew(ImportFile, SCyberlaneButton)
                  .Context(Context)
                  .Variant(ECyberlaneButtonVariant::Ghost)
                  .Text(Own(TEXT("Import file")))
                  .OnClicked_Lambda([this] { OrderShare::ImportFile(*Context); })] +
          SHorizontalBox::Slot().AutoWidth().Padding(ButtonGap, 0.f, 0.f, 0.f)[
              SAssignNew(Paste, SCyberlaneButton)
                  .Context(Context)
                  .Variant(ECyberlaneButtonVariant::Ghost)
                  .Text(Own(TEXT("Paste")))
                  .OnClicked_Lambda([this] { OrderShare::Paste(*Context); })]] +
      // 5. How orders are passed on.
      SVerticalBox::Slot().AutoHeight().Padding(0.f, SectionGap, 0.f, 0.f)[
          SNew(STextBlock)
              .Text(Own(TEXT("Build orders can be passed on: export one as a file or copy it as text; import by file, by dropping a file here, or by pasting.")))
              .Font(Small)
              .ColorAndOpacity(Style.CInk2)
              .AutoWrapText(true)] +
      // 6. What the last import, export or copy came to; it stays until the next one.
      SVerticalBox::Slot().AutoHeight().Padding(0.f, SectionGap, 0.f, 0.f)[
          SAssignNew(StatusBox, SShopBox).Look(StatusLook).Padding(FMargin(12.f, 8.f)).Visibility(EVisibility::Collapsed)[
              SAssignNew(Status, SShopLabel).Font(Small).ColorAndOpacity(Style.CInk).AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)]] +
      // 7. Where the orders are kept.
      SVerticalBox::Slot().AutoHeight().Padding(0.f, SectionGap, 0.f, 0.f)[SAssignNew(Storage, SShopLabel).Font(Small).ColorAndOpacity(Style.CInk2).AutoWrapText(true)]];
}

void SCyberlaneOrderTile::RebuildChooser(const cl::view::BuildOrders& Orders) {
  TArray<FText> Labels;
  Labels.Reserve(static_cast<int32>(Orders.chooser.size()));
  ChooserIds.Reset();
  for (const cl::view::RowChoice& Choice : Orders.chooser) {
    Labels.Add(CyberlaneUiText::Text(Choice.label));
    ChooserIds.Emplace(Choice.id);
  }
  Chooser->SetOptions(Labels);
}

void SCyberlaneOrderTile::RebuildItems(const cl::view::BuildOrders& Orders) {
  using namespace OrderTile;
  const FCyberlaneUiStyle& Style = *Context->Style;
  Items->ClearChildren();
  Rows.Reset();
  for (const cl::view::PresetRow& Order : Orders.rows) {
    const TSharedPtr<FItem> Item = MakeShared<FItem>();
    Item->Id.assign(Order.id);
    // The buttons name the order by its id, which the row keeps for as long as it stands.
    const std::string& Id = Item->Id;
    const auto Small = [&](const TCHAR* Words, ECyberlaneButtonVariant Variant, TFunction<void()> Act) {
      return SNew(SCyberlaneButton).Context(Context).IsSmall(true).Variant(Variant).Text(Own(Words)).OnClicked_Lambda(MoveTemp(Act));
    };
    const TSharedRef<SCyberlaneButton> Export = Small(TEXT("Export"), ECyberlaneButtonVariant::Ghost, [this, &Id] { Context->Send(cl::view::OrderExport{Id, true}); });
    const TSharedRef<SCyberlaneButton> Copy = Small(TEXT("Copy"), ECyberlaneButtonVariant::Ghost, [this, &Id] { Context->Send(cl::view::OrderExport{Id, false}); });
    CyberlaneTooltip::SetText(*Export, Own(TEXT("Save as a file to pass on")));
    CyberlaneTooltip::SetText(*Copy, Own(TEXT("Copy as text to the clipboard")));
    const TSharedRef<SShopLabel> Warning = SShopLabel::Wrapped(Style.Text(SmallPx), Style.CWarn, WarningLineHeight);
    Warning->CollapseWhenEmpty(true);
    Item->Warning = Warning;
    Items->AddSlot().AutoHeight().Padding(0.f, ItemGap, 0.f, 0.f)[
        SAssignNew(Item->Box, SShopBox).Look(ItemLook(Style, false)).Padding(FMargin(12.f, 8.f))[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SAssignNew(Item->Name, SShopLabel)
                                                                           .Font(Style.Text(Style.TBody, 700))
                                                                           .ColorAndOpacity(Style.CInk)
                                                                           .OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
                SVerticalBox::Slot().AutoHeight()[SAssignNew(Item->Meta, SShopLabel).Font(Style.Text(SmallPx)).ColorAndOpacity(Style.CInk2)] +
                SVerticalBox::Slot().AutoHeight()[Warning]] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(ButtonGap, 0.f, 0.f, 0.f)[
                Small(TEXT("Edit"), ECyberlaneButtonVariant::Normal, [this, &Id] { Context->Send(cl::view::OrderEdit{Id}); })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(ButtonGap, 0.f, 0.f, 0.f)[
                SAssignNew(Item->Duplicate, SCyberlaneButton)
                    .Context(Context)
                    .IsSmall(true)
                    .Variant(ECyberlaneButtonVariant::Ghost)
                    .Text(Own(TEXT("Duplicate")))
                    .OnClicked_Lambda([this, &Id] { Context->Send(cl::view::OrderDuplicate{Id}); })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(ButtonGap, 0.f, 0.f, 0.f)[Export] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(ButtonGap, 0.f, 0.f, 0.f)[Copy] +
            // At once, no question (kept as the browser had it).
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(ButtonGap, 0.f, 0.f, 0.f)[
                Small(TEXT("Delete"), ECyberlaneButtonVariant::Danger, [this, &Id] { Context->Send(cl::view::OrderDelete{Id}); })]]];
    Rows.Add(Item);
  }
}

void SCyberlaneOrderTile::Update(const FCyberlaneUiContext& InContext) {
  using namespace OrderTile;
  if (!InContext.Frame) return;
  const cl::view::BuildOrders& Orders = InContext.Frame->orders;
  OrderShare::Follow(InContext);

  Intro->Show(Orders.intro);
  if (Figure != Orders.figure) Figure.assign(Orders.figure);

  // The chooser: its entries when they changed, its choice every frame (the select compares).
  uint32 ChooserNow = static_cast<uint32>(Orders.chooser.size());
  int32 Selected = INDEX_NONE;
  for (int32 Index = 0; Index < static_cast<int32>(Orders.chooser.size()); ++Index) {
    const cl::view::RowChoice& Choice = Orders.chooser[Index];
    ChooserNow = HashCombineFast(ChooserNow, HashCombineFast(HashOf(Choice.id), HashOf(Choice.label)));
    if (Choice.selected) Selected = Index;
  }
  if (!bChooserBuilt || ChooserNow != ChooserBuilt) {
    bChooserBuilt = true;
    ChooserBuilt = ChooserNow;
    RebuildChooser(Orders);
    ChooserBox->SetVisibility(Orders.chooser.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
  }
  ChooserLabel->Show(Orders.chooserLabel);
  Chooser->SetSelectedIndex(Selected);

  uint32 ItemsNow = static_cast<uint32>(Orders.rows.size());
  for (const cl::view::PresetRow& Order : Orders.rows) ItemsNow = HashCombineFast(ItemsNow, HashOf(Order.id));
  if (!bItemsBuilt || ItemsNow != ItemsBuilt) {
    bItemsBuilt = true;
    ItemsBuilt = ItemsNow;
    RebuildItems(Orders);
  }
  for (int32 Index = 0; Index < Rows.Num(); ++Index) {
    const cl::view::PresetRow& Order = Orders.rows[Index];
    FItem& Item = *Rows[Index];
    Item.Name->Show(Order.name);
    Item.Meta->Show(Order.meta);
    Item.Warning->Show(Order.warning);
    Item.Duplicate->SetEnabled(Orders.canAdd);
    if (Item.bInForce != Order.inForce) {
      Item.bInForce = Order.inForce;
      Item.Box->SetLook(ItemLook(*Context->Style, Order.inForce));
    }
  }

  // A full library takes no further order.
  NewOrder->SetEnabled(Orders.canAdd);
  ImportFile->SetEnabled(Orders.canAdd);
  Paste->SetEnabled(Orders.canAdd);

  Status->Show(Orders.status);
  StatusBox->SetVisibility(Orders.status.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
  Storage->Show(Orders.storage);
}

void SCyberlaneOrderTile::TakeFocus() {
  NewOrder->TakeFocus();
}

int32 SCyberlaneOrderTile::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                   int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
  if (!bDropTarget) return Top;
  // While a file or a text is dragged over the tile: a 2 px dashed accent outline, 2 px inside.
  constexpr float OutlineInset = 2.f, Dash = 6.f;
  const ShopPaint::FPaint Paint{OutDrawElements, Top + 1, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  const FSlateRect Outer = ShopPaint::Whole(AllottedGeometry).ExtendBy(-OutlineInset);
  ShopPaint::Dashed(Paint, Outer, Context->Style->CAccent, Dash);
  ShopPaint::Dashed(Paint, Outer.ExtendBy(-1.f), Context->Style->CAccent, Dash);
  return Top + 1;
}

FReply SCyberlaneOrderTile::OnKeyDown(const FGeometry&, const FKeyEvent& Event) {
  // The paste shortcut while the focus is in the tile and not in a text field (a field's keys end in the field).
  if (Event.GetKey() == EKeys::V && Event.IsControlDown() && !Event.IsAltDown()) {
    OrderShare::Paste(*Context);
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

void SCyberlaneOrderTile::OnDragEnter(const FGeometry&, const FDragDropEvent& Event) {
  bDropTarget = OrderShare::IsShareDrag(Event);
}

void SCyberlaneOrderTile::OnDragLeave(const FDragDropEvent&) {
  bDropTarget = false;
}

FReply SCyberlaneOrderTile::OnDragOver(const FGeometry&, const FDragDropEvent& Event) {
  return OrderShare::IsShareDrag(Event) ? FReply::Handled() : FReply::Unhandled();
}

FReply SCyberlaneOrderTile::OnDrop(const FGeometry&, const FDragDropEvent& Event) {
  bDropTarget = false;
  if (!OrderShare::IsShareDrag(Event)) return FReply::Unhandled();
  OrderShare::Drop(Event, *Context);
  return FReply::Handled();
}

#if __has_include("Menu/MenuParts.h")
namespace OrderTile {
namespace {
// The tile as a part of the menu: the drawer updates it while it is open.
class SPart final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SPart) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext* InContext) { ChildSlot[SAssignNew(Tile, SCyberlaneOrderTile).Context(InContext)]; }
  virtual void Update(const FCyberlaneUiContext& Context) override { Tile->Update(Context); }
  virtual void TakeFocus() override { Tile->TakeFocus(); }

private:
  TSharedPtr<SCyberlaneOrderTile> Tile;
};
}  // namespace
}  // namespace OrderTile

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeOrderTile(FCyberlaneUiContext& Context) {
  return SNew(OrderTile::SPart, &Context);
}
#endif
