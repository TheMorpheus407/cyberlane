// MAGPIE kit registration and Uplink mote timing from fx/magpie.md, "Kit registration" and "MagpieKit.cpp".
// Browser counterparts: magpieFx/magpieKit.ts (1–66) and magpieFx/reactionFx.ts (77–79).
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Magpie) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#f2873d")));
  Kit.PrepSocket = TEXT("socket_hand_r");
  // The empty Replaces array keeps every shared effect enabled.

  Kit.CutIn.Art = TEXT("art/ui/gen/portraits/magpie.webp");
  Kit.CutIn.Tag = TEXT("MAGPIE // SAY HELLO, DOLORES");
  Kit.CutIn.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ffb482")));
  constexpr double Percent = 0.01;
  Kit.CutIn.Focus = FVector2D(50 * Percent, 14 * Percent);

  Kit.MoteInterval = [](float Progress, float Anticipation) {
    return 0.34f - 0.2f * Progress - 0.08f * Anticipation;
  };
  Registry.Add(TEXT("magpie"), MoveTemp(Kit));
}
