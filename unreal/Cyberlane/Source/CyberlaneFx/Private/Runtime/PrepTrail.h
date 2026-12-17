// How long the ribbon of a basic attack's wind-up lives, per figure: the one number of the hand trails' specs that
// the dispatch needs too (the progress of `basicPrep` runs over 40 % of it). docs/unreal/modules/fx/shared.md,
// "HandTrails.cpp", "Trail specs of every profile" (the rows `ranged` and `melee`) and "SUDO's combo variants".
// Shared/HandTrails.cpp draws with the same numbers and takes them from here.
// Browser reference: figureFx/<figure>.ts (trails.ranged, trails.melee), figureFx/planner.ts:62-72.
#pragma once

#include "CoreMinimal.h"

/**
 * Seconds the wind-up ribbon of a figure's basic attack lives; 0 for a figure that has no wind-up ribbon (AFK, OMA,
 * MVP, OPAL, VOLTY and LUX's ranged attack: fx/shared.md, "Prep-trail entries").
 */
inline float CyberlaneFxPrepTrailLife(FName Figure, bool bMelee, int32 Combo) {
  static const FName Sudo(TEXT("sudo")), Halo(TEXT("halo")), Hush(TEXT("hush")), Magpie(TEXT("magpie"));
  // SUDO's ranged ribbon of the second attack of a row lives 0.28 s, her other ranged ribbons 0.30 s.
  if (Figure == Sudo) return bMelee || Combo % 3 == 1 ? 0.28f : 0.30f;
  if (Figure == Halo) return bMelee ? 0.20f : 0.28f;
  if (Figure == Hush) return bMelee ? 0.28f : 0.22f;
  if (Figure == Magpie) return bMelee ? 0.34f : 0.30f;
  return 0.f;
}
