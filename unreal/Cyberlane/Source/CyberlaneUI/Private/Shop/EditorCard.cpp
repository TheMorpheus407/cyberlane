// One block of a Program's tree as a card: its head with title, category, cost and controls, then summary, errors,
// settings, the fold of settings that do nothing here, the hint line and the slots with their child cards.
// Design: docs/unreal/modules/ui/shop.md, section EditorCard.cpp.
// Browser reference: packages/client/src/shop/editor.ts (card, slotBox, addControl, costChip), shop/editor.css (.ed-card and below).
#include "Common/SSelect.h"
#include "Common/STooltip.h"
#include "Editor.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorCard {
namespace {
constexpr double NewFlashSeconds = 0.9;
constexpr double ChangeFlashSeconds = 0.65;
constexpr float EdgeWidth = 3.f;
constexpr float SmallPx = 11.5f;

uint32 HashOf(cl::view::Text Value) {
  return FCrc::MemCrc32(Value.data(), static_cast<int32>(Value.size()));
}

// What a card's parts depend on: which of them exist. Texts and values are set without making anything again.
uint32 StructureOf(const cl::view::EditorCard& Card, bool bReadOnly) {
  uint32 Hash = HashOf(Card.path);
  const auto Add = [&Hash](uint32 Value) { Hash = HashCombineFast(Hash, Value); };
  Add((Card.unknown.empty() ? 0u : 1u) | (Card.partial ? 2u : 0u) | (Card.cost.empty() ? 0u : 4u) | (Card.dearest ? 8u : 0u) | (Card.inList ? 16u : 0u) |
      (bReadOnly ? 32u : 0u) | (Card.cheaper ? 64u : 0u));
  Add(static_cast<uint32>(Card.changeTo.size()));
  for (const cl::view::BlockChoice& Choice : Card.changeTo) Add(HashOf(Choice.block));
  Add(static_cast<uint32>(Card.params.size()));
  for (const cl::view::EditorParam& Param : Card.params) {
    Add(HashOf(Param.param));
    Add(static_cast<uint32>(Param.kind) | (Param.inert.empty() ? 0u : 16u) | (Param.optional ? 32u : 0u));
  }
  Add(static_cast<uint32>(Card.slots.size()));
  for (const cl::view::EditorSlot& Slot : Card.slots) {
    Add(HashOf(Slot.slot));
    Add(static_cast<uint32>(FMath::Min<size_t>(Slot.accepts.size(), 2)) | (Slot.plain ? 4u : 0u) | (Slot.broken.empty() ? 0u : 8u));
    for (const cl::view::Text Child : Slot.children) Add(HashOf(Child));
  }
  return Hash;
}
}  // namespace
}  // namespace EditorCard

/** The widgets of one slot of a card. */
struct SEditorCard::FSlotParts {
  std::string Slot;
  /** The one block a single-choice slot adds; empty where the button opens the menu. */
  std::string OnlyBlock;
  bool bMenu = false;
  TSharedPtr<SWidget> Head;
  TSharedPtr<SShopLabel> Title, Doc, Broken;
  TSharedPtr<STextBlock> Required;
  TSharedPtr<SShopBox> BodyBox;
  TSharedPtr<SBox> BodyPadding;
  TSharedPtr<SVerticalBox> AddControl;
  TSharedPtr<SShopButton> AddButton;
  TSharedPtr<SEditorAddMenu> Menu;
  CyberlaneUiText::FKept AddTip;
  bool bMenuFocusPending = false;
};

void SEditorCard::Construct(const FArguments& InArgs) {
  Host = InArgs._Host;
  // Padding 7 px 10 px 8 px inside a 1 px border whose left side is the 3 px edge.
  ChildSlot.Padding(EditorCard::EdgeWidth + 10.f, 8.f, 11.f, 9.f)[SAssignNew(Body, SVerticalBox)];
}

TSharedRef<SWidget> SEditorCard::MakeHead(const cl::view::EditorCard& Card) {
  const FCyberlaneUiStyle& Style = Host->Style();
  const FCyberlaneUiContext* Ui = Host->Env->Ui;
  constexpr float TitlePx = 14.f, CostPx = 12.f, TagPx = 10.f, TagTracking = 0.05f, TypeWidth = 104.f, ControlHeight = 24.f;
  const TSharedRef<SWrapBox> Titles = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8., 4.));
  Titles->AddSlot().VAlign(VAlign_Bottom)[SAssignNew(Title, SShopLabel).Font(Style.Text(TitlePx, 800)).ColorAndOpacity(Style.CInk)];
  if (Card.partial) {
    const TSharedRef<SWidget> Badge = EditorParts::PartialBadge(Style);
    Titles->AddSlot().VAlign(VAlign_Bottom)[Badge];
    PartialBadgeWidget = Badge;
  } else {
    PartialBadgeWidget.Reset();
  }
  Category.Reset();
  if (!bRoot) {
    Titles->AddSlot().VAlign(VAlign_Bottom)[
        SAssignNew(Category, SShopLabel).Font(EditorParts::SmallLabelFont(Style)).ColorAndOpacity(Edge).TransformPolicy(ETextTransformPolicy::ToUpper)];
  }
  Cost.Reset();
  CostBox.Reset();
  if (!Card.cost.empty()) {
    // What this part adds to the price; the dearest part's chip is boxed and tagged.
    FShopBoxLook Chip;
    if (Card.dearest) {
      Chip.Border = Style.CGold;
      Chip.Fill = FShopPalette::Get().DearestFill;
    }
    const TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
    Parts->AddSlot().AutoWidth().VAlign(VAlign_Center)[
        SAssignNew(Cost, SShopLabel).Font(Style.Text(CostPx, 700)).ColorAndOpacity(Card.cheaper ? Style.COk : Style.CGold)];
    if (Card.dearest) {
      Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[
          SNew(STextBlock)
              .Text(FText::FromString(TEXT("most expensive part")))
              .Font(Style.Text(TagPx, 600, TagTracking))
              .ColorAndOpacity(Style.CGold)
              .TransformPolicy(ETextTransformPolicy::ToUpper)];
    }
    Titles->AddSlot().VAlign(VAlign_Bottom)[
        SAssignNew(CostBox, SShopBox).Look(Chip).Padding(Card.dearest ? FMargin(6.f, 0.f) : FMargin(0.f)).VAlign(VAlign_Center)[
            SNew(SBox).MinDesiredHeight(Card.dearest ? 20.f : 0.f).VAlign(VAlign_Center)[Parts]]];
    CyberlaneTooltip::SetText(*CostBox, FText::FromString(Card.dearest   ? TEXT("The most expensive part of this Program")
                                                          : Card.cheaper ? TEXT("Makes the Program cheaper by this much")
                                                                         : TEXT("What this part adds to the price")));
  }

  const TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
  Head->AddSlot().FillWidth(1.f).VAlign(VAlign_Top).Padding(0.f, 2.f, 0.f, 0.f)[SNew(SBox).MinDesiredWidth(120.f)[Titles]];
  TypeSelect.Reset();
  UpButton.Reset();
  DownButton.Reset();
  RemoveButton.Reset();
  ChangeTo.Reset();
  if (bRoot || Host->bReadOnly) return SNew(SBox).MinDesiredHeight(ControlHeight)[Head];

  constexpr float ControlGap = 4.f;
  if (!Card.changeTo.empty()) {
    // The select always shows `Change type`; its other entries are the blocks of the same category.
    TArray<FText> Labels;
    Labels.Add(FText::FromString(TEXT("Change type")));
    for (const cl::view::BlockChoice& Choice : Card.changeTo) {
      Labels.Add(FText::FromString(CyberlaneUiText::String(Choice.label) + (Choice.partial ? TEXT(" (partial)") : TEXT(""))));
      ChangeTo.Emplace(Choice.block);
    }
    Head->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(8.f, 0.f, 0.f, 0.f)[
        SNew(SBox).WidthOverride(TypeWidth).HeightOverride(ControlHeight)[
            SAssignNew(TypeSelect, SCyberlaneSelect).Context(Ui).Options(Labels).SelectedIndex(0).OnSelectionChanged_Lambda([this](int32 Index) {
              TypeSelect->SetSelectedIndex(0);
              if (!ChangeTo.IsValidIndex(Index - 1)) return;
              Host->Send(cl::view::EditorChangeType{Path, ChangeTo[Index - 1]});
            })]];
    CyberlaneTooltip::SetText(*TypeSelect, FText::FromString(TEXT("Turn this block into another of the same kind; settings and contents with the same name are kept")));
  }
  const auto Icon = [&](TSharedPtr<SShopButton>& Out, const TCHAR* Glyph, bool bDanger, TFunction<void()> Act) {
    Head->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(ControlGap, 0.f, 0.f, 0.f)[
        SAssignNew(Out, SShopButton).Context(Ui).Look(EditorParts::IconButtonLook(*Ui, bDanger)).Text(FText::FromString(Glyph)).OnClicked_Lambda(MoveTemp(Act))];
  };
  if (Card.inList) {
    Icon(UpButton, TEXT("↑"), false, [this] { Host->Send(cl::view::EditorMove{Path, -1}); });
    Icon(DownButton, TEXT("↓"), false, [this] { Host->Send(cl::view::EditorMove{Path, 1}); });
    CyberlaneTooltip::SetText(*UpButton, FText::FromString(TEXT("Move up")));
    CyberlaneTooltip::SetText(*DownButton, FText::FromString(TEXT("Move down")));
  }
  Icon(RemoveButton, TEXT("✕"), true, [this] { Host->Send(cl::view::EditorRemoveBlock{Path}); });
  return SNew(SBox).MinDesiredHeight(ControlHeight)[Head];
}

TSharedRef<SWidget> SEditorCard::MakeSlot(const cl::view::EditorSlot& Slot, int32 Index) {
  const FCyberlaneUiStyle& Style = Host->Style();
  const FCyberlaneUiContext* Ui = Host->Env->Ui;
  constexpr float TagPx = 10.5f, TagTracking = 0.05f;
  const TSharedRef<FSlotParts> Parts = MakeShared<FSlotParts>();
  Parts->Slot.assign(Slot.slot);
  Parts->bMenu = Slot.accepts.size() > 1;
  if (Slot.accepts.size() == 1) Parts->OnlyBlock.assign(Slot.accepts[0].block);
  Slots[Index] = Parts;

  const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
  // The head is hidden for a single slot whose block carries the slot's own name.
  if (!Slot.plain) {
    Column->AddSlot().AutoHeight()[
        SAssignNew(Parts->Head, SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, 8.f, 0.f)[
            SAssignNew(Parts->Title, SShopLabel).Font(EditorParts::SmallLabelFont(Style)).ColorAndOpacity(Style.CInk2).TransformPolicy(ETextTransformPolicy::ToUpper)] +
        SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)[
            SAssignNew(Parts->Doc, SShopLabel).Font(Style.Text(EditorCard::SmallPx)).ColorAndOpacity(Style.CInk3).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8.f, 0.f, 0.f, 0.f)[
            SAssignNew(Parts->Required, STextBlock)
                .Text(FText::FromString(TEXT("required")))
                .Font(Style.Text(TagPx, 400, TagTracking))
                .ColorAndOpacity(Style.CWarn)
                .TransformPolicy(ETextTransformPolicy::ToUpper)]];
  }

  const TSharedRef<SVerticalBox> Inside = SNew(SVerticalBox);
  for (const cl::view::Text Child : Slot.children) Inside->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Host->CardAt(Child)];
  if (!Slot.broken.empty()) {
    // The slot holds something that is no list of blocks: the text on a card with a bad edge, and `Clear`.
    FShopBoxLook Bad;
    Bad.Fill = Style.CPanel;
    Bad.Border = Style.CLine;
    Bad.LeftLine = Style.CBad;
    Bad.LeftLineWidth = EditorCard::EdgeWidth;
    const TSharedRef<SVerticalBox> BrokenColumn = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[
        SAssignNew(Parts->Broken, SShopLabel).Font(Style.Text(12.f)).ColorAndOpacity(Style.CInk2).AutoWrapText(true)];
    if (!Host->bReadOnly) {
      TSharedPtr<SShopButton> Clear;
      BrokenColumn->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 5.f, 0.f, 0.f)[
          SAssignNew(Clear, SShopButton).Context(Ui).Look(EditorParts::AddButtonLook(*Ui)).Text(FText::FromString(TEXT("Clear"))).OnClicked_Lambda([this, Index] {
            Host->Send(cl::view::EditorClearSlot{Path, Slots[Index]->Slot});
          })];
      CyberlaneTooltip::SetText(*Clear, FText::FromString(TEXT("Remove what is there")));
    }
    Inside->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[SNew(SShopBox).Look(Bad).Padding(FMargin(EditorCard::EdgeWidth + 10.f, 7.f, 10.f, 8.f))[BrokenColumn]];
  }
  if (!Slot.accepts.empty() && !Host->bReadOnly) {
    Inside->AddSlot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[
        SAssignNew(Parts->AddControl, SVerticalBox) +
        SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[
            SAssignNew(Parts->AddButton, SShopButton).Context(Ui).Look(EditorParts::AddButtonLook(*Ui)).OnClicked_Lambda([this, Index] {
              const FSlotParts& Own = *Slots[Index];
              if (!Own.bMenu) {
                Host->Send(cl::view::EditorAdd{Path, Own.Slot, Own.OnlyBlock});
              } else if (Host->IsMenuAt(Path, Own.Slot)) {
                // A click on the same button closes its menu; the focus stays.
                Host->CloseMenu(false);
              } else {
                Host->OpenMenu(Path, Own.Slot);
              }
            })]];
  }
  // 2 px in, a 1 px line on the left, 9 px to the children; an empty slot has neither line nor padding.
  Column->AddSlot().AutoHeight().Padding(2.f, 0.f, 0.f, 0.f)[SAssignNew(Parts->BodyBox, SShopBox)[SAssignNew(Parts->BodyPadding, SBox)[Inside]]];
  return Column;
}

void SEditorCard::UpdateSlot(const cl::view::EditorSlot& Slot, int32 Index) {
  if (!Slots[Index]) return;  // an empty slot of a read-only form is not drawn
  FSlotParts& Parts = *Slots[Index];
  const FCyberlaneUiStyle& Style = Host->Style();
  if (Parts.Title) {
    Parts.Title->Show(Slot.title);
    Parts.Doc->Show(Slot.doc);
    Parts.Doc->ShowTip(Slot.doc);
    Parts.Required->SetVisibility(Slot.required && Slot.children.empty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
  }
  if (Parts.Broken) Parts.Broken->Show(Slot.broken);
  const bool bEmpty = Slot.children.empty() && Slot.broken.empty();
  FShopBoxLook Line;
  if (!bEmpty && !Slot.plain) Line.LeftLine = Slot.error.empty() ? Style.CLine : Style.CBad;
  if (!(Parts.BodyBox->GetLook().LeftLine == Line.LeftLine)) Parts.BodyBox->SetLook(Line);
  Parts.BodyPadding->SetPadding(FMargin(bEmpty || Slot.plain ? 0.f : 9.f, 0.f, 0.f, 0.f));
  if (!Parts.AddButton) return;

  // One choice: the view's `+ Add <block>` adds at once. Several: `+ Add` opens the menu.
  if (Parts.bMenu) {
    Parts.AddButton->SetText(FText::FromString(TEXT("+ Add")));
  } else {
    Parts.AddButton->Show(Slot.addLabel);
  }
  if (Parts.AddTip.Set(Slot.title)) {
    CyberlaneTooltip::SetText(*Parts.AddButton, FText::FromString(FString::Printf(TEXT("Add to \"%s\""), *CyberlaneUiText::String(Slot.title))));
  }
  const bool bOpen = Parts.bMenu && Host->IsMenuAt(Path, Parts.Slot);
  if (bOpen && !Parts.Menu) {
    Parts.AddControl->AddSlot().AutoHeight()[SAssignNew(Parts.Menu, SEditorAddMenu, Path, Parts.Slot).Host(Host)];
    Host->MenuControl = Parts.AddControl;
    Host->MenuButton = Parts.AddButton;
    Parts.bMenuFocusPending = false;
  } else if (!bOpen && Parts.Menu) {
    Parts.AddControl->RemoveSlot(Parts.Menu.ToSharedRef());
    Parts.Menu.Reset();
  }
  if (!Parts.Menu) return;
  Parts.Menu->Set(Slot.accepts);
  // The first item takes the focus once the menu has been laid out (the frame after it was made).
  if (Parts.bMenuFocusPending && Host->bMenuWantsFocus) {
    Host->bMenuWantsFocus = false;
    Parts.Menu->FocusFirst();
    Host->Reveal(Parts.Menu.ToSharedRef());
  }
  Parts.bMenuFocusPending = true;
}

void SEditorCard::Rebuild(const cl::view::EditorCard& Card) {
  const FCyberlaneUiStyle& Style = Host->Style();
  const FCyberlaneUiContext* Ui = Host->Env->Ui;
  // Any rebuild of the cards closes an open add menu; the focus is not moved.
  if (bBuilt) Host->CloseMenu(false);
  Body->ClearChildren();
  Body->AddSlot().AutoHeight()[MakeHead(Card)];
  Summary.Reset();
  Unknown.Reset();
  Errors.Reset();
  HintLine.Reset();
  InertToggle.Reset();
  InertBox.Reset();
  ParamOrder.Reset();
  ParamModel.Reset();
  Slots.Reset();
  if (!Card.unknown.empty()) {
    // An entry the server does not know: only its title, the head controls and this text.
    Params.Reset();
    Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[SAssignNew(Unknown, SShopLabel).Font(Style.Text(12.f)).ColorAndOpacity(Style.CInk2).AutoWrapText(true)];
    return;
  }
  Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[SAssignNew(Summary, SShopLabel).Font(Style.Text(12.f)).ColorAndOpacity(Style.CInk2).AutoWrapText(true)];
  Body->AddSlot().AutoHeight()[SAssignNew(Errors, SEditorBullets).Host(Host)];

  // The settings: those in effect in the grid, the others folded under it. A setting keeps its widget (and with it
  // the state of its scaling box) while it keeps its name, kind and place.
  TMap<FString, TSharedPtr<SEditorParam>> Kept = MoveTemp(Params);
  Params.Reset();
  const TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
  const TSharedRef<SVerticalBox> Folded = SNew(SVerticalBox);
  InertCount = 0;
  for (const bool bInertPass : {false, true}) {
    for (int32 Index = 0; Index < static_cast<int32>(Card.params.size()); ++Index) {
      const cl::view::EditorParam& Param = Card.params[Index];
      if (Param.inert.empty() == bInertPass) continue;
      const FString Key = CyberlaneUiText::String(Param.param) + (bInertPass ? TEXT("!") : TEXT(""));
      TSharedPtr<SEditorParam> Widget;
      if (const TSharedPtr<SEditorParam>* Old = Kept.Find(Key); Old && (*Old)->Kind() == Param.kind) Widget = *Old;
      if (!Widget) {
        SAssignNew(Widget, SEditorParam, Param, Path).Host(Host).OnHint_Lambda([this](const FText& Hint) {
          // The line keeps the last setting's hint; it has no height before the first.
          if (!HintLine) return;
          HintLine->SetText(Hint);
          HintLine->SetVisibility(Hint.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
        });
      }
      Params.Add(Key, Widget);
      ParamOrder.Add(Widget);
      ParamModel.Add(Index);
      SVerticalBox& Into = bInertPass ? *Folded : *Grid;
      Into.AddSlot().AutoHeight().Padding(0.f, Into.NumSlots() == 0 ? 0.f : 3.f, 0.f, 0.f)[Widget.ToSharedRef()];
      InertCount += bInertPass ? 1 : 0;
    }
  }
  if (Grid->NumSlots() > 0) Body->AddSlot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)[Grid];
  if (InertCount > 0) {
    FShopBoxLook Fold;
    Fold.TopLine = Style.CLine;
    Body->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[
        SNew(SShopBox).Look(Fold).Padding(FMargin(0.f, 3.f, 0.f, 0.f))[
            SNew(SVerticalBox) +
            SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[
                SAssignNew(InertToggle, SShopButton)
                    .Context(Ui)
                    .Look(EditorParts::QuietLook(*Ui, 18.f, 2.f, EditorCard::SmallPx))
                    .Text(FText::FromString(FString::Printf(TEXT("Not in effect here (%d)"), InertCount)))
                    .OnClicked_Lambda([this] { bInertOpen = !bInertOpen; })] +
            SVerticalBox::Slot().AutoHeight()[SAssignNew(InertBox, SBox)[Folded]]]];
    CyberlaneTooltip::SetText(*InertToggle, FText::FromString(TEXT("Settings that do nothing in this combination; open to see why")));
  }
  Body->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[
      SAssignNew(HintLine, SShopLabel).Font(Style.Text(EditorCard::SmallPx)).ColorAndOpacity(Style.CInk2).AutoWrapText(true).Visibility(EVisibility::Collapsed)];

  Slots.SetNum(static_cast<int32>(Card.slots.size()));
  for (int32 Index = 0; Index < Slots.Num(); ++Index) {
    const cl::view::EditorSlot& Slot = Card.slots[Index];
    // While the form is read-only an empty slot is not drawn at all.
    if (Host->bReadOnly && Slot.children.empty() && Slot.broken.empty()) continue;
    Body->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[MakeSlot(Slot, Index)];
  }
}

void SEditorCard::Update(const cl::view::EditorCard& Card, const cl::view::EditorDraft& Draft) {
  const FCyberlaneUiStyle& Style = Host->Style();
  if (Path != Card.path) Path.assign(Card.path);
  bRoot = Card.path == "root";
  Depth = Card.depth;
  bErrors = !Card.errors.empty();
  bUnknown = !Card.unknown.empty();
  Edge = EditorParts::EdgeColour(Style, Card.category, bRoot);
  const uint32 Now = EditorCard::StructureOf(Card, Host->bReadOnly);
  if (!bBuilt || Now != Structure) {
    Rebuild(Card);
    Structure = Now;
    bBuilt = true;
  }
  // The draft names the card that flashes after the last change.
  if (Draft.flashPath == Card.path) {
    if (Draft.flashAt != FlashAt) Host->Reveal(AsShared());
    FlashAt = Draft.flashAt;
    bFlashNew = Draft.flashNew;
  } else {
    FlashAt = -1.;
  }

  Title->Show(Card.title);
  if (PartialBadgeWidget && KeptPartialTip.Set(Card.partialTip)) CyberlaneTooltip::SetText(*PartialBadgeWidget, KeptPartialTip.Get());
  if (Category) {
    Category->Show(Card.category);
    Category->SetColorAndOpacity(Edge);
  }
  if (Cost) Cost->Show(Card.cost);
  if (UpButton) {
    UpButton->SetEnabled(Card.canMoveUp);
    DownButton->SetEnabled(Card.canMoveDown);
  }
  if (RemoveButton) {
    RemoveButton->SetEnabled(Card.canRemove);
    if (KeptRemoveTip.Set(Card.removeTip)) {
      CyberlaneTooltip::SetText(*RemoveButton, Card.removeTip.empty() ? FText::FromString(TEXT("Remove")) : KeptRemoveTip.Get());
    }
  }
  if (bUnknown) {
    Unknown->Show(Card.unknown);
    return;
  }
  Summary->Show(Card.summary);
  Errors->Set(Card.errors);
  for (int32 Index = 0; Index < ParamOrder.Num(); ++Index) ParamOrder[Index]->Update(Card.params[ParamModel[Index]]);
  if (InertBox) InertBox->SetVisibility(bInertOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
  for (int32 Index = 0; Index < Slots.Num(); ++Index) UpdateSlot(Card.slots[Index], Index);
}

void SEditorCard::FlashNow() {
  OwnFlashAt = EditorParts::AppSeconds();
}

bool SEditorCard::Focus(cl::view::Text Field) {
  if (Field == "type" && TypeSelect) {
    TypeSelect->TakeFocus();
    return true;
  }
  if (Field == "up" && UpButton) {
    UpButton->TakeFocus();
    return true;
  }
  if (Field == "down" && DownButton) {
    DownButton->TakeFocus();
    return true;
  }
  if (Field.substr(0, 2) == "p:") {
    const FString Name = CyberlaneUiText::String(Field.substr(2));
    const TSharedPtr<SEditorParam>* Found = Params.Find(Name);
    if (!Found) Found = Params.Find(Name + TEXT("!"));
    if (Found) {
      (*Found)->TakeFocus();
      return true;
    }
  }
  return false;
}

int32 SEditorCard::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                           int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
  const FCyberlaneUiStyle& Style = Host->Style();
  const FShopPalette& P = FShopPalette::Get();
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const ShopPaint::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, Opacity};
  const ShopPaint::FPaint Lines{OutDrawElements, LayerId + 1, AllottedGeometry, Opacity};
  const FSlateRect Rect = ShopPaint::Whole(AllottedGeometry);
  // Depth 0 on the panel colour, depth 1 raised, every deeper level on the panel colour again.
  const FLinearColor& Fill = bErrors ? P.CardErrorFill : Depth == 1 ? Style.CRaised : Style.CPanel;
  if (bErrors) ShopPaint::Box(Paint, Rect.ExtendBy(1.f), FLinearColor::Transparent, P.CardErrorRing, 1.f, 0.f);
  ShopPaint::Box(Paint, Rect, Fill, bErrors ? Style.CBad : Style.CLine, 1.f, 0.f);
  ShopPaint::VLine(Lines, 0.f, 0.f, Rect.GetSize().Y, bErrors || bUnknown ? Style.CBad : Edge, EditorCard::EdgeWidth);
  const int32 Top = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
  // A card just added: its edge colour for 900 ms. Moved, retyped or shown by the banner: gold for 650 ms.
  const ShopPaint::FPaint Over{OutDrawElements, Top + 1, AllottedGeometry, Opacity};
  if (FlashAt >= 0.) {
    const double Length = bFlashNew ? EditorCard::NewFlashSeconds : EditorCard::ChangeFlashSeconds;
    EditorParts::PaintFlash(Over, Rect, bFlashNew ? Edge : Style.CGold, EditorParts::EaseOut(static_cast<float>((Host->Now - FlashAt) / Length)));
  }
  if (OwnFlashAt >= 0.) {
    EditorParts::PaintFlash(Over, Rect, Style.CGold,
                            EditorParts::EaseOut(static_cast<float>((EditorParts::AppSeconds() - OwnFlashAt) / EditorCard::ChangeFlashSeconds)));
  }
  return Top + 1;
}
