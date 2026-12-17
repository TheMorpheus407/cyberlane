#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"
#include "client/view/entities.h"

// FCyberlaneAttackSync, a figure's numbers for its basic attacks (Figures.md 4.9), is declared once, with the registry.

/** Which clip an attack plays and where it stands in time: clip time = (now - StartAt) * Rate, the marker at MarkerAt. */
struct FCyberlaneAttackPlay {
  FName Clip;
  double StartAt = 0.0;
  float Rate = 1.f;
  double MarkerAt = 0.0;
  /** The clip time of the marker (fire or hit). */
  float Marker = 0.2f;
  bool bMelee = false;
};

/** The numbers of a figure by its id ("halo"); the defaults of the shared table for one that is not listed. */
const FCyberlaneAttackSync& CyberlaneAttackSyncOf(FName Figure);

/**
 * Lines a basic attack's clip up with `Action::releaseAt` (Figures.md 4.3). Melee when the target stood within
 * 1.2 m edge to edge, ranged otherwise and without a visible target; `Action::combo` picks the delivered variant.
 * An action known before its release plays its wind-up so that the marker falls on the release; one that starts at
 * its beat starts 0.03 s before its marker, so that the strike shows 30 ms after the beat.
 * `Prepared` is a clip already playing as a pre-coil: it is adopted when its marker lies within 0.08 s.
 */
FCyberlaneAttackPlay CyberlanePlanAttack(const FCyberlaneModelInfo& Model, const FCyberlaneAttackSync& Sync, const cl::view::Action& Action,
                                         double Now, const FCyberlaneAttackPlay* Prepared);
