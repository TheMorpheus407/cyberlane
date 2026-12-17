// `world.detail`, "Model quality" (settings/sheet.md section 4.5; the browser's `models`, Q/game/render/graphicsText.ts).
// Nanite draws the delivered mesh at every level; the level sets how coarse a triangle may be on screen (Ultra: one
// pixel per edge, the engine's own default, so Ultra is the model as delivered). The texture tier, the fallback
// meshes and the look's layers of Settings.md section 5a (decals, clutter) are the World module's: it reads the level.
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldDetail) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.detail"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Model quality")),
                .Cost = FText::FromString(TEXT("Ultra draws every model as Meshy delivered it: the most triangles to draw.")),
                .Options = {Option(TEXT("low"), TEXT("Low")), Option(TEXT("medium"), TEXT("Medium")), Option(TEXT("high"), TEXT("High")), Option(TEXT("ultra"), TEXT("Ultra"))},
                .Default = TEXT("high"),
                .When = ECyberlaneApply::NextMatch,
                .Apply = [](int32 Level) {
                  static constexpr float PixelsPerEdge[] = {4.f, 2.f, 1.5f, 1.f};
                  SetVariable(TEXT("r.Nanite.MaxPixelsPerEdge"), PixelsPerEdge[FMath::Clamp(Level, 0, 3)]);
                }});
}
