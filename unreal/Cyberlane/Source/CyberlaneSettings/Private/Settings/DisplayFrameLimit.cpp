// `display.frameLimit`, "Frame limit" (settings/sheet.md section 4.5; the browser's `frameLimit`; the display's own
// rate is `display.vsync`'s now). The engine's frame limit, `t.MaxFPS`; 0 is none.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, DisplayFrameLimit) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.frameLimit"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Frame limit")),
                .Cost = FText::FromString(TEXT("A lower limit saves power and heat.")),
                .Options = {Option(TEXT("0"), TEXT("Off")), Option(TEXT("30"), TEXT("30 FPS")), Option(TEXT("60"), TEXT("60 FPS")), Option(TEXT("120"), TEXT("120 FPS")),
                            Option(TEXT("144"), TEXT("144 FPS")), Option(TEXT("165"), TEXT("165 FPS")), Option(TEXT("240"), TEXT("240 FPS"))},
                .Default = TEXT("0"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr float FramesPerSecond[] = {0.f, 30.f, 60.f, 120.f, 144.f, 165.f, 240.f};
                  SetFrameLimit(FramesPerSecond[FMath::Clamp(Level, 0, 6)]);
                }});
}
