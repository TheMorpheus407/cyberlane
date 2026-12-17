// `display.mode`, "Display mode" (settings/sheet.md section 4.5; new here, the browser had only F11).
// The engine's window mode, through its user settings: in force at once in a running game, and the window the
// engine makes at the next start. Full screen by default.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"
#include "GameFramework/GameUserSettings.h"

CYBERLANE_REGISTER(Setting, DisplayMode) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.mode"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Display mode")),
                .Options = {Option(TEXT("windowed"), TEXT("Windowed")), Option(TEXT("borderless"), TEXT("Borderless")), Option(TEXT("fullscreen"), TEXT("Fullscreen"))},
                .Default = TEXT("fullscreen"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr EWindowMode::Type Modes[] = {EWindowMode::Windowed, EWindowMode::WindowedFullscreen, EWindowMode::Fullscreen};
                  UGameUserSettings* Settings = UserSettings();
                  if (!Settings) return;
                  Settings->SetFullscreenMode(Modes[FMath::Clamp(Level, 0, 2)]);
                  ApplyWindow();
                }});
}
