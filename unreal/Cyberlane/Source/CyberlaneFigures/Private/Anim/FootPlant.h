#pragma once
#include "CoreMinimal.h"
#include "BonePose.h"
#include "FigureAnimInstance.h"
#include "FootFrame.h"
#include "Gait.h"

/** The foot joints of the walk clip's own pose, in the component's space: what the swing is scaled from. */
using FCyberlaneFootPositions = TArray<FVector, TInlineAllocator<6>>;

/**
 * Keeps standing feet on the ground. A walk clip plays in place, so a foot that stands must travel back under the
 * body exactly as the body moves on. Per body and frame (game thread): which foot stands by the clip's time; a
 * foot that comes down is pinned to the spot of the street it came down on and stays there until the clip lifts
 * it; the stride is as long as the pace of the frame says (CyberlanePace). The pose (worker thread) then bends
 * each leg to its foot's place and lets the body down where a stride is longer than the leg.
 * Nothing here changes a clip: it is how the engine uses the delivered walk.
 */
class FCyberlaneFootPlant {
public:
  /**
   * `Tracks`: the blend of this frame. `Walk`: the gait's clip as loaded for this model (nullptr: none).
   * `ToWorld`: the mesh component's transform of this frame. `Travel`: the body's direction over the map (zero
   * when it stands). `MirrorX`: -1 when the import mirrored the model's side axis against the delivered file.
   * Called every frame, also when the body stands (it remembers where the body was).
   */
  /** Where a joint was in the component's space in the pose drawn last (false: not known). */
  using FFootNow = TFunctionRef<bool(FName, FVector2D&)>;
  void Update(const FCyberlaneGait* Gait, const UAnimSequence* Walk, const TArray<FCyberlaneClipTrack>& Tracks, const FTransform& ToWorld,
              const FCyberlanePace& Pace, const FVector2D& Travel, float MirrorX, float DeltaSeconds, FFootNow FootNow, FCyberlaneFootFrame& Out);

private:
  FTransform LastToWorld;
  bool bPlaced = false;
  float LastWeight = 0.f;
  struct FFoot {
    bool bPinned = false;
    int32 Stance = -1;
    int32 Spent = -1;       // the stance it lifted from early
    double SpentAt = 0.0;
    FVector2D World = FVector2D::ZeroVector;  // where it stands on the street (Unreal world, centimetres)
    FVector2D Last = FVector2D::ZeroVector;   // where that is in the component's space this frame
    FVector2D Offset = FVector2D::ZeroVector;
  };
  TArray<FFoot, TInlineAllocator<6>> Feet;
  FVector2D Axis = FVector2D(0.0, 1.0);
};

/**
 * The check's probe (-CyberlaneGaitProbe): logs where each foot joint of a walking body is on the street and
 * whether the clip has it standing, one line per foot and frame ("CYBERLANE loco ..."): from it one
 * reads how far standing feet slide.
 */
void CyberlaneFootProbe(const class USkeletalMeshComponent& Mesh, const FCyberlaneFootFrame& Frame, FName Model, const FCyberlanePace& Pace);

/** The foot joints of `Pose` (the walk clip's own pose) in the component's space, in the order of `Frame.Feet`. */
void CyberlaneFootPositions(const FCyberlaneFootFrame& Frame, const FCompactPose& Pose, FCyberlaneFootPositions& Out);

/**
 * Bends the legs of `Pose` (the finished blend) so that each foot is where `Frame` puts it, as far as `Weight`
 * (the walk clip's share of the blend) says. `WalkFeet`: CyberlaneFootPositions of the walk clip's pose.
 */
void CyberlanePlantFeet(const FCyberlaneFootFrame& Frame, const FCyberlaneFootPositions& WalkFeet, float Weight, FCompactPose& Pose);
