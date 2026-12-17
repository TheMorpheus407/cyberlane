// The room screen's layout: the figure picker on the left with the row of the menu's entries under it, the sidebar on
// the right (heading, actions, match setup, teams, notes). A queue room has no picker: one column, the sidebar over the row.
// Design: docs/unreal/modules/ui/menus.md, section Room.cpp. Browser reference: menu/room.ts:72-90,
// menu/roomModel.ts, ui/menu-room.css:4-8, 63-70, 86.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Children.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SPanel.h"

namespace Room {

constexpr float SidebarMin = 310.f, SidebarShare = 0.26f;
constexpr float QueueColumnMax = 780.f;
constexpr float SidebarGap = 6.f;
constexpr float CodeMin = 29.f, CodeVw = 2.8f, CodeMax = 40.f, CodeTracking = 0.09f;
constexpr int32 CodeWeight = 800;
/** An address ("192.168.1.20:8777") is four times a code's length: it is set at this share of the code's size. */
constexpr float LanCodeShare = 0.56f;

/**
 * The room's grid. Its children in tab order: picker, sidebar, shelf. With the picker: two columns, the right one
 * max(310 px, 26 %) wide and 16 px from the left one, the picker over the shelf on the left, the sidebar on the right,
 * all aligned to the top. Without it (the picker collapsed): one column of at most 780 px, the sidebar over the shelf.
 */
class SRoomGrid final : public SPanel {
public:
  SLATE_BEGIN_ARGS(SRoomGrid) : _Gap(0.f), _FullWidth(0.f) { _Visibility = EVisibility::SelfHitTestInvisible; }
  SLATE_ARGUMENT(float, Gap)
  /** The width the grid asks for: it fills its column, whose width the menu's page limits. */
  SLATE_ARGUMENT(float, FullWidth)
  SLATE_END_ARGS()

  SRoomGrid() : Children(this) {}

  void Construct(const FArguments& InArgs, const TSharedRef<SWidget>& Picker, const TSharedRef<SWidget>& Sidebar, const TSharedRef<SWidget>& Shelf) {
    Gap = InArgs._Gap;
    FullWidth = InArgs._FullWidth;
    Children.Add(Picker);
    Children.Add(Sidebar);
    Children.Add(Shelf);
  }

  virtual FChildren* GetChildren() override { return &Children; }

private:
  enum : int32 { Picker, Sidebar, Shelf };

  bool HasPicker() const { return Children[Picker]->GetVisibility() != EVisibility::Collapsed; }

  virtual void OnArrangeChildren(const FGeometry& Allotted, FArrangedChildren& Arranged) const override {
    const auto Place = [&](int32 Which, const FVector2D& Offset, const FVector2D& Size) {
      const TSharedRef<SWidget>& Child = Children[Which];
      const EVisibility Shown = Child->GetVisibility();
      if (Arranged.Accepts(Shown)) Arranged.AddWidget(Shown, Allotted.MakeChild(Child, Offset, Size));
    };
    const double Width = Allotted.GetLocalSize().X;
    const double SidebarHeight = Children[Sidebar]->GetDesiredSize().Y, ShelfHeight = Children[Shelf]->GetDesiredSize().Y;
    if (!HasPicker()) {
      const double Column = FMath::Min<double>(QueueColumnMax, Width);
      Place(Sidebar, FVector2D::ZeroVector, FVector2D(Column, SidebarHeight));
      Place(Shelf, FVector2D(0., SidebarHeight + Gap), FVector2D(Column, ShelfHeight));
      return;
    }
    const double Right = FMath::Min(Width, FMath::Max<double>(SidebarMin, Width * SidebarShare));
    const double Left = FMath::Max(0., Width - Gap - Right);
    const double PickerHeight = Children[Picker]->GetDesiredSize().Y;
    Place(Picker, FVector2D::ZeroVector, FVector2D(Left, PickerHeight));
    Place(Sidebar, FVector2D(Left + Gap, 0.), FVector2D(Right, SidebarHeight));
    Place(Shelf, FVector2D(0., PickerHeight + Gap), FVector2D(Left, ShelfHeight));
  }

  virtual FVector2D ComputeDesiredSize(float) const override {
    const double SidebarHeight = Children[Sidebar]->GetDesiredSize().Y, ShelfHeight = Children[Shelf]->GetDesiredSize().Y;
    if (!HasPicker()) return FVector2D(FullWidth, SidebarHeight + Gap + ShelfHeight);
    return FVector2D(FullWidth, FMath::Max(Children[Picker]->GetDesiredSize().Y + Gap + ShelfHeight, SidebarHeight));
  }

  TSlotlessChildren<SWidget> Children;
  float Gap = 0.f, FullWidth = 0.f;
};

class SRoom final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SRoom) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext, TSharedRef<SWidget> Shelf) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Picker = CyberlaneMenu::MakeFigurePicker(InContext, CyberlaneMenu::EPicker::Room);
    Setup = CyberlaneMenu::MakeRoomSetup(InContext);
    Teams = CyberlaneMenu::MakeRoomTeams(InContext);
    Kicker = CyberlaneMenu::Kicker(InContext);
    RoomContext.Block = CyberlaneMenu::Note(InContext);
    RoomContext.Block->SetAutoWrapText(false);
    Status.Block = CyberlaneMenu::Note(InContext);
    Status.Block->SetAutoWrapText(false);
    Watching.Block = CyberlaneMenu::Note(InContext);
    Result.Block = CyberlaneMenu::Note(InContext);
    LanHint.Block = CyberlaneMenu::Note(InContext);
    LanStatus.Block = CyberlaneMenu::Text(InContext, Style.TSmall, 600, Style.CWarn);
    LanStatus.Block->SetAutoWrapText(true);

    const TSharedRef<SWidget> Sidebar = SNew(SVerticalBox)
      // The heading box: the kicker, under it the code with the context at its right, on one baseline.
      + SVerticalBox::Slot().AutoHeight()[
        SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&CyberlaneMenu::PaintTerminal).Padding(FMargin(Style.S3, Style.S2))[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight()[Kicker.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight()[
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)[
              // The player can mark and copy the code.
              SAssignNew(Code, SEditableText).IsReadOnly(true).AllowContextMenu(false).ColorAndOpacity(Style.CInk)
                .Font(Style.Mono(CodeMax, CodeWeight, CodeTracking))
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[SAssignNew(ContextPlace, SBox)[RoomContext.Block.ToSharedRef()]]
          ]
          // A game in the local network: how friends join (the host), and a connection that is interrupted.
          + SVerticalBox::Slot().AutoHeight()[LanHint.Block.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight()[LanStatus.Block.ToSharedRef()]
        ]
      ]
      // The actions. Each one that comes and goes brings its gap along.
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, SidebarGap, 0.f, 0.f)[
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, Style.S1, 0.f)[
          SAssignNew(Start, CyberlaneMenu::SCyberlaneMenuGoButton).Context(&InContext).Text(INVTEXT("Start match"))
            .OnClicked_Lambda([this] { Context->Send(cl::view::RoomStart{}); })
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Style.S1, 0.f)[Status.Block.ToSharedRef()]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
          SAssignNew(Leave, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Leave room")).Variant(ECyberlaneButtonVariant::Ghost)
            .OnClicked_Lambda([this] { Context->Send(cl::view::RoomLeave{}); })
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S1, 0.f, 0.f, 0.f)[
          SAssignNew(StandUp, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Stand up")).Variant(ECyberlaneButtonVariant::Ghost)
            .OnClicked_Lambda([this] { Context->Send(cl::view::RoomSeatTake{-1}); })
        ]
      ]
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, SidebarGap, 0.f, 0.f)[Setup.ToSharedRef()]
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, SidebarGap, 0.f, 0.f)[Teams.ToSharedRef()]
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, SidebarGap, 0.f, 0.f)[Watching.Block.ToSharedRef()]
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, SidebarGap, 0.f, 0.f)[Result.Block.ToSharedRef()];

    ChildSlot[SNew(SRoomGrid, Picker.ToSharedRef(), Sidebar, Shelf).Gap(Style.S4).FullWidth(Style.MenuMaxWidth)];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Frame& Frame = *Now.Frame;
    const cl::view::Room& Model = Frame.room;
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      // The code's font follows the viewport; it is set below with the heading's kind. The context stands on the
      // code's baseline: lifted by what the code's letters hang lower under theirs.
      bShown = false;
    }
    if (!bShown || Model.queue != bQueue || Model.lan != bLan || Model.lanHost != bLanHost) {
      bQueue = Model.queue;
      bLan = Model.lan;
      bLanHost = Model.lanHost;
      // A game in the local network: the heading is the address friends type, which is longer than a room's code.
      Kicker->SetText(CyberlaneUiText::Upper(bQueue      ? INVTEXT("Matchmaking")
                                             : bLanHost ? INVTEXT("Local network · your address")
                                             : bLan     ? INVTEXT("Local network · host")
                                                        : INVTEXT("Room code")));
      Picker->SetVisibility(bQueue ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
      const float Px = FCyberlaneUiScale::Clamp(CodeMin, Now.Scale.Vw(CodeVw), CodeMax) * (bLan ? LanCodeShare : 1.f);
      const FSlateFontInfo CodeFont = Now.Style->Mono(Px, CodeWeight, bLan ? 0.f : CodeTracking);
      Code->SetFont(CodeFont);
      const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
      const float Lift = static_cast<float>(Measure->GetBaseline(Now.Style->Text(Now.Style->TSmall)) - Measure->GetBaseline(CodeFont));
      ContextPlace->SetPadding(FMargin(0.f, 0.f, 0.f, FMath::Max(0.f, Lift)));
      Leave->SetText(bLanHost ? INVTEXT("End game") : INVTEXT("Leave room"));
    }
    if (CodeKept.Set(Model.heading)) Code->SetText(CodeKept.Get());
    RoomContext.Show(Model.context);
    LanHint.Show(Frame.lan.hostHint);
    LanStatus.Show(Model.lan ? Frame.lan.status : cl::view::Text());

    Start->SetVisibility(Model.canConfigure ? EVisibility::Visible : EVisibility::Collapsed);
    Start->SetEnabled(Model.canStart);
    Status.Show(Model.status);
    const bool bDefeat = Model.queue && Model.running;
    if (!bShown || bDefeat != bLeaveIsDefeat) {
      bLeaveIsDefeat = bDefeat;
      // A host who leaves ends the game for everybody, and the button says so.
      Leave->SetText(bDefeat ? INVTEXT("Leave match (counts as defeat)") : bLanHost ? INVTEXT("End game") : INVTEXT("Leave room"));
    }
    StandUp->SetVisibility(!Model.queue && !Model.running && Model.seated ? EVisibility::Visible : EVisibility::Collapsed);

    Setup->Update(Now);
    Teams->Update(Now);
    Watching.Show(Model.watching);
    // The room's last result; a room without one shows the last queue result.
    Result.Show(Model.lastResult.empty() ? Frame.queue.lastResult : Model.lastResult);
    if (!Model.queue) Picker->Update(Now);
    bShown = true;
  }

private:
  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SCyberlaneMenuPart> Picker, Setup, Teams;
  TSharedPtr<STextBlock> Kicker;
  TSharedPtr<SEditableText> Code;
  TSharedPtr<SBox> ContextPlace;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuGoButton> Start;
  TSharedPtr<SCyberlaneButton> Leave, StandUp;
  CyberlaneMenu::FViewText RoomContext, Status, Watching, Result, LanHint, LanStatus;
  CyberlaneUiText::FKept CodeKept;
  FVector2D SizedFor = FVector2D::ZeroVector;
  bool bShown = false, bQueue = false, bLeaveIsDefeat = false, bLan = false, bLanHost = false;
};

}  // namespace Room

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeRoom(FCyberlaneUiContext& Context, TSharedRef<SWidget> Shelf) {
  return SNew(Room::SRoom, Context, MoveTemp(Shelf));
}
