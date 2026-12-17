// OMA kit entry and Uplink mote timing from fx/oma.md, “Kit registration” and “OmaKit.cpp”.
// Browser counterparts: omaFx/omaKit.ts (9–54) and omaFx/stateFx.ts (14–16).
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Oma) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#6fc0ff")));
  Kit.PrepSocket = TEXT("cane_tip");
  // Replaces is empty so every shared layer can draw.
  Kit.CutIn.Art = TEXT("vfx/gen/oma/cutin_oma.webp");
  Kit.CutIn.Tag = TEXT("OMA // FINAL INSPECTION");

  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.03f;
    }
    return Progress < 0.5f ? 0.11f : 0.06f;
  };
  Registry.Add(TEXT("oma"), MoveTemp(Kit));
}
