// The Uplink: key cap, image, name, "Innate · Return to base" and the tag; not for sale, no actions.
// Design: docs/unreal/modules/ui/shop.md, section RowInnate.cpp.
// Browser reference: packages/client/src/shop/sheetRows.ts (drawInnateRow), ui/shop.css (.innate-slot).
#include "Common/STooltip.h"
#include "Rows.h"
#include "Widgets/SBoxPanel.h"

namespace RowInnate {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    const FShopPalette& P = FShopPalette::Get();
    constexpr float TagPx = 10.f, RowOpacity = 0.9f;
    FShopBoxLook TagLook;
    TagLook.Fill = P.Inset;
    TagLook.Border = P.Line;
    TagLook.Round(2.f);
    FShopRowOptions Options;
    Options.bHover = false;
    Options.Opacity = RowOpacity;
    BeginRow(E, Options);
    Name = MakeName();
    Second = MakeSecondLine();
    ConstructRow(
        SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[MakeKeyCap(Hotkey)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap(), 0.f)[
                SAssignNew(Art, SShopIcon).Context(E.Ui).Size(E.Vh(24.f, 2.8f, 32.f)).Frame(EShopIconFrame::Art)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[MakeIdent(Name.ToSharedRef(), Second.ToSharedRef())] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SNew(SShopBox).Look(TagLook).Padding(FMargin(7.f, 2.f))[
                    SAssignNew(Tag, SShopLabel).Font(Style.Mono(TagPx, 700)).ColorAndOpacity(Style.CInk3).TransformPolicy(ETextTransformPolicy::ToUpper)]]);
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Hotkey->Show(Row.hotkey);
    Art->Show(Row.icon, Row.iconTint);
    Name->Show(Row.name);
    Second->Show(Row.sub);
    Tag->Show(Row.tag);
    // The whole row explains the Uplink.
    if (Tip.Set(Row.tip)) CyberlaneTooltip::SetText(*this, Tip.Get());
  }
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopIcon> Art;
  TSharedPtr<SShopLabel> Hotkey, Name, Second, Tag;
  CyberlaneUiText::FKept Tip;
};
}  // namespace RowInnate

TSharedRef<SShopRow> ShopRows::MakeInnate(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowInnate::SRow, &Env);
}
