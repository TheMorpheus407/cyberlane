#pragma once
#include "CoreMinimal.h"

/**
 * A turn of one joint in its own space, put on top of the pose the clips gave it (pose rotation x Turn), after the
 * blend and the layers. What procedural motion hands to the anim instance: the fall of an Operative
 * (Anim/FallPose.h), the springs (Anim/SpringChains.h).
 */
struct FCyberlaneJointTurn {
  FName Bone;
  FQuat Turn = FQuat::Identity;
};
