// Hush self-cast and ultimate recipes from docs/unreal/modules/fx/hush.md (HushSelfCast.cpp)
// and docs/unreal/modules/Fx.md (line 349).
// Browser reference: packages/client/src/game/hushFx/selfCastFx.ts (lines 10-59).
#pragma once

#include "CoreMinimal.h"

/** Cast beat carrying the caster's origin, windup, radius, team, source and ultimate flag. */
struct FCyberlaneFxBeat;
/** Effects runtime that plays the cast recipe. */
class FCyberlaneFxRuntime;

/** Plays castSelfAnticipation over Beat.Windup (seconds), using the ultimate values when Beat.bUltimate is set. */
void CyberlaneHushSelfCastAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** Plays castSelfRelease with the road mark sized from Beat.Radius, using the ultimate values when Beat.bUltimate is set. */
void CyberlaneHushSelfCastRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
