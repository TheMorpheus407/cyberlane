#include "FigureAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "FootPlant.h"

/** Turns one joint in its own space on top of the pose (pose rotation x Turn); a joint the pose lacks is left. */
static void TurnJoint(FCompactPose& Pose, FName Name, const FQuat& Turn) {
  const FBoneContainer& Bones = Pose.GetBoneContainer();
  const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
  if (MeshIndex == INDEX_NONE) return;
  const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
  if (Bone.GetInt() != INDEX_NONE) Pose[Bone].SetRotation((Pose[Bone].GetRotation() * Turn).GetNormalized());
}

/** The worker-thread side: a copy of the tracks, taken on the game thread before each update. */
struct FCyberlaneFigureAnimProxy : public FAnimInstanceProxy {
  FCyberlaneFigureAnimProxy() = default;
  explicit FCyberlaneFigureAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

  virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override {
    FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
    const UCyberlaneFigureAnimInstance* Instance = CastChecked<UCyberlaneFigureAnimInstance>(InAnimInstance);
    Tracks = Instance->GetTracks();
    AimBone = Instance->GetAimBone();
    AimYaw = Instance->GetAimYaw();
    Feet = Instance->GetFeet();
    Turns = Instance->GetTurns();
    PostMix = Instance->GetPostMix();
  }

  virtual bool Evaluate(FPoseContext& Output) override {
    float Total = 0.f, WalkWeight = 0.f;
    FCyberlaneFootPositions WalkFeet;
    for (const FCyberlaneClipTrack& Track : Tracks) {
      if (!Track.Sequence || Track.Weight <= 0.0005f || Track.bLayer) continue;
      const FAnimExtractContext At(static_cast<double>(Track.Time), false);
      if (Total <= 0.f) {
        FAnimationPoseData Data(Output);
        Track.Sequence->GetAnimationPose(Data, At);
        Total = Track.Weight;
        if (Track.Sequence == Feet.Walk) {
          CyberlaneFootPositions(Feet, Output.Pose, WalkFeet);
          WalkWeight = Track.Weight;
        }
      } else {
        FPoseContext Other(Output);
        FAnimationPoseData OtherData(Other);
        Track.Sequence->GetAnimationPose(OtherData, At);
        if (Track.Sequence == Feet.Walk) {
          CyberlaneFootPositions(Feet, Other.Pose, WalkFeet);
          WalkWeight = Track.Weight;
        }
        FAnimationPoseData Data(Output);
        FAnimationRuntime::BlendTwoPosesTogetherInPlace(Data, OtherData, Total / (Total + Track.Weight));
        Total += Track.Weight;
      }
    }
    if (Total <= 0.f) Output.ResetToRefPose();
    // The walk's standing feet hold the ground (Anim/FootPlant.h), as far as the walk clip is in the blend.
    if (WalkWeight > 0.f) CyberlanePlantFeet(Feet, WalkFeet, WalkWeight / Total, Output.Pose);
    for (const FCyberlaneClipTrack& Track : Tracks) {
      if (!Track.Sequence || Track.Weight <= 0.0005f || !Track.bLayer) continue;
      const TBitArray<>& Mask = MovedBones(Track.Sequence, Output);
      FPoseContext Layer(Output);
      FAnimationPoseData LayerData(Layer);
      Track.Sequence->GetAnimationPose(LayerData, FAnimExtractContext(static_cast<double>(Track.Time), false));
      const float W = FMath::Min(1.f, Track.Weight);
      for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex()) {
        if (!Mask.IsValidIndex(Bone.GetInt()) || !Mask[Bone.GetInt()]) continue;
        FTransform Blended;
        Blended.Blend(Output.Pose[Bone], Layer.Pose[Bone], W);
        Blended.NormalizeRotation();
        Output.Pose[Bone] = Blended;
      }
    }
    for (const FCyberlaneJointTurn& Turn : Turns) TurnJoint(Output.Pose, Turn.Bone, Turn.Turn);
    if (!AimBone.IsNone() && FMath::Abs(AimYaw) > 1e-4f) {
      // The turn is about the model's up axis, whatever the bones above it do: taken into the bone's own space.
      const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
      const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(AimBone);
      const FCompactPoseBoneIndex Bone = MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
      if (Bone.GetInt() != INDEX_NONE) {
        FQuat Above = FQuat::Identity;
        for (FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(Bone); Parent.GetInt() != INDEX_NONE; Parent = Output.Pose.GetParentBoneIndex(Parent))
          Above = Output.Pose[Parent].GetRotation() * Above;
        const FQuat Turn(FVector::UpVector, AimYaw);
        Output.Pose[Bone].SetRotation((Above.Inverse() * Turn * Above * Output.Pose[Bone].GetRotation()).GetNormalized());
      }
    }
    if (PostMix) {
      // The pose in component space by the mesh's bone indices; a bone this pose leaves out stays at the origin.
      FCSPose<FCompactPose> Component;
      Component.InitPose(Output.Pose);
      const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
      InComponent.Init(FTransform::Identity, Bones.GetReferenceSkeleton().GetNum());
      for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
        InComponent[Bones.MakeMeshPoseIndex(Bone).GetInt()] = Component.GetComponentSpaceTransform(Bone);
      (*PostMix)(InComponent, GetDeltaSeconds(), PostTurns);
      for (const TPair<FName, FQuat>& Turn : PostTurns) TurnJoint(Output.Pose, Turn.Key, Turn.Value);
    }
    return true;
  }

  /**
   * The joints a clip moves: those whose pose leaves the rest pose at some time of the clip (a joint the clip does
   * not key was baked at rest). Found once per sequence by sampling it 32 times.
   */
  const TBitArray<>& MovedBones(const UAnimSequence* Sequence, FPoseContext& Like) {
    if (const TBitArray<>* Known = Moved.Find(Sequence)) return *Known;
    TBitArray<> Bits(false, Like.Pose.GetNumBones());
    const float Length = Sequence->GetPlayLength();
    const int32 Samples = 31;
    for (int32 I = 0; I <= Samples; ++I) {
      FPoseContext At(Like);
      FAnimationPoseData Data(At);
      Sequence->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Length * I / Samples), false));
      for (FCompactPoseBoneIndex Bone : At.Pose.ForEachBoneIndex()) {
        const FTransform& Rest = At.Pose.GetRefPose(Bone);
        const FTransform& Now = At.Pose[Bone];
        if (!Now.GetTranslation().Equals(Rest.GetTranslation(), 0.01) || !Now.GetRotation().Equals(Rest.GetRotation(), 1e-4) || !Now.GetScale3D().Equals(Rest.GetScale3D(), 1e-4))
          Bits[Bone.GetInt()] = true;
      }
    }
    return Moved.Add(Sequence, MoveTemp(Bits));
  }

  TArray<FCyberlaneClipTrack> Tracks;
  TMap<const UAnimSequence*, TBitArray<>> Moved;
  FName AimBone;
  float AimYaw = 0.f;
  FCyberlaneFootFrame Feet;
  TArray<FCyberlaneJointTurn> Turns;
  TSharedPtr<const FCyberlanePostMix> PostMix;
  TArray<FTransform> InComponent;
  TMap<FName, FQuat> PostTurns;
};

void UCyberlaneFigureAnimInstance::SetTracks(const TArray<FCyberlaneClipTrack>& InTracks) {
  Tracks = InTracks;
  Held.Reset(Tracks.Num());
  for (const FCyberlaneClipTrack& Track : Tracks) Held.Add(Track.Sequence);
}

FAnimInstanceProxy* UCyberlaneFigureAnimInstance::CreateAnimInstanceProxy() {
  return new FCyberlaneFigureAnimProxy(this);
}

void UCyberlaneFigureAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) {
  delete static_cast<FCyberlaneFigureAnimProxy*>(InProxy);
}
