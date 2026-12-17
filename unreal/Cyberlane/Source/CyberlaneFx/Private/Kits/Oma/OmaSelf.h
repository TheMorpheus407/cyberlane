/**
 * OMA's self and ultimate plant recipes from the OmaSelf.cpp section of docs/unreal/modules/fx/oma.md.
 * Browser reference: packages/client/src/game/omaFx/selfFx.ts (lines 1-72).
 */
#pragma once

#include "CoreMinimal.h"

/** The runtime that plays the plant effects. */
class FCyberlaneFxRuntime;
/** The cast beat carrying the ultimate flag. */
struct FCyberlaneFxBeat;

/** Plays castSelfAnticipation with the self values, or the ultimate values if Beat.bUltimate. */
void CyberlaneOmaPlantAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** Plays castSelfRelease with the self values, or the ultimate values if Beat.bUltimate. */
void CyberlaneOmaPlantRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
