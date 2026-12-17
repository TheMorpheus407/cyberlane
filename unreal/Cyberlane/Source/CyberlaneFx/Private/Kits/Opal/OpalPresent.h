// Opal's self-cast recipes from docs/unreal/modules/fx/opal.md, section "OpalPresent.cpp".
// Browser references: packages/client/src/game/opalFx/presentFx.ts (lines 1-116)
// and packages/client/src/game/opalFx/opalKit.ts (lines 16, 64-68).
#pragma once

#include "CoreMinimal.h"

/** The runtime that plays the cast's effects. */
class FCyberlaneFxRuntime;

/** The beat carrying the cast's origin, windup, radius, team, source and ultimate flag. */
struct FCyberlaneFxBeat;

/** Plays castSelfAnticipation with the self values, or the ultimate values if Beat.bUltimate. */
void CyberlaneOpalSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** Plays castSelfRelease with the self values, or the ultimate values if Beat.bUltimate. */
void CyberlaneOpalSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
