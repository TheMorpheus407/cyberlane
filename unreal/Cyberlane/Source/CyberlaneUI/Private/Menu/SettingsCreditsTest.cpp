// The guest's Settings drawer carries the game credits. The shared in-match panel stays compact.
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CyberlaneUiContext.h"
#include "MenuParts.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Text/STextBlock.h"
#include "client/view/frame.h"

namespace SettingsCreditsTest {

void VisibleText(SWidget& Widget, TArray<FString>& Lines) {
  if (!Widget.GetVisibility().IsVisible()) return;
  if (Widget.GetType() == FName(TEXT("STextBlock"))) {
    Lines.Add(static_cast<STextBlock&>(Widget).GetText().ToString());
    return;
  }
  FChildren* Children = Widget.GetChildren();
  for (int32 Index = 0; Index < Children->Num(); ++Index) {
    VisibleText(*Children->GetChildAt(Index), Lines);
  }
}

}  // namespace SettingsCreditsTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsCreditsTest, "Cyberlane.UI.SettingsCredits",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCyberlaneSettingsCreditsTest::RunTest(const FString&) {
  static const cl::view::Frame Guest;
  FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Guest, FVector2D(1280., 720.));
  const auto Tiles = CyberlaneMenu::MakeTiles(Context);
  const auto* Settings = Tiles.FindByPredicate([](const FCyberlaneMenuTile& Tile) { return Tile.Id == FName(TEXT("settings")); });
  if (!TestTrue(TEXT("Settings is available to guests"), Settings && Settings->Body.IsValid())) return false;

  Settings->Body->Update(Context);
  TArray<FString> Home, Match;
  SettingsCreditsTest::VisibleText(*Settings->Body, Home);
  const auto InMatch = CyberlaneMenu::MakeSettingsPanel(Context, true);
  InMatch->Update(Context);
  SettingsCreditsTest::VisibleText(*InMatch, Match);

  const TCHAR* Expected[] = {
    TEXT("Credits"),
    TEXT("All images, 3D models, animations, music, sound effects and voices were generated with Higgsfield (higgsfield.ai)"),
    TEXT("Cyberlane uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere."),
    TEXT("Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.")
  };
  for (const FString& Line : Home) AddInfo(FString::Printf(TEXT("Guest Settings: %s"), *Line));
  for (const TCHAR* Line : Expected) {
    TestTrue(Line, Home.Contains(Line));
    TestFalse(TEXT("Credits stay out of the match controls"), Match.Contains(Line));
  }
  return true;
}
#endif
