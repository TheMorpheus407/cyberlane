// The number counting down to the match clock, over the match once the loading screen is gone.
// Design: docs/unreal/modules/ui/menus.md, section StartCountdown.cpp. Browser reference (the later loading screen):
// game/loading/loadingView.ts:65-66, 82-83, loadingModel.ts:141, ui/loading.css:149-159.
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"
#include "MenuPieces.h"

#include "Widgets/Layout/SBox.h"

namespace StartCountdown {

constexpr int32 Layer = 110;
constexpr float SizeInDisplays = 3.f;  // 3 x `--t-display`
constexpr float CentreAt = 0.24f;      // of the viewport's height
constexpr float GlowBlur = 24.f, DropBlur = 18.f, DropDown = 4.f;

/** The whole seconds left for a viewer who is ready while the server counts down; 0 when no number is shown. */
int32 SecondsLeft(const cl::view::Frame& Frame) {
  const cl::view::Loading& Loading = Frame.loading;
  if (Loading.phase != cl::view::LoadingPhase::Countdown) return 0;
  const double Left = Loading.countdownEndsAt - Frame.now;
  if (Left <= 0.0) return 0;
  for (const cl::view::LoadingSeat& Seat : Loading.seats) {
    if (Seat.own) return Seat.ready ? FMath::Max(1, FMath::CeilToInt32(Left)) : 0;
  }
  return 0;
}

bool IsShown(const cl::view::Frame& Frame) {
  return (Frame.screen == cl::view::Screen::Loading || Frame.screen == cl::view::Screen::Match) && SecondsLeft(Frame) > 0;
}

class SStartCountdown final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SStartCountdown) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FCyberlaneUiContext& Context) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    SetVisibility(EVisibility::HitTestInvisible);
    ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Top)[
      SAssignNew(Place, SBox)[
        SAssignNew(Number, CyberlaneMenu::SCyberlaneGlowText)
          .Font(Style.Display(SizeInDisplays * Style.TDisplay))
          .Colour(Style.CInk)
          .Shadows({FCyberlaneUiShadow{FVector2D::ZeroVector, GlowBlur, CyberlaneMenu::FInks::Get().LoadingGlow},
                    FCyberlaneUiShadow{FVector2D(0., DropDown), DropBlur, Style.CVoid}})
      ]
    ];
  }

  void Update(const FCyberlaneUiContext& Context) {
    const int32 Seconds = SecondsLeft(*Context.Frame);
    if (Seconds != Shown) {
      Shown = Seconds;
      Number->SetText(Seconds > 0 ? FText::AsNumber(Seconds) : FText::GetEmpty());
    }
    // The line's centre at 24 % of the height: the line is as high as its font size (line height 1).
    const float Top = CentreAt * Context.Viewport.Y - 0.5f * SizeInDisplays * Context.Style->TDisplay;
    if (Top != ShownTop) {
      ShownTop = Top;
      Place->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
    }
  }

private:
  TSharedPtr<SBox> Place;
  TSharedPtr<CyberlaneMenu::SCyberlaneGlowText> Number;
  int32 Shown = 0;
  float ShownTop = -1.f;
};

}  // namespace StartCountdown

CYBERLANE_REGISTER(Screen, StartCountdown) {
  FCyberlaneScreenEntry Entry;
  Entry.Layer = StartCountdown::Layer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(StartCountdown::SStartCountdown, Context); };
  Entry.Shown = &StartCountdown::IsShown;
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext& Context) { static_cast<StartCountdown::SStartCountdown&>(Screen).Update(Context); };
  Registry.Add(TEXT("StartCountdown"), MoveTemp(Entry));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneStartCountdownTest, "Cyberlane.UI.StartCountdown",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The sheet's rule (loadingModel.ts:141): the whole seconds left, rounded up, never less than 1, for a ready viewer
// while the server counts down; nothing once the countdown ended, and nothing for a viewer who still loads.
bool FCyberlaneStartCountdownTest::RunTest(const FString&) {
  using namespace cl::view;
  const auto Seconds = [](LoadingPhase Phase, double Left, bool bOwnReady) {
    LoadingSeat Seats[1];
    Seats[0].own = true;
    Seats[0].ready = bOwnReady;
    Frame F;
    F.screen = Screen::Loading;
    F.now = 100.0;
    F.loading.phase = Phase;
    F.loading.seats = Seats;
    F.loading.countdownEndsAt = F.now + Left;
    return StartCountdown::SecondsLeft(F);
  };
  TestEqual(TEXT("3,000 ms left"), Seconds(LoadingPhase::Countdown, 3.0, true), 3);
  TestEqual(TEXT("2,400 ms left"), Seconds(LoadingPhase::Countdown, 2.4, true), 3);
  TestEqual(TEXT("2,000 ms left"), Seconds(LoadingPhase::Countdown, 2.0, true), 2);
  TestEqual(TEXT("300 ms left"), Seconds(LoadingPhase::Countdown, 0.3, true), 1);
  TestEqual(TEXT("the countdown ended"), Seconds(LoadingPhase::Countdown, 0.0, true), 0);
  TestEqual(TEXT("the own client still loads"), Seconds(LoadingPhase::Countdown, 2.0, false), 0);
  TestEqual(TEXT("still loading"), Seconds(LoadingPhase::Loading, 2.0, true), 0);
  TestEqual(TEXT("the clock runs"), Seconds(LoadingPhase::Go, 2.0, true), 0);
  return true;
}
#endif
