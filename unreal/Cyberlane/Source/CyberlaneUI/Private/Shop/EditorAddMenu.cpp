// The menu of a slot's `+ Add` button when the slot accepts several blocks: the choices grouped by category, one
// item each; the arrows move, Enter or a click takes, Escape closes.
// Design: docs/unreal/modules/ui/shop.md, section EditorAddMenu.cpp.
// Browser reference: packages/client/src/shop/editor.ts (addControl, openMenu, closeMenu, onKey), shop/editor.css (.ed-menu).
#include "Common/SScroll.h"
#include "Common/STooltip.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorAddMenu {
namespace {
// One choice: no border, no fill; under the pointer and with the keyboard focus the hover fill, no outline.
class SItem final : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SItem) : _Host(nullptr) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  SLATE_EVENT(FSimpleDelegate, OnChosen)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs, const cl::view::BlockChoice& Choice) {
    OnChosen = InArgs._OnChosen;
    ConstructControl(InArgs._Host->Env->Ui, true);
    const FCyberlaneUiStyle& S = Style();
    constexpr float NamePx = 12.5f, SummaryPx = 11.5f, PartGap = 8.f;
    const TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
    Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[
        SNew(STextBlock).Text(CyberlaneUiText::Text(Choice.label)).Font(S.Text(NamePx, 600)).ColorAndOpacity(S.CInk)];
    if (Choice.partial) Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, PartGap, 0.f)[EditorParts::PartialBadge(S)];
    Parts->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[
        SNew(STextBlock).Text(CyberlaneUiText::Text(Choice.summary)).Font(S.Text(SummaryPx)).ColorAndOpacity(S.CInk2).OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
    ChildSlot.Padding(6.f, 4.f)[Parts];
    CyberlaneTooltip::SetText(*this, CyberlaneUiText::Text(Choice.summary));
  }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override {
    const FLinearColor Clear = FLinearColor::Transparent;
    return {State.bHovered || State.bFocused ? Style().CHover : Clear, Clear, Style().CInk};
  }
  virtual void OnActivated() override { OnChosen.ExecuteIfBound(); }
  virtual FCyberlaneFocusRing FocusRing() const override { return {0.f, 0.f}; }
  virtual bool ShiftsWhenPressed() const override { return false; }

  FSimpleDelegate OnChosen;
};
}  // namespace
}  // namespace EditorAddMenu

void SEditorAddMenu::Construct(const FArguments& InArgs, const std::string& InPath, const std::string& InSlot) {
  Host = InArgs._Host;
  Path = InPath;
  Slot = InSlot;
  const FCyberlaneUiStyle& Style = Host->Style();
  constexpr float MostHeight = 300.f;
  FShopBoxLook Look;
  Look.Fill = Style.CBg;
  Look.Border = Style.CLineStrong;
  // 4 px under its button, as wide as the slot's body, at most 300 px high with its own scroll.
  ChildSlot.Padding(0.f, 4.f, 0.f, 0.f)[
      SNew(SShopBox).Look(Look).Padding(FMargin(4.f))[
          SNew(SBox).MaxDesiredHeight(MostHeight)[SNew(SCyberlaneScroll).Context(Host->Env->Ui).IsContained(true)[SAssignNew(List, SVerticalBox)]]]];
}

void SEditorAddMenu::Set(cl::view::List<cl::view::BlockChoice> Accepts) {
  uint32 Now = static_cast<uint32>(Accepts.size());
  for (const cl::view::BlockChoice& Choice : Accepts) {
    Now = HashCombineFast(Now, FCrc::MemCrc32(Choice.block.data(), static_cast<int32>(Choice.block.size())));
    Now = HashCombineFast(Now, FCrc::MemCrc32(Choice.category.data(), static_cast<int32>(Choice.category.size())));
  }
  if (bBuilt && Now == Shape) return;
  bBuilt = true;
  Shape = Now;
  const FCyberlaneUiStyle& Style = Host->Style();
  List->ClearChildren();
  Items.Reset();
  Blocks.Reset();
  cl::view::Text Category;
  bool bFirst = true;
  for (const cl::view::BlockChoice& Choice : Accepts) {
    // The choices come in their order; a heading stands above each run of one category.
    if (bFirst || Choice.category != Category) {
      bFirst = false;
      Category = Choice.category;
      List->AddSlot().AutoHeight().Padding(6.f, 6.f, 6.f, 2.f)[
          SNew(STextBlock)
              .Text(CyberlaneUiText::Text(Choice.category))
              .Font(EditorParts::SmallLabelFont(Style))
              .ColorAndOpacity(Style.CInk3)
              .TransformPolicy(ETextTransformPolicy::ToUpper)];
    }
    const int32 Index = Items.Num();
    TSharedPtr<EditorAddMenu::SItem> Item;
    List->AddSlot().AutoHeight()[SAssignNew(Item, EditorAddMenu::SItem, Choice).Host(Host).OnChosen_Lambda([this, Index] {
      // Choosing closes the menu; the new card's focus and flash come with the next frame.
      FEditorHost* Editor = Host;
      const cl::view::EditorAdd Add{Path, Slot, Blocks[Index]};
      Editor->CloseMenu(false);
      Editor->Send(Add);
    })];
    Items.Add(Item);
    Blocks.Emplace(Choice.block);
  }
}

void SEditorAddMenu::FocusFirst() {
  if (!Items.IsEmpty()) Items[0]->TakeFocus();
}

void SEditorAddMenu::MoveFocus(int32 Delta) {
  if (Items.IsEmpty()) return;
  int32 Current = INDEX_NONE;
  for (int32 Index = 0; Index < Items.Num() && Current == INDEX_NONE; ++Index) {
    if (Items[Index]->HasKeyboardFocus()) Current = Index;
  }
  // From the last to the first and back: the focus wraps around at the ends.
  const int32 Next = Current == INDEX_NONE ? (Delta > 0 ? 0 : Items.Num() - 1) : (Current + Delta + Items.Num()) % Items.Num();
  Items[Next]->TakeFocus();
}

FReply SEditorAddMenu::OnKeyDown(const FGeometry&, const FKeyEvent& Event) {
  const FKey Key = Event.GetKey();
  if (Key == EKeys::Down || Key == EKeys::Up) {
    MoveFocus(Key == EKeys::Down ? 1 : -1);
    return FReply::Handled();
  }
  if (Key == EKeys::Escape) {
    // This Escape closes the menu and nothing else: the shop stays open.
    Host->CloseMenu(true);
    return FReply::Handled();
  }
  return FReply::Unhandled();
}

FReply SEditorAddMenu::OnKeyChar(const FGeometry&, const FCharacterEvent& Event) {
  // Z and Y do not undo while a menu is open.
  const TCHAR Char = FChar::ToLower(Event.GetCharacter());
  return Char == TEXT('z') || Char == TEXT('y') ? FReply::Handled() : FReply::Unhandled();
}
