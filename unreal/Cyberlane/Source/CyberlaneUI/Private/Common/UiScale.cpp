// HUD and world-mark scaling from ui/tokens.md, sections 9 and UiScale.
// Browser references: C/ui/hud.css:1-12 and C/game/game.ts:2333-2338.
#include "CyberlaneUiScale.h"

namespace {
constexpr double PercentPerWhole = 100.0;
}

void FCyberlaneUiScale::Update(FVector2D InViewport, double CameraDistance) {
  Viewport = InViewport;
  Unit = Clamp(1.f, Vw(0.076f), 1.4f);
  Edge = Clamp(12.f, Vw(1.05f), 20.f);
  Pad = 8.f * Unit;
  Text = 11.f * Unit;
  Micro = 9.f * Unit;
  TopHeight = 68.f * Unit;

  // The browser's separate --edge has no HUD consumer.
  Slot = Clamp(37.f, Vw(3.f), 54.f);
  ShellCut = Clamp(10.f, Vw(0.86f), 18.f);
  BezelWidth = Clamp(19.f, Vw(1.85f), 36.f);

  constexpr double DefaultCameraDistance = 24.0;
  constexpr double ReferenceMarkHeight = 900.0;
  const double HeightScale = FMath::Clamp(Viewport.Y / ReferenceMarkHeight, 0.8, 1.5);
  WorldScale = static_cast<float>(FMath::Clamp((DefaultCameraDistance / CameraDistance) * HeightScale, 0.7, 1.5));
}

float FCyberlaneUiScale::Clamp(float Min, float Share, float Max) {
  return FMath::Max(Min, FMath::Min(Share, Max));
}

float FCyberlaneUiScale::Vw(float P) const {
  return static_cast<float>(Viewport.X * P / PercentPerWhole);
}

float FCyberlaneUiScale::Vh(float P) const {
  return static_cast<float>(Viewport.Y * P / PercentPerWhole);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneUiScaleTest, "Cyberlane.UI.UiScale",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCyberlaneUiScaleTest::RunTest(const FString&) {
  // Each row is a viewport column from section 9. Its lengths use the table's displayed precision.
  // Text, TopHeight, ShellCut and BezelWidth retain their fractional Slate units at the reference size.
  struct FScalingColumn {
    FVector2D Size;
    float HudUnit, HudEdge, HudPad, HudText, HudMicro, HudTopH;
    float Slot, ShellCut, BezelWidth, Ws;
  };
  const FScalingColumn Columns[] = {
      {{1280, 720}, 1.f, 13.44f, 8.f, 11.f, 9.f, 68.f, 38.4f, 11.01f, 23.68f, 0.8f},
      {{1920, 1080}, 1.4f, 20.f, 11.2f, 15.4f, 12.6f, 95.2f, 54.f, 16.51f, 35.52f, 1.2f},
      {{2560, 1440}, 1.4f, 20.f, 11.2f, 15.4f, 12.6f, 95.2f, 54.f, 18.f, 36.f, 1.5f},
      {{3440, 1440}, 1.4f, 20.f, 11.2f, 15.4f, 12.6f, 95.2f, 54.f, 18.f, 36.f, 1.5f},
  };
  constexpr float HalfHundredth = 0.005f;
  FCyberlaneUiScale Scale;
  for (const FScalingColumn& Column : Columns) {
    Scale.Update(Column.Size);
    AddInfo(Column.Size.ToString());
    TestEqual(TEXT("HUD unit"), Scale.Unit, Column.HudUnit);
    TestEqual(TEXT("HUD edge"), Scale.Edge, Column.HudEdge);
    TestEqual(TEXT("HUD padding"), Scale.Pad, Column.HudPad);
    TestEqual(TEXT("HUD body text"), Scale.Text, Column.HudText);
    TestEqual(TEXT("HUD label size"), Scale.Micro, Column.HudMicro);
    TestEqual(TEXT("Top strip height"), Scale.TopHeight, Column.HudTopH);
    TestEqual(TEXT("Program slot"), Scale.Slot, Column.Slot);
    TestEqual(TEXT("Octagon cut"), Scale.ShellCut, Column.ShellCut, HalfHundredth);
    TestEqual(TEXT("Bezel width"), Scale.BezelWidth, Column.BezelWidth);
    TestEqual(TEXT("World-mark scale"), Scale.WorldScale, Column.Ws);
  }

  Scale.Update(Columns[0].Size);
  constexpr float HalfThousandth = 0.0005f;
  TestEqual(TEXT("HUD unit before clamping"), Scale.Vw(0.076f), 0.973f, HalfThousandth);

  // At the zoom limits the camera supplies its actual distance in metres.
  Scale.Update(FVector2D(1400, 720), 33.0);
  TestEqual(TEXT("One percent of width"), Scale.Vw(1.f), 14.f);
  TestEqual(TEXT("One percent of height"), Scale.Vh(1.f), 7.2f);
  TestEqual(TEXT("Far zoom world-mark floor"), Scale.WorldScale, 0.7f);
  Scale.Update(Columns[1].Size, 19.0);
  TestEqual(TEXT("Near zoom world-mark ceiling"), Scale.WorldScale, 1.5f);
  return true;
}
#endif
