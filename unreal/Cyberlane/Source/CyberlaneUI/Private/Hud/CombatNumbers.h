// The placing of numbers on the screen that CombatNumbers and CreditFloats share. Design:
// docs/unreal/modules/ui/hud.md, section CombatNumbers.cpp ("PlaceNumber", "ClearOfPanels", "Rise").
// Browser reference: game/combatNumberLayout.ts.
#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

namespace CyberlaneCombatNumbers {

/** Half the height of a number's box, px. */
inline constexpr float HalfHeight = 13.f;

/**
 * "PlaceNumber": the first free place for a number around (X, Y): columns near the target's centre and rows above
 * its bar before widening sideways. Side is -1 or +1. False when no place is clear of the obstacles in a W x H viewport.
 */
bool PlaceNumber(float X, float Y, int32 Side, float Half, TConstArrayView<FSlateRect> Obstacles, float W, float H, FVector2D& OutCentre);
/** "ClearOfPanels": the vertical centre that keeps the box (X +- Half, Y +- HalfBoxHeight) off every panel it overlaps. */
float ClearOfPanels(float X, float Y, float Half, float HalfBoxHeight, TConstArrayView<FSlateRect> Panels, float H);
/** "Rise": how far a number has risen at this age, px upward. */
float Rise(double AgeSeconds);

}  // namespace CyberlaneCombatNumbers
