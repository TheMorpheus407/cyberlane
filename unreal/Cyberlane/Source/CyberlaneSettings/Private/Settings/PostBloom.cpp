// `post.bloom`, "Bloom" (settings/sheet.md section 4.5; the browser's `bloom`). Off removes the pass
// (`r.BloomQuality` 0); On is the engine's best bloom, the night's own strength and size stay its post-process volume's.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, PostBloom) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("post.bloom"), {.Category = Graphics,
                                    .Label = FText::FromString(TEXT("Bloom")),
                                    .Cost = FText::FromString(TEXT("The glow of signs and lights: a few passes at reduced size.")),
                                    .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("on"), TEXT("On"))},
                                    .Default = TEXT("on"),
                                    .When = ECyberlaneApply::Now,
                                    .Apply = [](int32 Level) { SetVariable(TEXT("r.BloomQuality"), Level > 0 ? 5 : 0); }});
}
