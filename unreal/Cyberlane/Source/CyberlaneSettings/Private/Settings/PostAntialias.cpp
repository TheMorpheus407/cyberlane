// `post.antialias`, "Anti-aliasing" (settings/sheet.md section 4.5; in the browser's place of `antialias`, MSAA).
// The engine's method: none, temporal anti-aliasing, or temporal super resolution (the project's own, as delivered).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, PostAntialias) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("post.antialias"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Anti-aliasing")),
                .Cost = FText::FromString(TEXT("Smooth edges: TAA blends frames, TSR also rebuilds a lower render scale.")),
                .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("taa"), TEXT("TAA")), Option(TEXT("tsr"), TEXT("TSR"))},
                .Default = TEXT("tsr"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr int32 Method[] = {0, 2, 4};
                  SetVariable(TEXT("r.AntiAliasingMethod"), Method[FMath::Clamp(Level, 0, 2)]);
                }});
}
