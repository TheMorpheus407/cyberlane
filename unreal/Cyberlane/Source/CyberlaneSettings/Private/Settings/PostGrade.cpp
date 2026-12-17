// `post.grade`, "Colour grade" (settings/sheet.md section 4.5; the browser's `grade`). Nothing of the engine's: the
// World module's post-process volume reads the level (off: the night's colour finish neutral).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, PostGrade) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("post.grade"), {.Category = Graphics,
                                    .Label = FText::FromString(TEXT("Colour grade")),
                                    .Cost = FText::FromString(TEXT("The night's colour finish: one full-screen pass.")),
                                    .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("on"), TEXT("On"))},
                                    .Default = TEXT("on"),
                                    .When = ECyberlaneApply::Now});
}
