// Registers SUDO's kit: her accent, the socket her basic attack's charge sits on, what she replaces of the shared
// effects (nothing), her ultimate's banner and the pace of her Uplink's motes.
// docs/unreal/modules/fx/sudo.md, "Kit registration" and "SudoUplink.cpp" (the mote interval).
// Browser reference: sudoFx/sudoKit.ts:19-67, figureFx/sudo.ts:1-98, sudoFx/cutIn.ts:181-208, sudoFx/uplinkFx.ts:20-22.
#include "CyberlaneKitRegistry.h"
#include "Kits/Sudo/SudoDraw.h"

CYBERLANE_REGISTER(Kit, Sudo) {
  FCyberlaneKitEntry Kit;
  Kit.Accent = SudoDraw::Apricot();
  // Her tail's tip: the charge of a basic attack sits there, and her shots leave from it.
  Kit.PrepSocket = TEXT("spring_tail_end");
  // Replaces stays empty: the shared bolt flies, the shared trails follow her tail, the respawn column stands.

  // The banner's image is a path below art/. Her sheet sets no accent of her own: it is the interface's default,
  // which is her apricot, written here because the entry's default is white. Focus, glyph and the fallback title
  // are the interface's (fx/sudo.md lists them; the entry has no field for the last two).
  Kit.CutIn.Art = TEXT("vfx/gen/sudo/cutin_sudo.webp");
  Kit.CutIn.Tag = TEXT("SUDO // OVERRIDE");
  Kit.CutIn.Accent = SudoDraw::Apricot();

  // Seconds between two rising motes of her channel: fast in its last moments, slower before half way.
  Kit.MoteInterval = [](float Progress, float Anticipation) { return Anticipation > 0.f ? 0.022f : Progress < 0.5f ? 0.075f : 0.045f; };

  Registry.Add(TEXT("sudo"), MoveTemp(Kit));
}
