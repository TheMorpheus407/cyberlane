// One panel of the sheet (SheetPanel.h): frame, head, and the flat list of rows laid into containers by depth.
// Design: docs/unreal/modules/ui/shop.md, section SheetPanel.cpp ("Laying rows out by depth", "Row identity, scroll
// and focus across updates", "The keyboard cursor").
// Browser reference: packages/client/src/shop/sheetView.ts, sheetRows.ts, sheetDrawers.ts, ui/shop.css, shop-drawers.css.
#include "SheetPanel.h"

#include "Common/SScroll.h"
#include "Framework/Application/SlateApplication.h"
#include "Rows.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace SheetPanel {
namespace {
using cl::view::RowKind;
using cl::view::ShopRow;

uint32 HashOf(cl::view::Text Value) {
  return FCrc::MemCrc32(Value.data(), static_cast<int32>(Value.size()));
}

// What the containers depend on: which rows there are, in which order, how deep, in which list, open or closed.
uint32 StructureOf(cl::view::List<ShopRow> Rows) {
  uint32 Hash = static_cast<uint32>(Rows.size());
  for (const ShopRow& Row : Rows) {
    Hash = HashCombineFast(Hash, HashOf(Row.key));
    Hash = HashCombineFast(Hash, HashOf(Row.list));
    Hash = HashCombineFast(Hash, static_cast<uint32>(Row.kind) | static_cast<uint32>(Row.depth) << 8 | (Row.expanded ? 1u << 16 : 0u));
  }
  return Hash;
}

TSharedRef<SShopRow> Make(FShopEnv& Env, const ShopRow& Row) {
  switch (Row.kind) {
    case RowKind::GroupHeader: return ShopRows::MakeGroupHeader(Env, Row);
    case RowKind::Stat: return ShopRows::MakeStat(Env, Row);
    case RowKind::EmptySlot: return ShopRows::MakeEmptySlot(Env, Row);
    case RowKind::FamilyBar: return ShopRows::MakeFamilyBar(Env, Row);
    case RowKind::FamilyHeading: return ShopRows::MakeFamilyHeading(Env, Row);
    case RowKind::Starter: return ShopRows::MakeStarter(Env, Row);
    case RowKind::Equipped: return ShopRows::MakeEquipped(Env, Row);
    case RowKind::Innate: return ShopRows::MakeInnate(Env, Row);
    case RowKind::SelectorStrip: return ShopRows::MakeSelectorStrip(Env, Row);
    case RowKind::Selector: return ShopRows::MakeSelector(Env, Row);
    case RowKind::SelectorOption: return ShopRows::MakeSelectorOption(Env, Row);
    case RowKind::SectionTitle: return ShopRows::MakeSectionTitle(Env, Row);
    case RowKind::RechargeSource: return ShopRows::MakeRechargeSource(Env, Row);
    case RowKind::Effect: return ShopRows::MakeEffect(Env, Row);
    case RowKind::StepRow: return ShopRows::MakeStepRow(Env, Row);
    case RowKind::Removal: return ShopRows::MakeRemoval(Env, Row);
    case RowKind::Choice: return ShopRows::MakeChoice(Env, Row);
    case RowKind::Actions: return ShopRows::MakeActions(Env, Row);
    case RowKind::Search: return ShopRows::MakeSearch(Env, Row);
    case RowKind::Note: return ShopRows::MakeNote(Env, Row);
  }
  return ShopRows::MakeNote(Env, Row);
}

// SSheetPanel's Panel argument for the passives.
constexpr int32 PassivesPanel = 2;

bool IsInside(const SWidget* Widget, const SWidget& Ancestor) {
  for (; Widget; Widget = Widget->GetParentWidget().Get()) {
    if (Widget == &Ancestor) return true;
  }
  return false;
}

// A container around the children of a row, with its own vertical box to lay them into.
TSharedRef<SWidget> Around(const FShopBoxLook& Look, const FMargin& Padding, const TSharedRef<SVerticalBox>& Children) {
  return SNew(SShopBox).Look(Look).Padding(Padding)[Children];
}
}  // namespace
}  // namespace SheetPanel

void SSheetPanel::Construct(const FArguments& InArgs) {
  Env = InArgs._Env;
  Panel = InArgs._Panel;
  const FShopPalette& P = FShopPalette::Get();
  const FCyberlaneUiStyle& Style = Env->Style();
  constexpr float PanelRadius = 5.f;
  FShopBoxLook Frame;
  Frame.Gradient = &P.PanelBg;
  Frame.Border = P.PanelRim;
  Frame.TopLine = P.PanelTopLine;
  Frame.Glow = &P.PanelGlow;
  Frame.Round(PanelRadius);
  FShopBoxLook Head;
  Head.Gradient = &P.PanelHead;
  Head.BottomLine = P.Rim;
  Head.Radii = FVector4(PanelRadius, PanelRadius, 0., 0.);
  const TSharedRef<SShopIcon> Icon = SNew(SShopIcon).Context(Env->Ui).Size(Env->Vh(20.f, 2.4f, 28.f)).Frame(EShopIconFrame::Stat);
  Icon->Show(cl::view::Text(TCHAR_TO_UTF8(*InArgs._Icon)));
  ChildSlot[SNew(SShopBox).Look(Frame).Padding(FMargin(1.f))[
      SNew(SVerticalBox) +
      SVerticalBox::Slot().AutoHeight()[
          SNew(SShopBox).Look(Head).Padding(FMargin(Env->Vw(9.f, 0.85f, 14.f), Env->Vh(4.f, 0.55f, 8.f)))[
              SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Env->Vw(7.f, 0.6f, 10.f), 0.f)[Icon] +
              SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[
                  SNew(STextBlock).Text(InArgs._Title).Font(Style.Text(Env->Vw(14.f, 1.15f, 20.f), 750, -0.02f)).ColorAndOpacity(Style.CInk)]]] +
      SVerticalBox::Slot().FillHeight(1.f)[
          SAssignNew(Scroll, SCyberlaneScroll).Context(Env->Ui).IsContained(true)[
              SAssignNew(ListHost, SBox).Padding(FMargin(Env->Vw(6.f, 0.6f, 10.f), Env->Vh(3.f, 0.35f, 6.f)))]]]];
}

void SSheetPanel::Update(cl::view::List<cl::view::ShopRow> Rows) {
  // The layout of the last rebuild exists now: the focus and the cursor's row go where they belong.
  if (const TSharedPtr<SWidget> Refocus = RefocusAfterLayout.Pin()) FSlateApplication::Get().SetKeyboardFocus(Refocus, RefocusCause);
  RefocusAfterLayout.Reset();
  if (const TSharedPtr<SShopRow> Row = RevealAfterLayout.Pin()) Reveal(Row.ToSharedRef(), cl::view::Text(TCHAR_TO_UTF8(*RevealList)));
  RevealAfterLayout.Reset();

  const uint32 Now = SheetPanel::StructureOf(Rows);
  const bool bRebuild = !bBuilt || Now != Structure;
  if (bRebuild) {
    Structure = Now;
    bBuilt = true;
    Rebuild(Rows);
  }
  for (int32 Index = 0; Index < Ordered.Num(); ++Index) Ordered[Index]->Update(Rows[Index]);
  Follow(Rows, bRebuild);
}

TSharedRef<SShopRow> SSheetPanel::RowFor(const cl::view::ShopRow& Row, FKept& Kept) {
  const FString Key = CyberlaneUiText::String(Row.key);
  TSharedPtr<SShopRow> Widget;
  // A key keeps its widget while it keeps its kind.
  if (const TSharedPtr<SShopRow>* Old = Kept.Find(Key); Old && (*Old)->Kind() == Row.kind) Widget = *Old;
  if (!Widget) {
    Widget = SheetPanel::Make(*Env, Row);
    Widget->SetPanel(Panel);
    // Its kind and key are known before its first Show, for the containers that ask.
    Widget->Update(Row);
  }
  ByKey.Add(Key, Widget);
  Ordered.Add(Widget);
  return Widget.ToSharedRef();
}

TSharedRef<SWidget> SSheetPanel::InnerList(cl::view::Text List, const TSharedRef<SVerticalBox>& Content) {
  const FShopPalette& P = FShopPalette::Get();
  const FString Name = CyberlaneUiText::String(List);
  ListsSeen.Add(Name);
  TSharedPtr<SCyberlaneScroll>& Kept = Lists.FindOrAdd(Name);
  if (Kept) {
    Kept->SetContent(Content);
  } else {
    // An inner list at its end lets the wheel on to the panel around it.
    Kept = SNew(SCyberlaneScroll).Context(Env->Ui).IsContained(false)[Content];
  }
  const auto StartsWith = [List](cl::view::Text Prefix) { return List.substr(0, Prefix.size()) == Prefix; };
  if (StartsWith("tray:")) {
    FShopBoxLook Tray;
    Tray.Fill = P.TrayFill;
    Tray.Border = P.Rim;
    Tray.Round(3.f);
    return SNew(SBox).Padding(FMargin(0.f, 4.f, 0.f, 0.f))[
        SNew(SShopBox).Look(Tray).Padding(FMargin(5.f, 4.f))[SNew(SBox).MaxDesiredHeight(Env->Vh(140.f, 24.f, 240.f))[Kept.ToSharedRef()]]];
  }
  if (Panel == SheetPanel::PassivesPanel && List == "drawer:passives") {
    // The passives on offer take what the panel shows under the drawer's toggle and its family chips, so that the
    // whole drawer stands in the panel at whatever height the player gave it (SheetSplit.h); two rows at the least.
    const float Above = Env->Vh(64.f, 6.f, 78.f), Least = Env->Vh(90.f, 8.f, 104.f);
    return SNew(SBox).MaxDesiredHeight(TAttribute<FOptionalSize>::CreateLambda([this, Above, Least] {
      return FOptionalSize(FMath::Max(Least, static_cast<float>(Scroll->GetCachedGeometry().GetLocalSize().Y) - Above));
    }))[Kept.ToSharedRef()];
  }
  // A starter or add-effect list; a recharge add list; else a scaling list.
  const float MaxHeight = StartsWith("drawer:") ? Env->Vh(180.f, 32.f, 340.f) : StartsWith("rch:") ? Env->Vh(130.f, 20.f, 200.f) : Env->Vh(90.f, 17.f, 180.f);
  return SNew(SBox).MaxDesiredHeight(MaxHeight)[Kept.ToSharedRef()];
}

void SSheetPanel::Lay(SVerticalBox& Box, cl::view::List<cl::view::ShopRow> Rows, int32 Begin, int32 End, cl::view::Text InList, FKept& Kept) {
  using cl::view::RowKind;
  const FShopPalette& P = FShopPalette::Get();
  const FLinearColor Clear = FLinearColor::Transparent;
  bool bFirstHeading = true;
  int32 I = Begin;
  while (I < End) {
    const cl::view::ShopRow& Row = Rows[I];
    // A run of rows of one inner list (with what hangs under them) gets the list's own box and scroll.
    if (!Row.list.empty() && Row.list != InList) {
      int32 J = I + 1;
      while (J < End && (Rows[J].list == Row.list || Rows[J].depth > Row.depth)) ++J;
      const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);
      Lay(*Content, Rows, I, J, Row.list, Kept);
      Box.AddSlot().AutoHeight()[InnerList(Row.list, Content)];
      I = J;
      continue;
    }
    // A row's children: the rows after it that lie deeper.
    int32 J = I + 1;
    while (J < End && Rows[J].depth > Row.depth) ++J;
    const bool bChildren = J > I + 1;
    const TSharedRef<SShopRow> Widget = RowFor(Row, Kept);
    const auto Children = [&]() {
      const TSharedRef<SVerticalBox> Inner = SNew(SVerticalBox);
      Lay(*Inner, Rows, I + 1, J, InList, Kept);
      return Inner;
    };
    Widget->SetHeadLine(Clear);

    if (Row.kind == RowKind::SelectorStrip) {
      // The pills that follow a strip are laid out inside it, side by side.
      TArray<TSharedRef<SShopRow>> Pills;
      int32 K = I + 1;
      for (; K < End && Rows[K].kind == RowKind::Selector && Rows[K].depth == Row.depth; ++K) Pills.Add(RowFor(Rows[K], Kept));
      Widget->SetStripPills(Pills);
      Box.AddSlot().AutoHeight()[Widget];
      I = K;
      continue;
    }

    const bool bDrawer = bChildren && ((Row.kind == RowKind::EmptySlot && Row.expanded) || (Row.kind == RowKind::Actions && Row.depth == 0));
    if (Row.kind == RowKind::Equipped && Row.expanded && bChildren) {
      // The row and its drawer form one block.
      FShopBoxLook Block;
      Block.Fill = P.BlockFill;
      Block.Border = P.Line;
      Block.Round(4.f);
      FShopBoxLook Drawer;
      Drawer.Fill = P.DrawerBg;
      Drawer.TopLine = P.DrawerTopLine;
      Drawer.LeftLine = P.Rim;
      Drawer.LeftLineWidth = 2.f;
      Drawer.Radii = FVector4(0., 0., 3., 3.);
      Widget->SetHeadLine(P.Line);
      Box.AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[
          SNew(SShopBox).Look(Block).Padding(FMargin(1.f))[
              SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Widget] +
              SVerticalBox::Slot().AutoHeight().Padding(3.f, 0.f, 3.f, 3.f)[
                  SheetPanel::Around(Drawer, FMargin(Env->Vw(12.f, 1.f, 18.f), 2.f, 6.f, 4.f), Children())]]];
    } else if (bDrawer) {
      // The same drawer with 4 px above its rows and no block around the row.
      FShopBoxLook Drawer;
      Drawer.Fill = P.DrawerBg;
      Drawer.TopLine = P.DrawerTopLine;
      Drawer.LeftLine = P.Rim;
      Drawer.LeftLineWidth = 2.f;
      Drawer.Radii = FVector4(0., 0., 3., 3.);
      Box.AddSlot().AutoHeight()[Widget];
      Box.AddSlot().AutoHeight().Padding(3.f, 0.f, 3.f, 3.f)[SheetPanel::Around(Drawer, FMargin(Env->Vw(12.f, 1.f, 18.f), 4.f, 6.f, 4.f), Children())];
    } else if (Row.kind == RowKind::Effect) {
      if (Row.expanded && bChildren) {
        FShopBoxLook Block;
        Block.Fill = P.EffectFill;
        Block.Border = P.EffectBorder;
        Block.Round(3.f);
        FShopBoxLook Inside;
        Inside.LeftLine = P.RimSoft;
        Inside.LeftLineWidth = 2.f;
        Widget->SetHeadLine(P.EffectHeadLine);
        Box.AddSlot().AutoHeight().Padding(0.f, 3.f)[
            SNew(SShopBox).Look(Block).Padding(FMargin(1.f))[
                SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Widget] +
                SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 2.f, 2.f)[SheetPanel::Around(Inside, FMargin(12.f, 2.f, 4.f, 4.f), Children())]]];
      } else {
        Box.AddSlot().AutoHeight().Padding(0.f, 2.f)[Widget];
      }
    } else if (Row.kind == RowKind::StepRow && bChildren) {
      // Its scaling rows, its scaling toggle and list.
      FShopBoxLook Inside;
      Inside.LeftLine = P.LineSoft;
      Box.AddSlot().AutoHeight()[Widget];
      Box.AddSlot().AutoHeight().Padding(6.f, 1.f, 0.f, 2.f)[SheetPanel::Around(Inside, FMargin(14.f, 0.f, 0.f, 0.f), Children())];
    } else if (bChildren && Row.depth >= 1 && !ShopRows::InTray(Row) &&
               (Row.kind == RowKind::SectionTitle || Row.kind == RowKind::Actions || Row.kind == RowKind::FamilyBar || Row.kind == RowKind::RechargeSource)) {
      // An add list (recharge sources, effects, tuning) hangs under the line that opened it.
      FShopBoxLook Inside;
      Inside.LeftLine = P.LineSoft;
      Box.AddSlot().AutoHeight()[Widget];
      Box.AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[SheetPanel::Around(Inside, FMargin(6.f, 0.f, 0.f, 0.f), Children())];
    } else {
      // 2 px above a body group but the first (1 px under the low breakpoint); 4 px above a family heading but the first.
      float Above = 0.f;
      if (Row.kind == RowKind::GroupHeader && I > Begin) Above = Env->IsLow() ? 1.f : 2.f;
      if (Row.kind == RowKind::FamilyHeading) {
        Above = bFirstHeading ? 0.f : 4.f;
        bFirstHeading = false;
      }
      Box.AddSlot().AutoHeight().Padding(0.f, Above, 0.f, 0.f)[Widget];
      if (bChildren) Lay(Box, Rows, I + 1, J, InList, Kept);
    }
    I = J;
  }
}

void SSheetPanel::Rebuild(cl::view::List<cl::view::ShopRow> Rows) {
  using cl::view::RowKind;
  const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
  const bool bFocusWasInside = Focused && SheetPanel::IsInside(Focused.Get(), *this);

  FKept Kept = MoveTemp(ByKey);
  ByKey.Reset();
  Ordered.Reset();
  ListsSeen.Reset();
  const TSharedRef<SVerticalBox> Root = SNew(SVerticalBox);
  Lay(*Root, Rows, 0, static_cast<int32>(Rows.size()), {}, Kept);
  ListHost->SetContent(Root);
  for (auto It = Lists.CreateIterator(); It; ++It) {
    if (!ListsSeen.Contains(It.Key())) It.RemoveCurrent();
  }

  // The refund pop opens upwards on the last stat of the body and on the last Program or passive of a panel when it
  // is not also the first: there is no room under it.
  int32 Last = INDEX_NONE, Tops = 0;
  for (int32 Index = 0; Index < Ordered.Num(); ++Index) {
    Ordered[Index]->SetPopAbove(false);
    const bool bTop = Rows[Index].depth == 0 && (Rows[Index].kind == RowKind::Stat || Rows[Index].kind == RowKind::Equipped);
    if (!bTop) continue;
    Last = Index;
    ++Tops;
  }
  if (Last != INDEX_NONE && (Tops > 1 || Rows[Last].kind == RowKind::Stat)) Ordered[Last]->SetPopAbove(true);

  // The focus stays where it was when its widget is still here; a removed row hands it to the panel.
  if (bFocusWasInside) {
    if (SheetPanel::IsInside(Focused.Get(), *this)) {
      RefocusAfterLayout = Focused;
      RefocusCause = EFocusCause::SetDirectly;
    } else {
      FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
    }
  }
}

SCyberlaneScroll* SSheetPanel::ListScroll(cl::view::Text List) const {
  if (List.empty()) return nullptr;
  const TSharedPtr<SCyberlaneScroll>* Found = Lists.Find(CyberlaneUiText::String(List));
  return Found ? Found->Get() : nullptr;
}

void SSheetPanel::Reveal(const TSharedRef<SShopRow>& Row, cl::view::Text List) {
  if (SCyberlaneScroll* Inner = ListScroll(List)) Inner->ScrollIntoView(Row);
  Scroll->ScrollIntoView(Row);
}

void SSheetPanel::Follow(cl::view::List<cl::view::ShopRow> Rows, bool bRebuilt) {
  // The row with the cursor takes the keyboard focus when the cursor moved to it, and is brought into view.
  int32 Active = INDEX_NONE;
  for (int32 Index = 0; Index < Ordered.Num() && Active == INDEX_NONE; ++Index) {
    if (Rows[Index].active) Active = Index;
  }
  const cl::view::Text NewKey = Active == INDEX_NONE ? cl::view::Text() : Rows[Active].key;
  if (NewKey != ActiveKey) {
    ActiveKey.assign(NewKey);
    if (Active != INDEX_NONE) {
      const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
      // While the player types into a field the cursor may move under him (the filter); the focus stays in the
      // field unless he asked for the move.
      const bool bTyping = Focused && Focused->GetType() == FName(TEXT("SEditableText"));
      if (Env->bCursorWanted || !bTyping) {
        const TSharedRef<SShopRow> Row = Ordered[Active].ToSharedRef();
        const EFocusCause Cause = Env->bCursorByPointer ? EFocusCause::Mouse : EFocusCause::Navigation;
        if (bRebuilt) {
          RefocusAfterLayout = Row;
          RefocusCause = Cause;
          RevealAfterLayout = Row;
          RevealList = CyberlaneUiText::String(Rows[Active].list);
        } else {
          FSlateApplication::Get().SetKeyboardFocus(Row, Cause);
          Reveal(Row, Rows[Active].list);
        }
      }
    }
  }

  const auto IndexOf = [&](const std::string& Key) {
    for (int32 Index = 0; Index < Ordered.Num(); ++Index) {
      if (Rows[Index].key == Key) return Index;
    }
    return static_cast<int32>(INDEX_NONE);
  };
  // The player changed a list's filter (a family chip, a search box): the list under that row jumps to its top.
  if (!Env->ListTopUnder.empty()) {
    if (const int32 Index = IndexOf(Env->ListTopUnder); Index != INDEX_NONE) {
      for (int32 Next = Index + 1; Next < Ordered.Num(); ++Next) {
        if (Rows[Next].list.empty()) continue;
        if (SCyberlaneScroll* Inner = ListScroll(Rows[Next].list)) Inner->ScrollToTop();
        break;
      }
      Env->ListTopUnder.clear();
    }
  }
  // Arrow Down in a list's search box: the cursor goes to the first row after it that can have it.
  if (!Env->CursorFirstUnder.empty()) {
    if (const int32 Index = IndexOf(Env->CursorFirstUnder); Index != INDEX_NONE) {
      for (int32 Next = Index + 1; Next < Ordered.Num(); ++Next) {
        if (!Rows[Next].navigable) continue;
        Env->MoveCursor(cl::view::ShopFocusRow{std::string(Rows[Next].key)}, false);
        break;
      }
      Env->CursorFirstUnder.clear();
    }
  }
  // Home and End scroll the list the row is in.
  if (!Env->ListEndOf.empty()) {
    if (const int32 Index = IndexOf(Env->ListEndOf); Index != INDEX_NONE) {
      SCyberlaneScroll* Inner = ListScroll(Rows[Index].list);
      SCyberlaneScroll& Target = Inner ? *Inner : *Scroll;
      if (Env->bListToEnd) {
        Target.ScrollToEnd();
      } else {
        Target.ScrollToTop();
      }
      Env->ListEndOf.clear();
    }
  }
}

FReply SSheetPanel::OnKeyDown(const FGeometry&, const FKeyEvent& Event) {
  // The panel itself has the focus only after the row that had it was removed: the arrows find the rows again.
  if (!HasKeyboardFocus()) return FReply::Unhandled();
  if (Event.GetKey() == EKeys::Down || Event.GetKey() == EKeys::Up) {
    Env->MoveCursor(cl::view::ShopNavigate{Event.GetKey() == EKeys::Down ? 1 : -1, false, false}, false);
    return FReply::Handled();
  }
  return FReply::Unhandled();
}
