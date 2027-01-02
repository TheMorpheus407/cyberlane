// The screen between the start of a match and its clock: the map, both teams with every player's card, the status.
// It covers the match that is built behind it. The engine's own loading progress is reported by CyberlaneGame
// (Flow/ScreenFlow.cpp sends LoadingProgress); this screen shows what the view makes of it.
// Design: docs/unreal/modules/ui/menus.md, section LoadingScreen.cpp. Browser reference (the later loading screen):
// game/loading/loadingView.ts, loadingModel.ts:135, ui/loading.css:1-77, 138-147.
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace LoadingScreen {

constexpr int32 Layer = 120;
constexpr float ArtFadeSeconds = 0.4f;
constexpr float GlowEndsAt = 0.6f;           // of the ellipse from the top centre to the farthest corner
constexpr float SmallBoardSeats = 2.f;       // up to two seats a team: the teams side by side
constexpr float RowGap = 32.f, ColumnGap = 16.f, CardGap = 16.f;
constexpr float KickerPx = 12.f, VersusPx = 22.f;
constexpr float NearShadowBlur = 2.f, FarShadowBlur = 16.f;

/** Shown while the client loads, until the own client is ready and the server counts down or the clock runs. */
bool IsShown(const cl::view::Frame& Frame) {
  if (Frame.screen != cl::view::Screen::Loading) return false;
  if (Frame.loading.phase == cl::view::LoadingPhase::Loading) return true;
  for (const cl::view::LoadingSeat& Seat : Frame.loading.seats) {
    if (Seat.own) return !Seat.ready;
  }
  return true;
}

bool IsOwnSide(const cl::view::LoadingSeat& Seat) {
  return Seat.relation != cl::view::Relation::Enemy;
}

/** One team of the board: its title and its row of cards. */
struct FTeamRow {
  TSharedPtr<CyberlaneMenu::SCyberlaneGlowText> Title;
  TSharedPtr<SHorizontalBox> Cards;
  TSharedPtr<SWidget> Column;
  int32 Seats = 0;
  bool bTinted = false;
  cl::view::Team Tint = cl::view::Team::Neutral;
};

class SLoadingScreen final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SLoadingScreen) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    // The screen takes no input and lets none through to what is under it.
    SetVisibility(EVisibility::Visible);
    const TArray<FCyberlaneUiShadow> TitleShadows = {FCyberlaneUiShadow{FVector2D(0., 1.), NearShadowBlur, Style.CVoid},
                                                     FCyberlaneUiShadow{FVector2D::ZeroVector, FarShadowBlur, Style.CVoid}};
    const auto Title = [&](const FSlateFontInfo& Font, const FLinearColor& Colour) {
      return SNew(CyberlaneMenu::SCyberlaneGlowText).Font(Font).Colour(Colour).Shadows(TitleShadows);
    };
    for (FTeamRow& Row : Teams) {
      Row.Column = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[SAssignNew(Row.Title, CyberlaneMenu::SCyberlaneGlowText)
            .Font(Style.Text(KickerPx, 700, Style.TrackLabel)).Shadows(TitleShadows)]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, Style.S2, 0.f, 0.f)[SAssignNew(Row.Cards, SHorizontalBox)];
    }
    Teams[0].Title->SetText(CyberlaneUiText::Upper(INVTEXT("Your team")));
    Teams[1].Title->SetText(CyberlaneUiText::Upper(INVTEXT("Enemy team")));
    Status.Block = CyberlaneMenu::Text(InContext, Style.TLead, 400, Style.CInk);
    Status.Block->SetJustification(ETextJustify::Center);
    Status.bCollapseWhenEmpty = false;

    const FLinearColor Scrim = Style.HudScrim;
    ChildSlot[
      SNew(SOverlay)
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) { return PaintGround(Paint); })]
      + SOverlay::Slot()[SAssignNew(Art, CyberlaneMenu::SCyberlaneMenuPicture)]
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) { return PaintDarkening(Paint); })]
      + SOverlay::Slot()[
        SAssignNew(Page, SBox)[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight()[
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[SAssignNew(Kicker, CyberlaneMenu::SCyberlaneGlowText)
                .Text(CyberlaneUiText::Upper(INVTEXT("Match found")))
                .Font(Style.Text(KickerPx, 700, Style.TrackLabel)).Colour(Style.TerminalBlue).Shadows(TitleShadows)]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, 0.f)[SAssignNew(MapName, CyberlaneMenu::SCyberlaneGlowText)
                .Font(Style.Display(Style.TDisplay, Style.TrackDisplay)).Colour(Style.CInk).Shadows(TitleShadows)]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S1, 0.f, 0.f)[SAssignNew(Mode, CyberlaneMenu::SCyberlaneGlowText)
                .Font(Style.Text(Style.TLead)).Colour(Style.CInk2).Shadows(TitleShadows)]
          ]
          + SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, Style.S5)[SAssignNew(Board, SBox)]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[
            SNew(CyberlaneMenu::SCyberlaneMenuBox)
              .Paint([Scrim](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Fill(Paint, Scrim); })
              .Padding(FMargin(Style.S4, Style.S2))[Status.Block.ToSharedRef()]
          ]
        ]
      ]
    ];
    Versus = Title(Style.Display(VersusPx, Style.TrackDisplay), Style.CInk3);
    Versus->SetText(INVTEXT("VS"));
  }

  void Update(const FCyberlaneUiContext& Now) {
    const cl::view::Frame& Frame = *Now.Frame;
    const cl::view::Loading& Loading = Frame.loading;
    const FMargin Padding(FCyberlaneUiScale::Clamp(24.f, Now.Scale.Vw(4.f), 72.f), FCyberlaneUiScale::Clamp(24.f, Now.Scale.Vh(4.f), 56.f));
    if (Padding != ShownPadding) {
      ShownPadding = Padding;
      Page->SetPadding(Padding);
    }
    if (Loading.map != ShownMap) {
      // Another map: its key image starts unseen and fades in (a map without key image keeps the gradient).
      ShownMap.assign(Loading.map);
      Art->SetPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::LoadingArt, Loading.map));
      ArtSeconds = 0.f;
    }
    if (ArtSeconds < ArtFadeSeconds && Art->IsLoaded()) ArtSeconds = FMath::Min(ArtFadeSeconds, ArtSeconds + static_cast<float>(Frame.delta));
    Art->SetOpacity(Now.Style->Ease(ArtSeconds / ArtFadeSeconds));
    if (Loading.mapName != ShownMapName) {
      ShownMapName.assign(Loading.mapName);
      MapName->SetText(CyberlaneUiText::Upper(CyberlaneUiText::Text(Loading.mapName)));
    }
    if (Loading.mode != ShownMode) {
      ShownMode.assign(Loading.mode);
      Mode->SetText(CyberlaneUiText::Text(Loading.mode));
    }
    Status.Show(Loading.status);
    ShowBoard(Now, Loading);
  }

private:
  static int32 PaintGround(const CyberlaneUiBrushes::FPaint& Paint) {
    const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
    CyberlaneUiBrushes::Gradient(Paint, CyberlaneMenu::Ramp(180.f, {{0.f, Style.CBg}, {1.f, Style.CVoid}}));
    // The glow from the top centre: an ellipse through the farthest corner, gone at 60 % of it.
    const FVector2D Box = Paint.Geometry.GetLocalSize();
    const FLinearColor Glow = CyberlaneMenu::FInks::Get().LoadingGlow;
    return CyberlaneMenu::Radial({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity}, FVector2D(Box.X * 0.5, 0.), FVector2D(Box.X * 0.5, Box.Y) * UE_SQRT_2, Glow,
                                 Glow.CopyWithNewOpacity(0.f), GlowEndsAt);
  }
  static int32 PaintDarkening(const CyberlaneUiBrushes::FPaint& Paint) {
    const FLinearColor Void = FCyberlaneUiStyle::Get().CVoid;
    return CyberlaneUiBrushes::Gradient(Paint, CyberlaneMenu::Ramp(180.f, {{0.f, Void.CopyWithNewOpacity(0.62f)}, {0.32f, Void.CopyWithNewOpacity(0.22f)},
                                                                         {0.68f, Void.CopyWithNewOpacity(0.4f)}, {1.f, Void.CopyWithNewOpacity(0.88f)}}));
  }

  void ShowBoard(const FCyberlaneUiContext& Now, const cl::view::Loading& Loading) {
    int32 Seats[2] = {0, 0};
    cl::view::Team Tint[2] = {cl::view::Team::Neutral, cl::view::Team::Neutral};
    for (const cl::view::LoadingSeat& Seat : Loading.seats) {
      const int32 Side = IsOwnSide(Seat) ? 0 : 1;
      ++Seats[Side];
      Tint[Side] = Seat.team;
    }
    const int32 PerTeam = FMath::Max(Seats[0], Seats[1]);
    // The cards are kept; a row is filled again only when its number of seats changes.
    for (int32 Side = 0; Side < 2; ++Side) {
      FTeamRow& Row = Teams[Side];
      if (!Row.bTinted || Row.Tint != Tint[Side]) {
        Row.bTinted = true;
        Row.Tint = Tint[Side];
        Row.Title->SetColour(Now.Style->TeamColour(Tint[Side]));
      }
      if (Row.Seats == Seats[Side]) continue;
      Row.Seats = Seats[Side];
      Row.Cards->ClearChildren();
      for (int32 I = 0; I < Seats[Side]; ++I) {
        const int32 Index = Side * MaxSeatsPerTeam + I;
        if (!Cards.IsValidIndex(Index) || !Cards[Index]) {
          Cards.SetNum(FMath::Max(Cards.Num(), Index + 1));
          Cards[Index] = CyberlaneMenu::MakeLoadingCard(*Context);
        }
        Row.Cards->AddSlot().AutoWidth().Padding(I == 0 ? 0.f : CardGap, 0.f, 0.f, 0.f)[Cards[Index].ToSharedRef()];
      }
    }
    const bool bSideBySide = PerTeam <= SmallBoardSeats;
    if (!bBoardBuilt || bSideBySide != bBoardSideBySide) {
      bBoardBuilt = true;
      bBoardSideBySide = bSideBySide;
      if (bSideBySide) {
        Board->SetContent(SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Teams[0].Column.ToSharedRef()]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(RowGap, 0.f)[Versus.ToSharedRef()]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Teams[1].Column.ToSharedRef()]);
      } else {
        Board->SetContent(SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Teams[0].Column.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, ColumnGap)[Versus.ToSharedRef()]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Teams[1].Column.ToSharedRef()]);
      }
    }
    int32 Next[2] = {0, 0};
    for (const cl::view::LoadingSeat& Seat : Loading.seats) {
      const int32 Side = IsOwnSide(Seat) ? 0 : 1;
      const int32 Index = Side * MaxSeatsPerTeam + Next[Side]++;
      if (Next[Side] <= MaxSeatsPerTeam && Cards.IsValidIndex(Index) && Cards[Index]) Cards[Index]->Show(Now, Seat, PerTeam);
    }
  }

  static constexpr int32 MaxSeatsPerTeam = 8;
  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SBox> Page, Board;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuPicture> Art;
  TSharedPtr<CyberlaneMenu::SCyberlaneGlowText> Kicker, MapName, Mode, Versus;
  CyberlaneMenu::FViewText Status;
  FTeamRow Teams[2];
  TArray<TSharedPtr<CyberlaneMenu::SCyberlaneLoadingCard>> Cards;
  std::string ShownMap, ShownMapName, ShownMode;
  FMargin ShownPadding = FMargin(-1.f);
  float ArtSeconds = 0.f;
  bool bBoardBuilt = false, bBoardSideBySide = false;
};

}  // namespace LoadingScreen

CYBERLANE_REGISTER(Screen, LoadingScreen) {
  FCyberlaneScreenEntry Entry;
  Entry.Layer = LoadingScreen::Layer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(LoadingScreen::SLoadingScreen, Context); };
  Entry.Shown = &LoadingScreen::IsShown;
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext& Context) { static_cast<LoadingScreen::SLoadingScreen&>(Screen).Update(Context); };
  Registry.Add(TEXT("LoadingScreen"), MoveTemp(Entry));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneLoadingScreenTest, "Cyberlane.UI.LoadingScreen",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The sheet's rule (loadingModel.ts:135): shown while the client loads, and not once the own client is ready while
// the server counts down or the clock runs; a player who is late keeps it until he is ready.
bool FCyberlaneLoadingScreenTest::RunTest(const FString&) {
  using namespace cl::view;
  const auto Shown = [](Screen At, LoadingPhase Phase, bool bOwnReady) {
    LoadingSeat Seats[2];
    Seats[0].own = true;
    Seats[0].ready = bOwnReady;
    Seats[1].ready = true;
    Frame F;
    F.screen = At;
    F.loading.phase = Phase;
    F.loading.seats = Seats;
    return LoadingScreen::IsShown(F);
  };
  TestTrue(TEXT("loading, own client not ready"), Shown(Screen::Loading, LoadingPhase::Loading, false));
  TestTrue(TEXT("loading, own client ready, others awaited"), Shown(Screen::Loading, LoadingPhase::Loading, true));
  TestFalse(TEXT("countdown, own client ready"), Shown(Screen::Loading, LoadingPhase::Countdown, true));
  TestTrue(TEXT("countdown, own client late"), Shown(Screen::Loading, LoadingPhase::Countdown, false));
  TestFalse(TEXT("clock runs, own client ready"), Shown(Screen::Loading, LoadingPhase::Go, true));
  TestTrue(TEXT("clock runs, own client late"), Shown(Screen::Loading, LoadingPhase::Go, false));
  TestFalse(TEXT("the menu"), Shown(Screen::Home, LoadingPhase::Loading, false));
  TestFalse(TEXT("the match"), Shown(Screen::Match, LoadingPhase::Go, true));
  return true;
}
#endif
