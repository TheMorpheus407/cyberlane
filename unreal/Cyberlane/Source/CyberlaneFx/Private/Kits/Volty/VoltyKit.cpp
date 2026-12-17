// Volty kit registration and Uplink mote timing from "Kit registration" and "VoltyKit.cpp"
// in docs/unreal/modules/fx/volty.md. Browser counterparts in voltyFx are voltyKit.ts,
// cutInLook.ts and stateFx.ts. Figures owns the attack clip markers.
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Volty) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ecffa8")));
  Kit.PrepSocket = TEXT("socket_hand_r");
  // Replaces stays empty so all shared effects remain active.

  Kit.CutIn.Art = TEXT("vfx/gen/volty/cutin_volty.webp");
  Kit.CutIn.Tag = TEXT("VOLTY // POWERED BY HIGGSFIELD");
  Kit.CutIn.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#D1FE17")));
  // Keep the default focus. CutIn.cpp draws the stationary lime tile without a logo asset.

  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.03f;
    }
    return Progress < 0.5f ? 0.11f : 0.06f;
  };
  Registry.Add(TEXT("volty"), MoveTemp(Kit));
}
