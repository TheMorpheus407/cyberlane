// VOLTY's self cast and his ultimate: the two recipes as functions, for VoltySelf.cpp's own registrations and for
// VoltyCast.cpp, whose handlers hand every cast with bUltimate to them whatever its shape.
// docs/unreal/modules/fx/volty.md, "VoltySelf.cpp". Browser reference: voltyFx/selfFx.ts:1-47, voltyKit.ts:37-52.
#pragma once

#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/volty.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneVoltySelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/volty.md for this cast, likewise. */
void CyberlaneVoltySelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
