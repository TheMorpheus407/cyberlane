// `display.vsync`, "Vertical sync" (settings/sheet.md section 4.5; new here). The engine's `r.VSync`,
// and its user settings' record of it (the engine applies that record at the next start).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"
#include "GameFramework/GameUserSettings.h"

CYBERLANE_REGISTER(Setting, DisplayVsync) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.vsync"), {.Category = Graphics,
                                       .Label = FText::FromString(TEXT("Vertical sync")),
                                       .Cost = FText::FromString(TEXT("Off: lower delay, tearing possible.")),
                                       .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("on"), TEXT("On"))},
                                       .Default = TEXT("on"),
                                       .When = ECyberlaneApply::Now,
                                       .Apply = [](int32 Level) {
                                         SetVariable(TEXT("r.VSync"), Level > 0 ? 1 : 0);
                                         if (UGameUserSettings* Settings = UserSettings()) Settings->SetVSyncEnabled(Level > 0);
                                         if (HasGameWindow()) SaveRecord();
                                       }});
}
