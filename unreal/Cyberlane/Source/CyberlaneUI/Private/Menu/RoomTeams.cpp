// The teams of the room with their seats, in the sidebar: per team a box with a title row and one row per seat.
// Design: docs/unreal/modules/ui/menus.md, section RoomTeams.cpp. Browser reference: menu/room.ts:46-70,
// menu/roomModel.ts:37-58, ui/menu-room.css:44-45, 71-80.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/STooltip.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RoomTeams {

constexpr float Border = 1.f, TeamBar = 2.f;
constexpr float TitlePadY = 5.f;
constexpr int32 TitleWeight = 700;  // the title is a heading of the page (`h3`): bold
constexpr float SeatMinHeight = 24.f;
constexpr float PortraitSide = 22.f, PortraitFromTop = 0.15f;
constexpr int32 OwnNameWeight = 700, NameWeight = 400;
constexpr float ScriptIndent = 28.f;

/** One seat's row. */
class SSeat final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SSeat) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Name.Block = CyberlaneMenu::Text(InContext, Style.TSmall, NameWeight, Style.CInk2);
    Name.Block->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    Name.Block->SetVisibility(EVisibility::Visible);  // the pointer finds it: its tooltip is the full name
    Name.bCollapseWhenEmpty = false;
    Tier.Block = CyberlaneMenu::Label(InContext);
    Tier.bUpper = true;
    Script.Block = CyberlaneMenu::Text(InContext, Style.TMicro, 400, Style.CInk2);
    Script.Block->SetAutoWrapText(true);
    Script.Block->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    const TSharedRef<STextBlock> Off = CyberlaneMenu::Text(InContext, Style.TMicro, 400, Style.CWarn);
    Off->SetText(INVTEXT("Reconnecting"));
    Reconnecting = Off;

    ChildSlot[
      SNew(SBox).MinDesiredHeight(SeatMinHeight)[
        SNew(CyberlaneMenu::SCyberlaneMenuBox)
          .Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintGround(Paint); })
          .Padding(FMargin(Style.S2, Border, Style.S2, 0.f))[
            SNew(SVerticalBox)
            + SVerticalBox::Slot().FillHeight(1.f)[
              SNew(SHorizontalBox)
              + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SNew(SBox).WidthOverride(PortraitSide).HeightOverride(PortraitSide)[
                  SNew(CyberlaneMenu::SCyberlaneMenuBox)
                    .Paint([](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().CBg); })[
                      SAssignNew(Portrait, CyberlaneMenu::SCyberlaneMenuPicture).Anchor(FVector2D(0.5, PortraitFromTop))
                    ]
                ]
              ]
              + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Style.S1, 0.f, 0.f, 0.f)[Name.Block.ToSharedRef()]
              + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S1, 0.f, 0.f, 0.f)[Tier.Block.ToSharedRef()]
              + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S1, 0.f, 0.f, 0.f)[Off]
              + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S1, 0.f, 0.f, 0.f)[
                SAssignNew(Sit, SCyberlaneButton).Context(&InContext).Text(INVTEXT("Sit")).Variant(ECyberlaneButtonVariant::Ghost).IsSmall(true)
                  .OnClicked_Lambda([this] { Context->Send(cl::view::RoomSeatTake{SeatId}); })
              ]
            ]
            // A script on the seat: a line of its own under the row.
            + SVerticalBox::Slot().AutoHeight().Padding(ScriptIndent, 0.f, 0.f, 0.f)[Script.Block.ToSharedRef()]
          ]
      ]
    ];
  }

  void Show(const FCyberlaneUiContext& Now, const cl::view::RoomSeat& Seat) {
    const FCyberlaneUiStyle& Style = *Now.Style;
    SeatId = Seat.id;
    if (Figure.Set(Seat.figure)) Portrait->SetPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Portrait, Seat.figure));
    if (Name.Show(Seat.name)) CyberlaneTooltip::SetText(*Name.Block, CyberlaneUiText::Text(Seat.name));
    if (!bShown || Seat.own != bOwn) {
      bOwn = Seat.own;
      Name.Block->SetFont(Style.Text(Style.TSmall, bOwn ? OwnNameWeight : NameWeight));
      Name.Block->SetColorAndOpacity(bOwn ? Style.CInk : Style.CInk2);
      Invalidate(EInvalidateWidgetReason::Paint);
    }
    Tier.Show(Seat.tier);
    Reconnecting->SetVisibility(Seat.reconnecting ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
    Sit->SetVisibility(Seat.canSit ? EVisibility::Visible : EVisibility::Collapsed);
    Script.Show(Seat.script);
    bShown = true;
  }

private:
  int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) const {
    const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
    if (bOwn) CyberlaneUiBrushes::Fill(Paint, Style.CAccentWash);
    return CyberlaneUiBrushes::Outline({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, Border, Style.CLine, CyberlaneUiBrushes::ESides::Top);
  }

  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuPicture> Portrait;
  TSharedPtr<SWidget> Reconnecting;
  TSharedPtr<SCyberlaneButton> Sit;
  CyberlaneMenu::FViewText Name, Tier, Script;
  CyberlaneUiText::FKept Figure;
  int32 SeatId = 0;
  bool bShown = false, bOwn = false;
};

/** One team's box. */
class STeam final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(STeam) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    Name.Block = CyberlaneMenu::Text(InContext, Style.TSmall, TitleWeight, Style.CInk);
    Name.bCollapseWhenEmpty = false;
    Count.Block = CyberlaneMenu::Label(InContext);
    Count.bUpper = true;
    ChildSlot[
      SNew(CyberlaneMenu::SCyberlaneMenuBox)
        .Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintGround(Paint); })
        .Padding(FMargin(TeamBar, Border, Border, Border))[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().Padding(Style.S2, TitlePadY)[
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Name.Block.ToSharedRef()]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Count.Block.ToSharedRef()]
          ]
          + SVerticalBox::Slot().AutoHeight()[SAssignNew(Rows, SVerticalBox)]
        ]
    ];
  }

  void Show(const FCyberlaneUiContext& Now, const cl::view::RoomTeam& Team) {
    const FLinearColor TeamColour = Now.Style->TeamColour(Team.team);
    if (!bShown || TeamColour != Colour) {
      bShown = true;
      Colour = TeamColour;
      Name.Block->SetColorAndOpacity(Colour);
      Invalidate(EInvalidateWidgetReason::Paint);
    }
    Name.Show(Team.name);
    Count.Show(Team.count);
    const int32 Wanted = static_cast<int32>(Team.seats.size());
    if (Wanted != Seats.Num()) {
      Rows->ClearChildren();
      Seats.Reset(Wanted);
      for (int32 I = 0; I < Wanted; ++I) {
        Rows->AddSlot().AutoHeight()[SAssignNew(Seats.AddDefaulted_GetRef(), SSeat, *Context)];
      }
    }
    for (int32 I = 0; I < Wanted; ++I) Seats[I]->Show(Now, Team.seats[I]);
  }

private:
  int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) const {
    using CyberlaneUiBrushes::ESides;
    const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
    CyberlaneUiBrushes::Gradient(Paint, Style.TerminalMetal);
    const CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
    CyberlaneUiBrushes::Outline(Over, Border, Style.CLine, ESides::Top | ESides::Right | ESides::Bottom);
    return CyberlaneUiBrushes::FillRect(Over, FVector2D::ZeroVector, FVector2D(TeamBar, Paint.Geometry.GetLocalSize().Y), Colour);
  }

  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SVerticalBox> Rows;
  TArray<TSharedPtr<SSeat>> Seats;
  CyberlaneMenu::FViewText Name, Count;
  FLinearColor Colour = FLinearColor::Transparent;
  bool bShown = false;
};

class SRoomTeams final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SRoomTeams) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    ChildSlot[SAssignNew(Column, SVerticalBox)];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::List<cl::view::RoomTeam> Model = Now.Frame->room.teams;
    const int32 Wanted = static_cast<int32>(Model.size());
    if (Wanted != Teams.Num()) {
      Column->ClearChildren();
      Teams.Reset(Wanted);
      for (int32 I = 0; I < Wanted; ++I) {
        Column->AddSlot().AutoHeight().Padding(0.f, I > 0 ? Context->Style->S2 : 0.f, 0.f, 0.f)[SAssignNew(Teams.AddDefaulted_GetRef(), STeam, *Context)];
      }
    }
    for (int32 I = 0; I < Wanted; ++I) Teams[I]->Show(Now, Model[I]);
  }

private:
  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SVerticalBox> Column;
  TArray<TSharedPtr<STeam>> Teams;
};

}  // namespace RoomTeams

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeRoomTeams(FCyberlaneUiContext& Context) {
  return SNew(RoomTeams::SRoomTeams, Context);
}
