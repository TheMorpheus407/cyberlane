// `display.vsync`, "Vertical sync" (settings/sheet.md section 4.5; new here). The engine's `r.VSync`, its user
// settings' record of it (the engine applies that record at the next start) and the display's rate as a frame limit
// where the engine does not hold it itself (FramePacing.cpp).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, DisplayVsync) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.vsync"), {.Category = Graphics,
                                       .Label = FText::FromString(TEXT("Vertical sync")),
                                       .Cost = FText::FromString(TEXT("On: no tearing, never faster than the display. Off: lower delay, tearing possible.")),
                                       .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("on"), TEXT("On"))},
                                       .Default = TEXT("on"),
                                       .When = ECyberlaneApply::Now,
                                       .Apply = [](int32 Level) {
                                         SetVerticalSync(Level > 0);
                                         if (HasGameWindow()) SaveRecord();
                                       }});
}
