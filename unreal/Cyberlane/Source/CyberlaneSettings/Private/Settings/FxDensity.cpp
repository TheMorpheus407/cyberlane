// `fx.density`, "Effects density" (settings/sheet.md section 4.5; the browser's `effects`). Unreal's effects group
// at the levels Medium, High and Epic (particle spawn rates, Niagara's quality, refraction, detail); the effect
// runtime's budget ceiling of 0.6, 0.8 and 1 is the Fx module's, from this level. Two things the group's lower
// levels also lower stay as delivered at every level, because they are no effect: the materials' quality branch and
// the precision of the scene's colour (eleven bits per channel band the night's dark gradients).
//
// Measured against the group held at Epic with only its particle switches lowered: Medium 5.3 against 8.1 ms per
// frame at 3440 x 1440, Low 3.7 against 4.5 ms. Where the stored group is lower than
// Epic, the engine sets the materials' branch from it before this module starts, and the pin here makes the engine
// recache the materials loaded by then (the match's are loaded later); DefaultEngine.ini's [SystemSettings]
// names both values too, and it outranks the groups from the first frame.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, FxDensity) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("fx.density"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Effects density")),
                .Cost = FText::FromString(TEXT("Sparks, trails and bursts of the fight: Low draws six in ten, Medium eight in ten.")),
                .Options = {Option(TEXT("low"), TEXT("Low")), Option(TEXT("medium"), TEXT("Medium")), Option(TEXT("high"), TEXT("High"))},
                .Default = TEXT("high"),
                .When = ECyberlaneApply::NextMatch,
                .Apply = [](int32 Level) {
                  SetGroup(EGroup::Effects, FMath::Clamp(Level, 0, 2) + 1);
                  SetVariable(TEXT("r.MaterialQualityLevel"), 1);
                  SetVariable(TEXT("r.SceneColorFormat"), 4);
                }});
}
