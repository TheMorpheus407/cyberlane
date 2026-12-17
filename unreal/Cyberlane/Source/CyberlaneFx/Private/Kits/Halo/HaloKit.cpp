// HALO kit registration from "Kit registration" in docs/unreal/modules/fx/halo.md.
// Browser counterpart: packages/client/src/game/haloFx/haloKit.ts, lines 21-76.
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Halo) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#2f5bff")));
  Kit.PrepSocket = TEXT("socket_hand_r");
  Kit.Replaces = {TEXT("shotBolt"), TEXT("handTrails"), TEXT("respawnColumn")};

  // The image path is relative to art/. The interface supplies the default spinner.
  Kit.CutIn.Art = TEXT("vfx/gen/halo/cutin_halo.webp");
  Kit.CutIn.Tag = TEXT("HALO // ENCORE");
  Kit.CutIn.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#6f8dff")));
  constexpr double Percent = 0.01;
  Kit.CutIn.Focus = FVector2D(42 * Percent, 50 * Percent);

  // Dispatch uses the channel cadence from the sheet's HaloUplink.cpp section.
  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.03f;
    }
    return Progress < 0.5f ? 0.11f : 0.06f;
  };

  Registry.Add(TEXT("halo"), MoveTemp(Kit));
}
