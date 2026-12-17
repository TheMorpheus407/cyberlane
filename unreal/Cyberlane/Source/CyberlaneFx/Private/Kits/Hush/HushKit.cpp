// HUSH kit registration from "Kit registration" in docs/unreal/modules/fx/hush.md.
// Browser counterparts: game/hushFx/hushKit.ts (20-77) and game/hushFx/cutInLook.ts (6-40).
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Hush) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ede6d8")));
  Kit.PrepSocket = TEXT("socket_emitter");
  Kit.Replaces = {TEXT("shotBolt"), TEXT("handTrails"), TEXT("respawnColumn"), TEXT("basicImpact"), TEXT("telegraphFill")};

  Kit.CutIn.Art = TEXT("ui/gen/portraits/hush.webp");
  Kit.CutIn.Tag = TEXT("HUSH // EVERREST MUTUAL");
  Kit.CutIn.Accent = Kit.Accent;
  constexpr double Percent = 0.01;
  Kit.CutIn.Focus = FVector2D(50 * Percent, 17 * Percent);
  // FCyberlaneCutIn carries no glyph. The HUD sheet specifies the stationary five-flame
  // artwork for the hush figure id, including the flame paths and candle rectangles.

  // Seconds between Uplink motes, from the HushUplink.cpp section of the sheet.
  Kit.MoteInterval = [](float Progress, float Anticipation) {
    return 0.2f - 0.11f * Progress - 0.05f * Anticipation;
  };
  Registry.Add(TEXT("hush"), MoveTemp(Kit));
}
