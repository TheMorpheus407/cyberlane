// MVP kit registration and Uplink mote timing, from "Kit registration" and "MvpKit.cpp"
// in docs/unreal/modules/fx/mvp.md. Browser counterparts are mvpFx/mvpKit.ts and mvpFx/uplinkFx.ts.
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Mvp) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ebc76a")));
  Kit.PrepSocket = TEXT("socket_hand_r");
  // Replaces stays empty so the shared effects play alongside MVP's kit.

  Kit.CutIn.Art = TEXT("vfx/gen/mvp/cutin_mvp.webp");
  Kit.CutIn.Tag = TEXT("MVP // LIVE DEMO");
  Kit.CutIn.Accent = Kit.Accent;
  Kit.CutIn.Focus = FVector2D(0.42, 0.30);
  // The interface supplies the default turning spinner.

  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.05f;
    }
    return Progress < 0.5f ? 0.22f : 0.13f;
  };
  Registry.Add(TEXT("mvp"), MoveTemp(Kit));
}
