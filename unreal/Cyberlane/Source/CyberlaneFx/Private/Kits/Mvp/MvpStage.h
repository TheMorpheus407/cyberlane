// MVP self-cast recipes from docs/unreal/modules/fx/mvp.md, section MvpStage.cpp.
// Browser reference: packages/client/src/game/mvpFx/stageFx.ts, lines 1-105.
#pragma once

#include "CoreMinimal.h"

class FCyberlaneFxRuntime;
struct FCyberlaneFxBeat;

/** castSelfAnticipation winds the mainspring tight over Beat.Windup (seconds), using the ultimate values when Beat.bUltimate is set. */
void CyberlaneMvpSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);

/** castSelfRelease lets the spring expand to the area's radius from Beat.Radius (metres), using the ultimate values when Beat.bUltimate is set. */
void CyberlaneMvpSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
