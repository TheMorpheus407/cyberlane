/**
 * AFK self-cast recipes shared by the cast handlers, from the AfkSelfDash.cpp section
 * of docs/unreal/modules/fx/afk.md. Browser reference: packages/client/src/game/afkFx/selfDash.ts:1-79.
 */
#pragma once

#include "CoreMinimal.h"

class FCyberlaneFxRuntime;
struct FCyberlaneFxBeat;

/** Plays castSelfAnticipation with the self values, or the ultimate values when Beat.bUltimate is set. */
void CyberlaneAfkSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** Plays castSelfRelease with the self values, or the ultimate values when Beat.bUltimate is set. */
void CyberlaneAfkSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
