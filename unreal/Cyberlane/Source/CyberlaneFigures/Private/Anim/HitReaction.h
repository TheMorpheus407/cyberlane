// Additive flinch, procedural recoil and hit flash for a drawn Operative.
// docs/unreal/modules/Figures.md section 4.5, Anim/HitReaction.
// packages/client/src/game/figureAnim.ts lines 617-639
// packages/client/src/game/figures.ts lines 926-943
// packages/client/src/game/hitFeedbackModel.ts

#pragma once

#include "CoreMinimal.h"
#include "Math/Rotator.h"
#include "Math/Vector.h"
#include "Math/Vector2D.h"
#include "UObject/NameTypes.h"

namespace cl::view {
/** Damage beat on a drawn Operative. */
struct Damage;
}  // namespace cl::view

/** Recoil, additive upper-body flinch and material flash at the sampled time. */
struct FCyberlaneHitPose {
  /** Root displacement in Unreal centimetres along the hit direction. */
  FVector RootPush;

  /** Additive spine recoil in degrees. */
  FRotator Spine;

  /** Additive chest recoil in degrees. */
  FRotator Chest;

  /** Additive head recoil in degrees. */
  FRotator Head;

  /** Unitless weight of the upper-body hit clip, additive against its first frame. */
  float FlinchWeight;

  /** Playback time of the hit clip in seconds. */
  float FlinchTime;

  /** Unitless HitFlash material parameter. */
  float Flash;
};

/** Hit reaction owned by the Operative's body. */
class FCyberlaneHitReaction {
public:
  /** A damage beat at Now (seconds). From is the vector from the body to what hit it, in map metres (the attacker's
   *  place, or Damage::pos of an unseen one, minus the body's place); it need not be of length 1. Every hit sets the
   *  flash and the recoil; the flinch is throttled to one per 0.22 s, which a heavy hit passes unless the last one
   *  was heavy too (figureAnim.ts 614-622). A lethal hit and reduced motion give no reaction. */
  void Hit(const cl::view::Damage& Damage, FVector2D From, double Now, bool bReducedMotion);

  /** The body died or was made anew: nothing of an earlier hit shows (the browser's hit() and recoil stop at death). */
  void Clear();

  /** Sample the reaction at Now in seconds with the figure's unitless RecoilScale.
   *  The additive flinch is suppressed while stun, dash or respawn plays. */
  FCyberlaneHitPose Pose(double Now, float RecoilScale, FName PlayingClip) const;

private:
  double LastFlashAt = TNumericLimits<double>::Lowest();
  double LastFlinchAt = TNumericLimits<double>::Lowest();
  bool bLastHeavy = false;
  FVector2D PushDirection = FVector2D::ZeroVector;
  bool bHoldFlinchPeak = false;
};
