// SUDO's spring chains and colliders (Figures.md 4.8 and 4.9; art/models/operatives/operatives_table.json
// `springChains`, `colliders`), run after the clips through the figure anim instance.
#pragma once

#include "CoreMinimal.h"
#include "FigureAnimInstance.h"
#include "SpringChains.h"

class USkeletalMeshComponent;

/** Chains that are tested against the same spheres; each set keeps its own Verlet history. */
struct FCyberlaneSpringSet {
  TArray<FCyberlaneSpringChain> Chains;
  TArray<FCyberlaneSpringCollider> Colliders;
};

/** SUDO's four sets: the tail against all 13 spheres, the hair against none, the lanyard against the chest, the skirt against the thighs. */
TArray<FCyberlaneSpringSet> CyberlaneSudoSprings();

/** A figure's springs bound to its lead mesh, without history, as the step after the mix; unset for a figure without chains. */
FCyberlanePostMix CyberlaneSpringsOf(FName Figure, const USkeletalMeshComponent& Lead);
