// `display.scale`, "Render scale" (settings/sheet.md section 4.5; the browser's `renderScale`, without values above
// 100 %). The engine's render scale (`sg.ResolutionQuality`, which sets `r.ScreenPercentage`): 100 % draws every
// pixel of the window, below it the anti-aliasing method scales the picture up.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, DisplayScale) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.scale"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Render scale")),
                .Cost = FText::FromString(TEXT("Pixels drawn against the display: 50 % draws a quarter of the pixels of 100 %.")),
                .Options = {Option(TEXT("50"), TEXT("50 %")), Option(TEXT("67"), TEXT("67 %")), Option(TEXT("75"), TEXT("75 %")), Option(TEXT("85"), TEXT("85 %")),
                            Option(TEXT("100"), TEXT("100 %"))},
                .Default = TEXT("100"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr float Percent[] = {50.f, 67.f, 75.f, 85.f, 100.f};
                  SetResolutionScale(Percent[FMath::Clamp(Level, 0, 4)]);
                }});
}
