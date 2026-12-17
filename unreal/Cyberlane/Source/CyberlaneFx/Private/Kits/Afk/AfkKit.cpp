// AFK kit registration and Uplink mote timing from fx/afk.md (Kit registration and AfkKit.cpp).
// Browser references: afkFx/afkKit.ts (11–57) and afkFx/reactions.ts (97–99).
#include "CyberlaneKitRegistry.h"

CYBERLANE_REGISTER(Kit, Afk) {
  FCyberlaneKitEntry Entry;
  Entry.Accent = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff5a3c")));
  Entry.PrepSocket = TEXT("socket_muzzle");
  // Replaces stays empty so the shared effects remain enabled.
  // FCyberlaneCutIn::Art is relative to art/.
  Entry.CutIn.Art = TEXT("vfx/gen/afk/cutin_afk.webp");
  Entry.CutIn.Tag = TEXT("AFK // AUTORUN");
  Entry.MoteInterval = [](float Progress, float Anticipation) {
    return FMath::Max(0.05f, 0.2f - 0.11f * Progress - 0.05f * Anticipation);
  };
  Registry.Add(TEXT("afk"), MoveTemp(Entry));
}
