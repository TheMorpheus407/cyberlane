/**
 * HALO cast anticipation and release helpers from docs/unreal/modules/fx/halo.md,
 * section HaloCountIn.cpp (319-333). Browser reference:
 * packages/client/src/game/haloFx/countInFx.ts:17-40.
 */
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

/** Returns the cast with its muzzle at the mic head if available at Now (display-clock seconds). */
FCyberlaneFxBeat HaloAtMic(const FCyberlaneFxBeat& Cast, double Now);

/** Starts the ribbon, silver flare, closing rings and cobalt light for the cast kind.
 *  An ultimate uses the self gesture. A move has no gesture of its own. */
void HaloCountIn(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Cast, FName Kind, bool bUltimate);
