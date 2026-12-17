// Body facing and turn rate, from docs/unreal/modules/Figures.md section 4.6 (Anim/Facing).
// Browser reference: packages/client/src/game/units.ts lines 675-687 and 838-849.
#pragma once

#include "CoreMinimal.h"

/**
 * How fast a body turns to where it travels, as the factor of an exponential approach per second: 14, and while an
 * Uplink is channelled 5.5 for HALO and 6 for OMA. `Figure` is the figure's id ("halo"); NAME_None for a unit.
 */
float CyberlaneTurnRate(FName Figure, bool bUplink);

/**
 * The body's yaw in degrees after DeltaSeconds: it closes the share min(1, DeltaSeconds x TurnRate) of what is left
 * to TargetDegrees, the short way round. A TurnRate of 0 or less snaps to the target.
 * The caller decides what the target and the rate are (4.6): the travel direction at CyberlaneTurnRate; the aim of an
 * attack or cast with a snap at its release, after which the body keeps that facing for 0.14 s (it holds the time
 * itself, `ReleaseFacingUntil`, and passes the aim with a snap until then); the own Operative's Entity::facing with a snap.
 */
float CyberlaneTurnYaw(float YawDegrees, float TargetDegrees, float DeltaSeconds, float TurnRate);
