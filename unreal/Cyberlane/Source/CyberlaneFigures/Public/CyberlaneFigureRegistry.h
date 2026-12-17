/** Operative figure registry from docs/unreal/modules/Figures.md §3 and §4.9. Browser files: none. */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"
#include "Templates/Function.h"

/** Context for the Operative's figure-specific extras. */
struct FCyberlaneFigureExtras;

/**
 * A figure's numbers for its basic attacks, in seconds (Figures.md 4.9, from basicAttackSync.ts and the figures'
 * attackSync.ts): the clip time at which a ranged attack fires and a melee attack hits, for the base clip and every
 * variant of it, how long before the release the own Operative's wind-up is retimed, and the trail's lead. The
 * defaults are the shared table's. Declared here only; Anim/AttackTiming.h includes this header.
 */
struct FCyberlaneAttackSync {
  float FireMarker = 0.2f;
  float HitMarker = 0.25f;
  float WindupLeadRanged = 0.2f;
  float WindupLeadMelee = 0.25f;
  float TrailLead = 0.f;
};

/** One Operative figure (docs/unreal/modules/Figures.md, Operatives/<Name>.cpp). Id is the figure id of the content (for example halo). */
struct FCyberlaneFigureEntry {
  /** Full Unreal object path of the imported skeletal mesh under /Game/Figures/. */
  FString Mesh;
  /** Travel speed of the authored run clip in metres per second. */
  float RunSpeed;
  /** Vertical lift of the health bar in metres. */
  float BarLift;
  /** Unitless multiplier on hit recoil. */
  float RecoilScale;
  /** Unitless multiplier on the emissive LED mask. */
  float LedCore = 0.68f;
  /** Socket used to locate the muzzle. */
  FName MuzzleSocket;
  /** Socket offset in metres along the model's axes (x, up, front). */
  FVector MuzzleOffset = FVector::ZeroVector;
  /** Basic attack markers and wind-up and trail leads in seconds. */
  FCyberlaneAttackSync Sync;
  /** Applies figure-specific extras to the Operative. */
  TFunction<void(FCyberlaneFigureExtras&)> Extras;
};
/** Operative figures indexed by content id. */
using FCyberlaneFigureRegistry = TCyberlaneRegistry<FCyberlaneFigureEntry>;
/** Accessor for the module's Operative figure registry. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEFIGURES_API, Figure)
