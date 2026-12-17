// `world.light`, "Lighting and reflections" (settings/sheet.md section 4.5; in the browser's place of `reflections`).
// The night's post-process volume names Lumen for light and reflections; Unreal's two groups decide what of it is
// drawn: Low neither bounced light nor reflections; Medium Lumen's cheapest gather and screen-space reflections;
// High Lumen traced against the scene's distance fields, its reflections at half resolution (the groups' level 2:
// at level 3 without hardware tracing it cost as much as Ultra, 24.6 against 22.9 ms per frame at 3840 x 2560);
// Ultra the groups' best traced in hardware, the light as delivered. The wet road's film per level (Settings.md
// section 5a) is the World module's, from this level.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldLight) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.light"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Lighting and reflections")),
                .Cost = FText::FromString(TEXT("Light between the street's surfaces and the mirror of the wet road: the largest share of graphics time.")),
                .Options = {Option(TEXT("low"), TEXT("Low (no reflections)")), Option(TEXT("medium"), TEXT("Medium (screen space)")),
                            Option(TEXT("high"), TEXT("High (Lumen)")), Option(TEXT("ultra"), TEXT("Ultra (Lumen, ray traced)"))},
                .Default = TEXT("high"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr int32 GroupLevel[] = {0, 1, 2, 3};
                  const int32 At = FMath::Clamp(Level, 0, 3);
                  SetGroup(EGroup::GlobalIllumination, GroupLevel[At]);
                  SetGroup(EGroup::Reflection, GroupLevel[At]);
                  SetVariable(TEXT("r.Lumen.HardwareRayTracing"), At == 3 ? 1 : 0);
                }});
}
