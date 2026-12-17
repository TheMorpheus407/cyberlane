// Registers LUX from "Kit registration" in docs/unreal/modules/fx/lux.md.
// Browser references under game/: luxFx/luxKit.ts, cutInLook.ts, sockets.ts,
// palette.ts, and figureFx/lux.ts for the shared effects LUX keeps.
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Lux) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#f2d39b")));
  // PrepSocket accepts one name. LuxMarks resolves the applicator fallback socket_hand_r.
  Kit.PrepSocket = TEXT("socket_applicator_tip");
  // The default empty Replaces keeps all shared effects.

  // Image paths in FCyberlaneCutIn are relative to art/.
  Kit.CutIn.Art = TEXT("ui/gen/portraits/lux.webp");
  Kit.CutIn.Tag = TEXT("LUX // LIVE");
  Kit.CutIn.Accent = Kit.Accent;
  constexpr double Percent = 0.01;
  Kit.CutIn.Focus = FVector2D(50 * Percent, 11 * Percent);
  // The HUD sheet specifies the stationary Lux eye, CLIP THAT fallback title,
  // plate, image fade, title glow and timed flash. FCyberlaneCutIn only carries the fields above.

  // Beat dispatch uses the channel cadence from the LuxUplink.cpp section.
  Kit.MoteInterval = [](float Progress, float Anticipation) {
    if (Anticipation > 0.f) {
      return 0.03f;
    }
    return Progress < 0.5f ? 0.11f : 0.07f;
  };

  Registry.Add(TEXT("lux"), MoveTemp(Kit));
}
