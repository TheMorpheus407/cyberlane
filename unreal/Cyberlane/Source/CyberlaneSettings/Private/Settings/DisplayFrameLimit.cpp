// `display.frameLimit`, "Frame limit" (settings/sheet.md section 4.5; the browser's `frameLimit`). Any whole number of
// frames per second the player types, or 0 for none. What holds the picture to the display is `display.vsync`.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

namespace DisplayFrameLimit {
constexpr int32 Lowest = 30, Highest = 500;

/** 0 for none, then every number from Lowest to Highest: the level is the number less Lowest, plus one. */
TArray<FCyberlaneOption> Numbers() {
  TArray<FCyberlaneOption> Made;
  Made.Reserve(Highest - Lowest + 2);
  Made.Add(EngineSwitches::Option(TEXT("0"), TEXT("Off")));
  for (int32 Number = Lowest; Number <= Highest; ++Number) {
    const FString Text = FString::FromInt(Number);
    Made.Add(EngineSwitches::Option(*Text, *Text));
  }
  return Made;
}
}  // namespace DisplayFrameLimit

CYBERLANE_REGISTER(Setting, DisplayFrameLimit) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("display.frameLimit"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Frame limit")),
                .Cost = FText::FromString(TEXT("Frames per second, 30 to 500; empty for no limit. A lower limit saves power and heat.")),
                .Options = DisplayFrameLimit::Numbers(),
                .Default = TEXT("0"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) { SetFrameLimit(Level > 0 ? static_cast<float>(DisplayFrameLimit::Lowest + Level - 1) : 0.f); },
                .bNumber = true});
}
