// The family chips over a drawer's list: `All` and the families present; a click filters the list under the bar.
// Design: docs/unreal/modules/ui/shop.md, section RowFamilyBar.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts (drawFamilyBar), ui/shop-drawers.css (.family-bar).
#include "Rows.h"
#include "Widgets/Layout/SWrapBox.h"

namespace RowFamilyBar {
class SRow final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SRow) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    constexpr float ChipGap = 3.f;
    FShopRowOptions Options;
    Options.bHover = false;
    // 4 px under the chips, the soft line, and 3 px under the line (the panel's containers start right after it).
    Options.Padding = FMargin(0.f, 0.f, 0.f, 4.f);
    Options.BottomLine = FShopPalette::Get().LineSoft;
    BeginRow(*InEnv, Options);
    ConstructRow(SAssignNew(Wrap, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(ChipGap, ChipGap)));
  }

private:
  void Rebuild(const cl::view::ShopRow& Row) {
    Wrap->ClearChildren();
    Chips.Reset();
    Ids.Reset();
    const FShopButtonLook Look = ShopParts::ChipLook(*Env().Ui);
    for (const cl::view::RowChoice& Choice : Row.choices) {
      const int32 Index = Chips.Num();
      TSharedPtr<SShopButton> Chip;
      Wrap->AddSlot()[SAssignNew(Chip, SShopButton).Context(Env().Ui).Look(Look).OnClicked_Lambda([this, Index] {
        SendChoice(Ids[Index]);
        // The player changed the filter: the list under the bar jumps to its top.
        Env().ListTopUnder = Key();
      })];
      Chips.Add(Chip);
      Ids.Emplace(Choice.id);
    }
  }

  virtual void Show(const cl::view::ShopRow& Row) override {
    uint32 Shape = static_cast<uint32>(Row.choices.size());
    for (const cl::view::RowChoice& Choice : Row.choices) Shape = HashCombineFast(Shape, FCrc::MemCrc32(Choice.id.data(), static_cast<int32>(Choice.id.size())));
    if (!bBuilt || Shape != Built) {
      bBuilt = true;
      Built = Shape;
      Rebuild(Row);
    }
    for (int32 Index = 0; Index < Chips.Num(); ++Index) {
      Chips[Index]->Show(Row.choices[Index].label);
      Chips[Index]->SetIsSelected(Row.choices[Index].selected);
    }
  }
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}

  TSharedPtr<SWrapBox> Wrap;
  TArray<TSharedPtr<SShopButton>> Chips;
  TArray<std::string> Ids;
  uint32 Built = 0;
  bool bBuilt = false;
};
}  // namespace RowFamilyBar

TSharedRef<SShopRow> ShopRows::MakeFamilyBar(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowFamilyBar::SRow, &Env);
}
