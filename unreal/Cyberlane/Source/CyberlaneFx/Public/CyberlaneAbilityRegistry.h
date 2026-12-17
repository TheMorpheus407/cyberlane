#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

class FCyberlaneFxRuntime;
struct FCyberlaneFxBeat;

/**
 * The effect of one beat of one kit (Kits/<Figure>/<Figure><Beat>.cpp). Id is "<figure>.<beat>", where beat is one
 * of the names of docs/unreal/modules/Fx.md, section 4 (basicHit, castLineRelease, uplinkDepart, ...).
 */
struct FCyberlaneAbilityEntry {
  FName Kit;
  void (*Play)(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) = nullptr;
};
using FCyberlaneAbilityRegistry = TCyberlaneRegistry<FCyberlaneAbilityEntry>;
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFX_API, Ability)
