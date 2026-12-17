// MAGPIE's roar recipes for self and ultimate casts.
// Design: docs/unreal/modules/fx/magpie.md, MagpieMove.cpp.
// Browser reference: packages/client/src/game/magpieFx/moveFx.ts:1-75.
#pragma once

#include "CoreMinimal.h"

class FCyberlaneFxRuntime;
struct FCyberlaneFxBeat;

/** Plays castSelfAnticipation: a gear tightens under MAGPIE, with ultimate values when Beat.bUltimate is set. */
void CyberlaneMagpieRoarAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** Plays castSelfRelease: two standing arcs form a V, with ultimate values when Beat.bUltimate is set. */
void CyberlaneMagpieRoarRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
