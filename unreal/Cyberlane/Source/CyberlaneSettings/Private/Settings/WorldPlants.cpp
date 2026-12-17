// `world.plants`, "Plants" (settings/sheet.md section 4.5; in the browser part of the tier). Nothing of the
// engine's: the World module reads the level (off: no crowns and no trees, the beds stay; on: 2.6 crowns per m²).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldPlants) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.plants"), {.Category = Graphics,
                                      .Label = FText::FromString(TEXT("Plants")),
                                      .Cost = FText::FromString(TEXT("Planters and trees: more to draw.")),
                                      .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("on"), TEXT("On"))},
                                      .Default = TEXT("on"),
                                      .When = ECyberlaneApply::NextMatch});
}
