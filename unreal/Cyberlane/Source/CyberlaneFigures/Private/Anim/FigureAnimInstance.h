#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "FootFrame.h"
#include "JointTurn.h"
#include "FigureAnimInstance.generated.h"

class UAnimSequence;

/** One clip in the blend of a body: which sequence, where in it, how much of it. Weights sum to 1. */
struct FCyberlaneClipTrack {
  UAnimSequence* Sequence = nullptr;
  float Time = 0.f;
  float Weight = 0.f;
  /**
   * A layer is not part of the blend: it comes after it, in the order given, and replaces by its weight the pose of
   * the joints its clip moves, leaving every other joint as it is. For clips that key a few joints of a model and
   * are meant to add up (a structure's `damaged`, `shutdown`, `open`): the import bakes every sequence for all
   * bones, so the joints a clip does not key rest in it, and blending such a clip by weight would pull the whole
   * body towards its rest pose.
   */
  bool bLayer = false;
};

/**
 * What runs after the clips, layers, turns and aim (the springs, Anim/SudoSprings.h), on the thread that evaluates
 * the pose: it gets the pose in component space indexed like the mesh's bones and the frame step in seconds, and
 * returns turns of single joints in their own space (pose rotation x turn, as Anim/JointTurn.h).
 */
using FCyberlanePostMix = TFunction<void(const TArray<FTransform>& Pose, float DeltaSeconds, TMap<FName, FQuat>& OutTurns)>;

/**
 * Plays what the clip director chose: up to four sequences blended by weight, each at the time it was given.
 * Native, without an animation blueprint asset and without a graph: the pose is evaluated here (the proxy's
 * Evaluate), on the engine's worker threads like any other animation instance.
 */
UCLASS(Transient, NotBlueprintable)
class UCyberlaneFigureAnimInstance : public UAnimInstance {
  GENERATED_BODY()
public:
  /** The blend of this frame (game thread). Kept until the next call. */
  void SetTracks(const TArray<FCyberlaneClipTrack>& InTracks);
  const TArray<FCyberlaneClipTrack>& GetTracks() const { return Tracks; }
  /** Turns a bone about the model's up axis on top of the clips (a structure's head following its target). Radians; NAME_None for none. */
  void SetAim(FName Bone, float YawRadians) { AimBone = Bone; AimYaw = YawRadians; }
  FName GetAimBone() const { return AimBone; }
  float GetAimYaw() const { return AimYaw; }
  /** Where the feet of the walk clip belong this frame (Anim/FootPlant.h); a frame without a walk clip plants nothing. */
  void SetFeet(const FCyberlaneFootFrame& InFeet) { Feet = InFeet; }
  const FCyberlaneFootFrame& GetFeet() const { return Feet; }
  /** Turns of single joints on top of the clips and layers (Anim/JointTurn.h); kept until the next call, empty for none. */
  void SetTurns(const TArray<FCyberlaneJointTurn>& InTurns) { Turns = InTurns; }
  const TArray<FCyberlaneJointTurn>& GetTurns() const { return Turns; }
  /** The step after the mix; kept until the next call, unset for none. Its state goes with it: a new one starts afresh. */
  void SetPostMix(FCyberlanePostMix InPostMix) {
    PostMix.Reset();
    if (InPostMix) PostMix = MakeShared<const FCyberlanePostMix>(MoveTemp(InPostMix));
  }
  const TSharedPtr<const FCyberlanePostMix>& GetPostMix() const { return PostMix; }

protected:
  virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
  virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
  TArray<FCyberlaneClipTrack> Tracks;
  FName AimBone;
  float AimYaw = 0.f;
  FCyberlaneFootFrame Feet;
  TArray<FCyberlaneJointTurn> Turns;
  TSharedPtr<const FCyberlanePostMix> PostMix;
  /** Keeps the sequences of the blend alive while they play. */
  UPROPERTY(Transient)
  TArray<TObjectPtr<UAnimSequence>> Held;
};
