// OPAL kit registration and Uplink mote timing from fx/opal.md, "Kit registration" and "OpalKit.cpp".
// Browser references in opalFx: opalKit.ts, cutInLook.ts and uplinkFx.ts.
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Opal) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#dccdff")));
  Kit.PrepSocket = TEXT("socket_hand_r");
  // Replaces stays empty so all shared effects play.

  // The image path is relative to art/. The HUD draws the still, highlighted oval for the opal id.
  Kit.CutIn.Art = TEXT("characters/splash/opal.png");
  Kit.CutIn.Tag = TEXT("OPAL // PERFECTION DOESN'T AGE");
  Kit.CutIn.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#d9ccff")));
  constexpr double Percent = 0.01;
  Kit.CutIn.Focus = FVector2D(50 * Percent, 8 * Percent);

  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.03f;
    }
    return Progress < 0.5f ? 0.12f : 0.07f;
  };
  Registry.Add(TEXT("opal"), MoveTemp(Kit));
}
