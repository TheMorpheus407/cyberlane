// `world.weather`, "Weather" (settings/sheet.md section 4.5; in the browser part of `effects`). Nothing of the
// engine's: the World module reads the level (off: none; light: 480 drops, 280 splashes, 14 steam puffs per vent
// group; full: 1,100, 640, 28).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldWeather) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.weather"), {.Category = Graphics,
                                       .Label = FText::FromString(TEXT("Weather")),
                                       .Cost = FText::FromString(TEXT("Rain and steam: a small cost per frame.")),
                                       .Options = {Option(TEXT("off"), TEXT("Off")), Option(TEXT("light"), TEXT("Light")), Option(TEXT("full"), TEXT("Full"))},
                                       .Default = TEXT("full"),
                                       .When = ECyberlaneApply::NextMatch});
}
