// Verlet chains for hair, tail and cloth, from docs/unreal/modules/Figures.md §4.8 and its Declarations.
// Browser references: packages/client/src/game/spring.ts and
// packages/client/src/game/springColliders.ts.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Math/Quat.h"
#include "Math/Transform.h"
#include "Math/Vector.h"
#include "UObject/NameTypes.h"

/** A chain of spring bones pulled toward the animated pose. */
struct FCyberlaneSpringChain {
  /** Bones in chain order from root to tip. */
  TArray<FName> Bones;
  /** Dimensionless pull toward the animated pose per 1/60 s substep. */
  float Stiffness;
  /** Fraction of the Verlet velocity lost per substep. */
  float Drag;
  /** Downward acceleration in multiples of 9.81 metres per second squared. */
  float Gravity;
  /** Bone radius in centimetres for collider push-out and the floor clamp. */
  float Radius;
  /** Maximum swing from the animated direction in radians. */
  float SwingLimit;
  /**
   * The joints take the animated pose and are only pushed out of the colliders and off the floor and bent at most
   * MaxJointBend: no pull, velocity, gravity or swing (Figures.md 4.9, SUDO's tail "follows the animated path").
   */
  bool bFollowAnimatedPath = false;
  /** Largest bend in radians between consecutive segments of a chain that follows the animated path; 0 for none. */
  float MaxJointBend = 0.f;
};

/** A collider sphere attached to a figure bone. */
struct FCyberlaneSpringCollider {
  /** Bone that carries the sphere. */
  FName Bone;
  /** Sphere centre in bone-local centimetres. */
  FVector Offset;
  /** Sphere radius in centimetres. */
  float Radius;
};

/** Spring chains, stepped after the clips (Anim/SudoSprings.h binds SUDO's through the figure anim instance). */
class FCyberlaneSpringChains {
public:
  /** Set up the figure's chains and bone-attached collider spheres. */
  void Setup(const TArray<FCyberlaneSpringChain>& Chains, const TArray<FCyberlaneSpringCollider>& Colliders);

  /** Advance from the component-space clip pose by DeltaSeconds (seconds) and output bone-local turns. */
  void Step(const TArray<FTransform>& BonesInComponent, float DeltaSeconds, TMap<FName, FQuat>& OutLocalTurns);

  /** Reset the Verlet history after the body was not drawn or jumped more than 2 m. */
  void Reset();

private:
  struct FBoneState {
    FVector CurrentPosition;
    FVector PreviousPosition;
  };

  TArray<FCyberlaneSpringChain> StoredChains;
  TArray<FCyberlaneSpringCollider> StoredColliders;
  /** Verlet history in chain order, root to tip within each chain. */
  TArray<FBoneState> BoneStates;
};
