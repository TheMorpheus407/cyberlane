// The Scripts tile of the shelf: its title, its note and the chosen package's level badge, and its body: the room's
// level, what a running match locked, the chosen package in full, the library's list (play by hand, the examples
// that ship with the game, the player's own), the actions (a new script, a package from this computer), the editor
// and the fold on what levels are worth. Everything shown is the view's (Frame::scripts, client/scripts/panel.cpp).
// Design: docs/unreal/modules/ui/menus.md, section ScriptsPanel.cpp (the closed tile). Browser reference:
// scripts/lobbyPanel.ts, scripts/scripts.css.
#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SFold.h"
#include "Common/SScroll.h"
#include "Common/STooltip.h"
#include "Common/UiBrushes.h"
#include "LevelBadge.h"
#include "MenuParts.h"
#include "MenuPieces.h"
#include "ScriptParts.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace ScriptsPanel {

using namespace CyberlaneMenu;

// scripts.css, px.
constexpr float ListMaxHeight = 300.f;
constexpr float RowMinHeight = 40.f;
constexpr float UseWidth = 58.f;
constexpr float RowPx = 11.f;
constexpr float GroupTracking = 0.08f;
constexpr float Inset = 2.f;
constexpr float PathFieldWidth = 340.f;

FText Words(const TCHAR* Text) {
  return FText::FromString(Text);
}

std::string Utf8(const FText& Text) {
  const FTCHARToUTF8 Bytes(*Text.ToString());
  return std::string(Bytes.Get(), static_cast<size_t>(Bytes.Length()));
}

/** Shows the frame's level on the badge; no badge without a chosen package. */
void ShowBadge(SCyberlaneLevelBadge& Badge, const cl::view::ScriptsTile& Model) {
  Badge.SetLevel(Model.badge.label, Model.badge.id);
  CyberlaneTooltip::SetText(Badge, CyberlaneUiText::Text(Model.badge.tip));
  Badge.SetVisibility(Model.chosen.empty() ? EVisibility::Collapsed : EVisibility::Visible);
}

/** A block's look (`.script-chosen`, `.script-locked`): the field's fill, the strong line, a 2 px edge on the left. */
TSharedRef<SCyberlaneMenuBox> Block(const FCyberlaneUiContext& Context, FLinearColor Edge, const TSharedRef<SWidget>& Content) {
  const FCyberlaneUiStyle& S = *Context.Style;
  return SNew(SCyberlaneMenuBox)
      .Paint([Edge](const CyberlaneUiBrushes::FPaint& Paint) {
        const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
        CyberlaneUiBrushes::Fill(Paint, Style.CBg);
        CyberlaneUiBrushes::FillRect({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, FVector2D(1.f, 1.f),
                                     FVector2D(Inset, Paint.Geometry.GetLocalSize().Y - 2.f), Edge);
        return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 2, Paint.Geometry, Paint.Opacity}, 1.f, Style.CLineStrong);
      })
      .Padding(FMargin(S.S3, S.S2))[Content];
}

/** A column whose items stand a fixed gap apart; an item that is collapsed takes no room and no gap. */
struct FGapColumn {
  TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
  float Gap = 0.f;
  void Add(const TSharedRef<SWidget>& Widget) {
    SVerticalBox::FSlot* Slot = nullptr;
    Box->AddSlot().AutoHeight().Expose(Slot)[Widget];
    Items.Add({Slot, Widget});
  }
  void Settle() {
    bool bFirst = true;
    for (const FItem& Item : Items) {
      const bool bShown = Item.Widget->GetVisibility() != EVisibility::Collapsed;
      const float Top = bShown && !bFirst ? Gap : 0.f;
      if (Item.Slot->GetPadding().Top != Top) Item.Slot->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
      bFirst = bFirst && !bShown;
    }
  }

private:
  struct FItem {
    SVerticalBox::FSlot* Slot;
    TSharedRef<SWidget> Widget;
  };
  TArray<FItem> Items;
};

/** A package's row of the list (`.script-row`): the accent's wash and edge for the chosen one, raised under the pointer. */
class SRow final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SRow) : _Chosen(false), _TopLine(true) {}
  SLATE_ARGUMENT(bool, Chosen)
  SLATE_ARGUMENT(bool, TopLine)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    bChosen = InArgs._Chosen;
    bTopLine = InArgs._TopLine;
    SetHover(false);
    ChildSlot[InArgs._Content.Widget];
  }

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override {
    const FCyberlaneUiStyle& S = FCyberlaneUiStyle::Get();
    const CyberlaneUiBrushes::FPaint Paint{Out, Layer, Geometry, WidgetStyle.GetColorAndOpacityTint().A};
    if (bChosen) {
      CyberlaneUiBrushes::Fill(Paint, S.CAccentWash);
      CyberlaneUiBrushes::FillRect({Out, Layer + 1, Geometry, Paint.Opacity}, FVector2D(0.f, 0.f), FVector2D(Inset, Geometry.GetLocalSize().Y), S.CAccent);
    } else if (IsHovered()) {
      CyberlaneUiBrushes::Fill(Paint, S.CRaised);
    }
    if (bTopLine) CyberlaneUiBrushes::Outline({Out, Layer + 1, Geometry, Paint.Opacity}, 1.f, S.CLine, CyberlaneUiBrushes::ESides::Top);
    return SCompoundWidget::OnPaint(Args, Geometry, Cull, Out, Layer + 2, WidgetStyle, bParentEnabled);
  }
  bool bChosen = false, bTopLine = true;
};

class SBody final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SBody) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiContext& C = InContext;
    const FCyberlaneUiStyle& S = *C.Style;
    Column.Gap = S.S2;

    // Loading, or why the library could not be built.
    Loading.Block = Text(C, S.TSmall, 400, S.CTech);
    Loading.Block->SetAutoWrapText(true);
    Column.Add(Loading.Block.ToSharedRef());

    // In a room: "This room", its badge and what its level allows.
    const TSharedRef<STextBlock> RoomLabel = Label(C);
    RoomLabel->SetText(Words(TEXT("THIS ROOM")));
    RoomBadge = SNew(SCyberlaneLevelBadge).Context(&C);
    RoomText.Block = Text(C, S.TSmall, 400, S.CInk2);
    RoomLine = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RoomLabel] +
               SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[RoomBadge.ToSharedRef()] +
               SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[RoomText.Block.ToSharedRef()];
    Column.Add(RoomLine.ToSharedRef());

    Column.Add(MakeLocked(C));
    Column.Add(MakeChosen(C));

    Message.Block = Text(C, S.TSmall, 400, S.CTech);
    Message.Block->SetAutoWrapText(true);
    Column.Add(Message.Block.ToSharedRef());
    Storage.Block = Text(C, S.TSmall, 400, S.CBad);
    Storage.Block->SetAutoWrapText(true);
    Column.Add(Storage.Block.ToSharedRef());

    // The list.
    SAssignNew(List, SCyberlaneMenuBox)
        .Paint([](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Outline(Paint, 1.f, FCyberlaneUiStyle::Get().CLine); })
        .Padding(FMargin(1.f))[SNew(SBox).MaxDesiredHeight(ListMaxHeight)[
            SNew(SCyberlaneScroll).Context(&C).IsContained(false)[SAssignNew(Rows, SVerticalBox)]]];
    Column.Add(List.ToSharedRef());

    // The actions: a new script, a package from this computer.
    SAssignNew(Path, SCyberlaneField).Context(&C).HintText(Words(TEXT("Path on this computer, e.g. ~/scripts/my-bot")))
        .OnTextCommitted_Lambda([this](const FText& Now, ETextCommit::Type How) {
          if (How == ETextCommit::OnEnter) LoadPath();
        });
    const TSharedRef<SCyberlaneButton> Load = SNew(SCyberlaneButton).Context(&C).Text(Words(TEXT("Load"))).OnClicked_Lambda([this] { LoadPath(); });
    CyberlaneTooltip::SetText(*Load, Words(TEXT("A package folder (manifest.json and its .lua files), its manifest.json, or a single .lua file")));
    Actions = SNew(SHorizontalBox) +
              SHorizontalBox::Slot().AutoWidth()[SNew(SCyberlaneButton).Context(&C).Text(Words(TEXT("New script")))
                                                     .OnClicked_Lambda([this] { Context->Send(cl::view::ScriptNew{}); })] +
              SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[SNew(SBox).WidthOverride(PathFieldWidth)[Path.ToSharedRef()]] +
              SHorizontalBox::Slot().AutoWidth().Padding(S.S2, 0.f, 0.f, 0.f)[Load];
    Column.Add(Actions.ToSharedRef());

    Editor = MakeScriptEditor(InContext);
    Column.Add(Editor.ToSharedRef());

    // "Levels and what they are worth".
    const TSharedRef<STextBlock> AboutTitle = Label(C);
    AboutTitle->SetText(Words(TEXT("LEVELS AND WHAT THEY ARE WORTH")));
    AboutRoom.Block = Text(C, S.TSmall, 400, S.CInk2);
    AboutRoom.Block->SetAutoWrapText(true);
    Enforcement.Block = Text(C, S.TSmall, 400, S.CInk2);
    Enforcement.Block->SetAutoWrapText(true);
    SAssignNew(About, SCyberlaneFold).Context(&C)
        .OnOpenChanged_Lambda([this](bool bOpen) { Context->Send(cl::view::ScriptAbout{bOpen}); })
        .Summary()[SNew(SBox).MinDesiredHeight(24.f).VAlign(VAlign_Center)[AboutTitle]][
            SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[AboutRoom.Block.ToSharedRef()] +
            SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[
                SNew(SCyberlaneMenuBox)
                    .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                      return CyberlaneUiBrushes::FillRect(Paint, FVector2D(0.f, 0.f), FVector2D(Inset, Paint.Geometry.GetLocalSize().Y),
                                                          FCyberlaneUiStyle::Get().CLineStrong);
                    })
                    .Padding(FMargin(S.S2 + Inset, 0.f, 0.f, 0.f))[Enforcement.Block.ToSharedRef()]]];
    Column.Add(About.ToSharedRef());

    ChildSlot[Column.Box];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::ScriptsTile& M = Now.Frame->scripts;
    const FCyberlaneUiStyle& S = *Now.Style;
    // The browser loaded its script host when the tile was first opened; the client builds the library then.
    if (!M.loaded && !bAsked) {
      bAsked = true;
      Context->Send(cl::view::ScriptsOpen{true});
    }
    const bool bLoaded = M.loaded;
    const bool bLocked = M.lockedBox.shown;
    Loading.Show(bLoaded ? cl::view::Text() : !M.loadError.empty() ? M.loadError : cl::view::Text("Loading the script host..."));
    Loading.Block->SetColorAndOpacity(M.loadError.empty() ? S.CTech : S.CBad);

    RoomLine->SetVisibility(bLoaded && !M.roomLevel.label.empty() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    RoomBadge->SetLevel(M.roomLevel.label, M.roomLevel.id);
    RoomText.Show(M.roomText);

    ShowLocked(M);
    ShowChosen(M);
    const bool bOpenList = bLoaded && !bLocked;
    Message.Show(bOpenList ? M.message : cl::view::Text());
    Message.Block->SetColorAndOpacity(M.messageBad ? S.CBad : S.CTech);
    Storage.Show(bOpenList ? M.storageProblem : cl::view::Text());
    List->SetVisibility(bOpenList ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    Actions->SetVisibility(bOpenList ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (bOpenList) ShowRows(M);
    Editor->SetVisibility(bOpenList && M.editor.open ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (bOpenList && M.editor.open) Editor->Update(Now, M.editor);
    About->SetVisibility(bLoaded ? EVisibility::Visible : EVisibility::Collapsed);
    // The fold is the player's from the first frame on; the client only keeps it across a rebuilt menu.
    if (!bAboutTaken) {
      bAboutTaken = true;
      About->SetIsOpen(M.aboutOpen);
    }
    AboutRoom.Show(M.aboutRoom);
    Enforcement.Show(M.enforcement);
    Column.Settle();
  }

private:
  TSharedRef<SWidget> MakeLocked(const FCyberlaneUiContext& C) {
    const FCyberlaneUiStyle& S = *C.Style;
    const TSharedRef<STextBlock> Title = Text(C, S.TMicro, 700, S.CWarn, S.TrackLabel);
    Title->SetText(Words(TEXT("LOCKED FOR THE RUNNING MATCH")));
    LockedName.Block = Text(C, S.TBody, 700, S.CInk);
    LockedBadge = SNew(SCyberlaneLevelBadge).Context(&C);
    LockedHash.Block = SNew(STextBlock).Font(S.Mono(S.TMicro)).ColorAndOpacity(S.CInk2).AutoWrapText(true);
    CyberlaneTooltip::SetText(*LockedHash.Block, Words(TEXT("SHA-256 of the locked package")));
    LockedText.Block = Text(C, S.TSmall, 400, S.CInk2);
    LockedText.Block->SetAutoWrapText(true);
    SAssignNew(LockedRow, SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[LockedName.Block.ToSharedRef()] +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[LockedBadge.ToSharedRef()];
    Locked = Block(C, S.CWarn,
                   SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Title] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[LockedRow.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[LockedHash.Block.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[LockedText.Block.ToSharedRef()]);
    return Locked.ToSharedRef();
  }

  void ShowLocked(const cl::view::ScriptsTile& M) {
    const cl::view::ScriptLockedBox& L = M.lockedBox;
    Locked->SetVisibility(M.loaded && L.shown ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (!L.shown) return;
    LockedRow->SetVisibility(L.hasPackage ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    LockedName.Show(L.name);
    LockedBadge->SetLevel(L.level.label, L.level.id);
    LockedHash.Show(L.hash);
    LockedText.Show(L.text);
  }

  TSharedRef<SWidget> MakeChosen(const FCyberlaneUiContext& C) {
    const FCyberlaneUiStyle& S = *C.Style;
    const TSharedRef<STextBlock> Head = Text(C, S.TMicro, 700, S.CInk3, S.TrackLabel);
    Head->SetText(Words(TEXT("CHOSEN:")));
    ChosenName.Block = Text(C, S.TBody, 700, S.CInk);
    ChosenVersion.Block = Text(C, S.TSmall, 400, S.CInk2);
    ChosenBadge = SNew(SCyberlaneLevelBadge).Context(&C);
    ChosenDescription.Block = Text(C, S.TSmall, 400, S.CInk2);
    ChosenDescription.Block->SetAutoWrapText(true);
    Refusal.Block = Text(C, S.TSmall, 600, S.CBad);
    Refusal.Block->SetAutoWrapText(true);
    RefusalBox = SNew(SCyberlaneMenuBox)
                     .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                       const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
                       CyberlaneUiBrushes::Fill(Paint, Style.CBadWash);
                       return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, 1.f, Style.CBadLineAlert);
                     })
                     .Padding(FMargin(S.S2))[Refusal.Block.ToSharedRef()];
    Fits.Block = Text(C, S.TSmall, 400, S.COk);
    Fits.Block->SetAutoWrapText(true);
    Later.Block = Text(C, S.TSmall, 400, S.CInk2);
    Later.Block->SetAutoWrapText(true);
    SAssignNew(Facts, SVerticalBox);
    SAssignNew(Problems, SVerticalBox);
    Chosen = Block(C, S.CAccent,
                   SNew(SVerticalBox) +
                       SVerticalBox::Slot().AutoHeight()[
                           SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Head] +
                           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[ChosenName.Block.ToSharedRef()] +
                           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[ChosenVersion.Block.ToSharedRef()] +
                           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[ChosenBadge.ToSharedRef()]] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[ChosenDescription.Block.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[Facts.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight()[Problems.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[RefusalBox.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[Fits.Block.ToSharedRef()] +
                       SVerticalBox::Slot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[Later.Block.ToSharedRef()]);
    return Chosen.ToSharedRef();
  }

  void ShowChosen(const cl::view::ScriptsTile& M) {
    const cl::view::ScriptChosen& K = M.chosenBox;
    const bool bShown = M.loaded && !M.lockedBox.shown && K.shown;
    Chosen->SetVisibility(bShown ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (!bShown) return;
    const FCyberlaneUiStyle& S = *Context->Style;
    ChosenName.Show(K.name);
    ChosenVersion.Show(K.version);
    ChosenBadge->SetLevel(K.level.label, K.level.id);
    CyberlaneTooltip::SetText(*ChosenBadge, CyberlaneUiText::Text(K.level.tip));
    ChosenDescription.Show(K.description);
    Refusal.Show(K.refusal);
    RefusalBox->SetVisibility(K.refusal.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Fits.Show(K.fits);
    Later.Show(K.later);
    // The facts and the problems are made again when their words changed.
    std::string Signature;
    for (const cl::view::ScriptFact& F : K.facts) Signature.append(F.key).append("\t").append(F.value).push_back('\n');
    for (cl::view::Text P : K.problems) Signature.append("!").append(P).push_back('\n');
    if (Signature == FactsShown) return;
    FactsShown = Signature;
    Facts->ClearChildren();
    for (const cl::view::ScriptFact& F : K.facts) {
      const TSharedRef<STextBlock> Key = SNew(STextBlock).Font(S.Text(RowPx)).ColorAndOpacity(S.CInk3).Text(CyberlaneUiText::Text(F.key));
      const TSharedRef<STextBlock> Value = SNew(STextBlock).Font(F.mono ? S.Mono(S.TMicro) : S.Text(RowPx)).ColorAndOpacity(S.CInk2)
                                               .AutoWrapText(true).Text(CyberlaneUiText::Text(F.value));
      CyberlaneTooltip::SetText(*Value, CyberlaneUiText::Text(F.tip));
      Facts->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 1.f)[
          SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(60.f)[Key]] +
          SHorizontalBox::Slot().FillWidth(1.f).Padding(S.S3, 0.f, 0.f, 0.f)[Value]];
    }
    Problems->ClearChildren();
    for (cl::view::Text P : K.problems) {
      Problems->AddSlot().AutoHeight().Padding(0.f, S.S1, 0.f, 0.f)[
          SNew(STextBlock).Font(S.Text(S.TSmall)).ColorAndOpacity(S.CBad).AutoWrapText(true).Text(CyberlaneUiText::Text(P))];
    }
  }

  /** The rows are made again when anything a row shows changed (a choice, a package saved or removed). */
  void ShowRows(const cl::view::ScriptsTile& M) {
    std::string Signature;
    for (const cl::view::ScriptRow& R : M.rows) {
      Signature.append(R.id).append("|").append(R.group).append("|").append(R.name).append("|").append(R.level.label).append("|").append(R.description)
          .append("|").append(R.hash).append(R.chosen ? "*" : "").append(R.canUse ? "+" : "").push_back('\n');
    }
    Signature.append(M.ownNone);
    if (Signature == RowsShown) return;
    RowsShown = Signature;
    Rows->ClearChildren();
    bool bTopLine = false;
    for (const cl::view::ScriptRow& R : M.rows) {
      if (!R.group.empty()) {
        Rows->AddSlot().AutoHeight()[Group(R.group)];
        bTopLine = false;
      }
      Rows->AddSlot().AutoHeight()[Row(R, bTopLine)];
      bTopLine = true;
    }
    if (!M.ownNone.empty()) Rows->AddSlot().AutoHeight()[Group(M.ownNone)];
  }

  /** A heading of the list (`.script-group`). */
  TSharedRef<SWidget> Group(cl::view::Text Heading) {
    const FCyberlaneUiStyle& S = *Context->Style;
    return SNew(SCyberlaneMenuBox)
        .Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
          const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
          CyberlaneUiBrushes::Fill(Paint, Style.CRaised);
          return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, 1.f, Style.CLine,
                                             CyberlaneUiBrushes::ESides::Top | CyberlaneUiBrushes::ESides::Bottom);
        })
        .Padding(FMargin(S.S2, 5.f, S.S2, 4.f))[
            SNew(STextBlock).Font(S.Text(S.TMicro, 700, GroupTracking)).ColorAndOpacity(S.CInk2).Text(CyberlaneUiText::Upper(CyberlaneUiText::Text(Heading)))];
  }

  TSharedRef<SWidget> Row(const cl::view::ScriptRow& R, bool bTopLine) {
    const FCyberlaneUiContext& C = *Context;
    const FCyberlaneUiStyle& S = *C.Style;
    const std::string Id(R.id);
    // "Use", or "In use" in the accent for the chosen row (`.script-use:disabled`).
    TSharedRef<SWidget> Use = SNullWidget::NullWidget;
    if (R.chosen) {
      Use = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).MinDesiredHeight(S.HControlSm)[
          SNew(STextBlock).Font(S.Text(RowPx, 600)).ColorAndOpacity(S.CAccent).Text(Words(TEXT("In use")))];
    } else {
      const TSharedRef<SCyberlaneButton> Button = SNew(SCyberlaneButton).Context(&C).IsSmall(true).Text(Words(TEXT("Use")))
          .OnClicked_Lambda([this, Id] { Context->Send(cl::view::ScriptUse{Id}); });
      Button->SetEnabled(R.canUse);
      CyberlaneTooltip::SetText(*Button, CyberlaneUiText::Text(R.useTip));
      Use = Button;
    }
    // Name, badge and what it takes over; the short hash at the right; the description under them.
    const TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox) +
        SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
            SNew(STextBlock).Font(S.Text(S.TSmall, 700)).ColorAndOpacity(S.CInk).Text(CyberlaneUiText::Text(R.name))];
    if (R.badge) {
      const TSharedRef<SCyberlaneLevelBadge> Badge = SNew(SCyberlaneLevelBadge).Context(&C);
      Badge->SetLevel(R.level.label, R.level.id);
      CyberlaneTooltip::SetText(*Badge, CyberlaneUiText::Text(R.level.tip));
      Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[Badge];
    }
    if (!R.takes.empty()) {
      Head->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[
          SNew(STextBlock).Font(S.Text(RowPx)).ColorAndOpacity(S.CInk3).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text(CyberlaneUiText::Text(R.takes))];
    } else {
      Head->AddSlot().FillWidth(1.f);
    }
    if (!R.hash.empty()) {
      const TSharedRef<STextBlock> Hash = SNew(STextBlock).Font(S.Mono(S.TMicro)).ColorAndOpacity(S.CInk3).Text(CyberlaneUiText::Text(R.hash));
      CyberlaneTooltip::SetText(*Hash, CyberlaneUiText::Text(R.hashTip));
      Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[Hash];
    }
    const TSharedRef<STextBlock> Description = SNew(STextBlock).Font(S.Text(RowPx)).ColorAndOpacity(S.CInk2)
                                                   .OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text(CyberlaneUiText::Text(R.description));
    CyberlaneTooltip::SetText(*Description, CyberlaneUiText::Text(R.description));
    // View and Copy to edit for an example; Edit and Remove for the player's own; nothing for "No script".
    const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
    const auto Add = [&](const TCHAR* Caption, ECyberlaneButtonVariant Variant, TFunction<void()> Then) {
      Buttons->AddSlot().AutoWidth().Padding(2.f, 0.f, 0.f, 0.f)[
          SNew(SCyberlaneButton).Context(&C).IsSmall(true).Variant(Variant).Text(Words(Caption)).OnClicked_Lambda([Then] { Then(); })];
    };
    if (!Id.empty() && R.example) {
      Add(TEXT("View"), ECyberlaneButtonVariant::Ghost, [this, Id] { Context->Send(cl::view::ScriptView{Id}); });
      Add(TEXT("Copy to edit"), ECyberlaneButtonVariant::Ghost, [this, Id] { Context->Send(cl::view::ScriptCopy{Id}); });
    } else if (!Id.empty()) {
      Add(TEXT("Edit"), ECyberlaneButtonVariant::Ghost, [this, Id] { Context->Send(cl::view::ScriptEdit{Id}); });
      Add(TEXT("Remove"), ECyberlaneButtonVariant::Danger, [this, Id] { Context->Send(cl::view::ScriptRemove{Id}); });
    }
    return SNew(SRow).Chosen(R.chosen).TopLine(bTopLine)[
        SNew(SBox).MinDesiredHeight(RowMinHeight).Padding(FMargin(S.S2, S.S1)).VAlign(VAlign_Center)[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(UseWidth)[Use]] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[
                SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Head] + SVerticalBox::Slot().AutoHeight()[Description]] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(S.S2, 0.f, 0.f, 0.f)[Buttons]]];
  }

  void LoadPath() {
    const std::string Where = Utf8(Path->GetText());
    if (Where.empty()) return;
    Context->Send(cl::view::ScriptLoad{Where});
    Path->SetText(FText::GetEmpty());
  }

  const FCyberlaneUiContext* Context = nullptr;
  FGapColumn Column;
  FViewText Loading, RoomText, Message, Storage, AboutRoom, Enforcement;
  FViewText LockedName, LockedHash, LockedText;
  FViewText ChosenName, ChosenVersion, ChosenDescription, Refusal, Fits, Later;
  TSharedPtr<SHorizontalBox> RoomLine, LockedRow, Actions;
  TSharedPtr<SCyberlaneLevelBadge> RoomBadge, LockedBadge, ChosenBadge;
  TSharedPtr<SCyberlaneMenuBox> Locked, Chosen, RefusalBox, List;
  TSharedPtr<SVerticalBox> Facts, Problems, Rows;
  TSharedPtr<SCyberlaneField> Path;
  TSharedPtr<SCyberlaneScriptEditor> Editor;
  TSharedPtr<SCyberlaneFold> About;
  std::string RowsShown, FactsShown;
  bool bAsked = false;
  bool bAboutTaken = false;
};

}  // namespace ScriptsPanel

FCyberlaneMenuTile CyberlaneMenu::MakeScriptsTile(FCyberlaneUiContext& Context) {
  const TSharedRef<SCyberlaneLevelBadge> Badge = SNew(SCyberlaneLevelBadge).Context(&Context);
  Badge->SetVisibility(EVisibility::Collapsed);
  FCyberlaneMenuTile Tile;
  Tile.Id = TEXT("scripts");
  Tile.Title = INVTEXT("Scripts");
  Tile.Note = [Badge](const FCyberlaneUiContext& Now, FString& Out) {
    const cl::view::ScriptsTile& Model = Now.Frame->scripts;
    const FUTF8ToTCHAR Wide(Model.note.data(), static_cast<int32>(Model.note.size()));
    Out.AppendChars(Wide.Get(), Wide.Length());
    // The hub asks for the note every frame its card is seen: the badge follows the frame here.
    ScriptsPanel::ShowBadge(*Badge, Model);
  };
  Tile.Extra = Badge;
  Tile.Body = SNew(ScriptsPanel::SBody, Context);
  return Tile;
}
