// The "Match setup" box of the room's sidebar: mode, map, free seats and automation level, as selects for the host
// and as texts for everybody else. Design: docs/unreal/modules/ui/menus.md, section RoomSetup.cpp.
// Browser reference: menu/room.ts:16-44, ui/menu-room.css:64-65, 81-87.
#include "LevelBadge.h"
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SFold.h"
#include "Common/SPanel.h"
#include "Common/SSelect.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace RoomSetup {

/** A control with its label above it (`lobby-field`: gap 4 px). */
TSharedRef<SWidget> Labelled(const FCyberlaneUiContext& Context, const FText& Label, const TSharedRef<SWidget>& Control) {
  return SNew(SVerticalBox)
    + SVerticalBox::Slot().AutoHeight()[CyberlanePanel::Label(Context, Label)]
    + SVerticalBox::Slot().AutoHeight().Padding(0.f, Context.Style->S1, 0.f, 0.f)[Control];
}

class SRoomSetup final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SRoomSetup) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const TSharedRef<STextBlock> Heading = CyberlaneMenu::Kicker(InContext);
    Heading->SetText(CyberlaneUiText::Upper(INVTEXT("Match setup")));
    Summary.Block = CyberlaneMenu::Note(InContext);
    LevelText.Block = CyberlaneMenu::Note(InContext);
    Enforcement.Block = CyberlaneMenu::Note(InContext);
    const TSharedRef<STextBlock> FoldCaption = CyberlaneMenu::Text(InContext, Style.TMicro, 400, Style.CInk3);
    FoldCaption->SetText(INVTEXT("How levels are enforced"));

    ChildSlot[
      SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&CyberlaneMenu::PaintTerminal).Padding(FMargin(Style.S3, Style.S2))[
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Heading]
        // The host: mode (takes the free width), map, free seats.
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S2, 0.f, 0.f)[
          SAssignNew(HostFields, SHorizontalBox)
          + SHorizontalBox::Slot().FillWidth(1.f)[Labelled(InContext, INVTEXT("Mode"),
              SAssignNew(Mode.Select, SCyberlaneSelect).Context(&InContext).OnSelectionChanged_Lambda([this](int32 Index) { Configure(Mode, Index); }))]
          + SHorizontalBox::Slot().AutoWidth().Padding(Style.S1, 0.f, 0.f, 0.f)[Labelled(InContext, INVTEXT("Map"),
              SAssignNew(Map.Select, SCyberlaneSelect).Context(&InContext).OnSelectionChanged_Lambda([this](int32 Index) { Configure(Map, Index); }))]
          + SHorizontalBox::Slot().AutoWidth().Padding(Style.S1, 0.f, 0.f, 0.f)[Labelled(InContext, INVTEXT("Free seats"),
              SAssignNew(Bots.Select, SCyberlaneSelect).Context(&InContext).OnSelectionChanged_Lambda([this](int32 Index) { Configure(Bots, Index); }))]
        ]
        // Everybody else: the setup in one line.
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S2, 0.f, 0.f)[Summary.Block.ToSharedRef()]
        // The level block.
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S2, 0.f, 0.f)[
          SAssignNew(HostLevel, SBox)[Labelled(InContext, INVTEXT("Automation level"),
              SAssignNew(Level.Select, SCyberlaneSelect).Context(&InContext).OnSelectionChanged_Lambda([this](int32 Index) { Configure(Level, Index); }))]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S2, 0.f, 0.f)[
          SAssignNew(GuestLevel, SVerticalBox)
          + SVerticalBox::Slot().AutoHeight()[CyberlanePanel::Label(InContext, INVTEXT("Automation level"))]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, Style.S1, 0.f, 0.f)[
            SAssignNew(Badge, CyberlaneMenu::SCyberlaneLevelBadge).Context(&InContext)
          ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, 0.f)[LevelText.Block.ToSharedRef()]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, 0.f)[
          SNew(SCyberlaneFold).Context(&InContext)
            .Summary()[FoldCaption]
            [Enforcement.Block.ToSharedRef()]
        ]
      ]
    ];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Room& Model = Now.Frame->room;
    const bool bHost = Model.canConfigure;
    HostFields->SetVisibility(bHost ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    HostLevel->SetVisibility(bHost ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    GuestLevel->SetVisibility(bHost ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    if (bHost) {
      Mode.Show(Model.modes);
      Map.Show(Model.maps);
      Bots.Show(Model.bots);
      Level.Show(Model.levels);
    }
    // An empty text collapses its line: the host has no summary.
    Summary.Show(bHost ? cl::view::Text() : Model.setupSummary);
    // The badge's colours go by the level's id: the id of the chosen choice of the room's levels.
    cl::view::Text LevelId;
    for (const cl::view::Choice& Choice : Model.levels) {
      if (Choice.selected) LevelId = Choice.id;
    }
    Badge->SetLevel(Model.levelBadge, LevelId);
    Badge->SetVisibility(Model.levelBadge.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    LevelText.Show(Model.levelText);
    Enforcement.Show(Model.levelEnforcement);
  }

private:
  /** The player chose Index in Changed: the room's setup with that value and the others as they stand. */
  void Configure(const CyberlaneMenu::FViewSelect& Changed, int32 Index) {
    const auto Value = [&Changed, Index](const CyberlaneMenu::FViewSelect& Of) { return &Of == &Changed ? Of.IdAt(Index) : Of.ChosenId(); };
    Context->Send(cl::view::RoomConfigure{Value(Mode), Value(Map), Value(Bots), Value(Level)});
  }

  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SHorizontalBox> HostFields;
  TSharedPtr<SBox> HostLevel;
  TSharedPtr<CyberlaneMenu::SCyberlaneLevelBadge> Badge;
  TSharedPtr<SVerticalBox> GuestLevel;
  CyberlaneMenu::FViewSelect Mode, Map, Bots, Level;
  CyberlaneMenu::FViewText Summary, LevelText, Enforcement;
};

}  // namespace RoomSetup

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeRoomSetup(FCyberlaneUiContext& Context) {
  return SNew(RoomSetup::SRoomSetup, Context);
}
