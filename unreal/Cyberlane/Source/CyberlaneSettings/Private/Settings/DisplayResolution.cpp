// `display.resolution`, "Resolution" (settings/sheet.md section 4.5; new here). Its options are the
// sizes of EngineSwitches::DisplayModes, read once for the run (the subsystem's options are the same list);
// `desktop` stands for the desktop's.
// The engine's window size, through its user settings; borderless draws at the desktop's size whatever is chosen.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"
#include "GameFramework/GameUserSettings.h"

CYBERLANE_REGISTER(Setting, DisplayResolution) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.resolution"), {.Category = Graphics,
                                            .Label = FText::FromString(TEXT("Resolution")),
                                            .Cost = FText::FromString(TEXT("More pixels cost graphics time in proportion.")),
                                            .Default = TEXT("desktop"),
                                            .When = ECyberlaneApply::Now,
                                            .Apply = [](int32 Level) {
                                              const TArray<FIntPoint>& Modes = DisplayModes();
                                              UGameUserSettings* Settings = UserSettings();
                                              if (!Settings || !Modes.IsValidIndex(Level)) return;
                                              Settings->SetScreenResolution(Modes[Level]);
                                              ApplyWindow();
                                            }});
}
