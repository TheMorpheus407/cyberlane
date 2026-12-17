/**
 * HALO Encore recipes for self casts and ultimates of every shape.
 * Design: docs/unreal/modules/fx/halo.md, "HaloEncore.cpp", and docs/unreal/modules/Fx.md, section 6.
 * Browser reference: packages/client/src/game/haloFx/encoreFx.ts:11-50.
 */
#pragma once

#include "CoreMinimal.h"

/** The runtime for the kit's effects. */
class FCyberlaneFxRuntime;
/** The cast beat carrying the caster's origin, team and ultimate flag. */
struct FCyberlaneFxBeat;

/** castSelfAnticipation at the caster's origin, using Beat.Windup in seconds and the ultimate values if Beat.bUltimate. */
void CyberlaneHaloEncoreAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** castSelfRelease at the caster's origin, using Beat.Radius in metres and the ultimate values if Beat.bUltimate. */
void CyberlaneHaloEncorePeak(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
