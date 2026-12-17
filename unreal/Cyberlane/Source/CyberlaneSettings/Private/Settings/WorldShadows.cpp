// `world.shadows`, "Shadows" (settings/sheet.md section 4.5; the browser's `shadows`, with the port's four levels).
// Unreal's shadow group, as it is: virtual shadow maps finer and farther per step; Off turns cast shadows off
// (`r.ShadowQuality` 0). The group's Off would also drop the volumetric fog; the project's own `r.VolumetricFog=1`
// outranks it, so the night's haze stays at every level. Whether the figures' key light shadows them itself
// (Settings.md section 5a) is the World module's, from this level.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldShadows) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.shadows"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Shadows")),
                .Cost = FText::FromString(TEXT("Shadows of figures, Drones, structures and the street: each step up draws them finer and farther.")),
                .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("low"), TEXT("Low")), Option(TEXT("high"), TEXT("High")), Option(TEXT("ultra"), TEXT("Ultra"))},
                .Default = TEXT("high"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) { SetGroup(EGroup::Shadow, FMath::Clamp(Level, 0, 3)); }});
}
