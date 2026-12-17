// Standing feet stay where they stand (FootPlant.h). Two halves: the game thread decides where each foot belongs
// (Update), the pose's evaluation bends the legs there (CyberlanePlantFeet).
#include "FootPlant.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFeet, Log, All);

namespace {
/** How far the body may be let down for a longer stride, in leg lengths (Build/measure_stride.py: DROP). */
constexpr double kDrop = 0.10;
/** A leg is bent to at most this share of its length; beyond it the foot cannot be reached. */
constexpr double kStraight = 0.97;
/** How far a pinned foot may be from the middle of its stance before it lifts early, in halves of the longest stride. */
constexpr double kLeash = 1.05;
/** How fast a lifted foot gives up the place it stood on, per second at rate 1. */
constexpr double kRelease = 16.0;
/** How high a foot is carried between two stances of a run with flight, in leg lengths (at no stance at all). */
constexpr double kHop = 0.14;

FCompactPoseBoneIndex BoneOf(const FCompactPose& Pose, FName Name) {
  const FBoneContainer& Bones = Pose.GetBoneContainer();
  const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
  return MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
}

FTransform InComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Bone) {
  FTransform Out = Pose[Bone];
  for (FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone); Parent.GetInt() != INDEX_NONE; Parent = Pose.GetParentBoneIndex(Parent))
    Out = Out * Pose[Parent];
  return Out;
}

FVector2D Flat(const FVector& V) { return FVector2D(V.X, V.Y); }
}  // namespace

void FCyberlaneFootPlant::Update(const FCyberlaneGait* Gait, const UAnimSequence* Walk, const TArray<FCyberlaneClipTrack>& Tracks,
                                 const FTransform& ToWorld, const FCyberlanePace& Pace, const FVector2D& Travel, float MirrorX,
                                 float DeltaSeconds, FFootNow FootNow, FCyberlaneFootFrame& Out) {
  Out.Walk = nullptr;
  Out.Feet.Reset();
  float Time = -1.f, Weight = 0.f;
  if (Gait && Walk) {
    for (const FCyberlaneClipTrack& Track : Tracks) {
      if (Track.Sequence == Walk && Track.Weight > 0.0005f) {
        Time = Track.Time;
        Weight = Track.Weight;
      }
    }
  }
  const FTransform Earlier = bPlaced ? LastToWorld : ToWorld;
  LastToWorld = ToWorld;
  bPlaced = true;
  // The frame is applied before the meshes evaluate (Game.md 4): the pose made from this frame's feet is drawn in this
  // frame with this frame's transform. The pose read back (FootNow) is the last frame's, drawn with `Earlier`.
  const FTransform Shown = ToWorld;
  // While the walk comes into the blend (a start), a foot that stands holds its spot in full: the body is already
  // moving at its speed, and a foot blended in by the clip's weight would be carried along with it.
  const bool bRising = Weight >= LastWeight - 1e-4f;
  LastWeight = Weight;
  if (Time < 0.f) {
    Feet.Reset();
    Axis = FVector2D(0.0, 1.0);
    return;
  }
  Feet.SetNum(Gait->Legs.Num());

  // The way the body travels, seen from the body: the stride lies along it (a body that faces its target and
  // walks elsewhere steps where it goes). It turns smoothly, at once it would throw a swinging foot across.
  FVector2D Want(0.0, 1.0);
  if (!Travel.IsNearlyZero()) {
    const FVector Local = ToWorld.InverseTransformVectorNoScale(FVector(Travel.X, Travel.Y, 0.0));
    if (!Flat(Local).IsNearlyZero()) Want = Flat(Local).GetSafeNormal();
  }
  // It follows slowly (6 per second, at most 5 rad/s): through a quick turn of the body the stride stays under the body.
  const double Angle = FMath::Atan2(Axis.X * Want.Y - Axis.Y * Want.X, FVector2D::DotProduct(Axis, Want));
  const double Turn = FMath::Clamp(Angle * FMath::Min(1.0, DeltaSeconds * 6.0), -DeltaSeconds * 5.0, DeltaSeconds * 5.0);
  Axis = Axis.GetRotated(FMath::RadiansToDegrees(Turn)).GetSafeNormal();
  if (Axis.IsNearlyZero()) Axis = FVector2D(0.0, 1.0);

  Out.Walk = Walk;
  Out.Stride = Pace.Stride;
  Out.Axis = Axis;
  Out.Carrier = Gait->Legs[0].Carrier;
  const auto Place = [MirrorX](const FVector2D& Model) { return FVector2D(Model.X * MirrorX * 100.0, Model.Y * 100.0); };
  for (int32 I = 0; I < Gait->Legs.Num(); ++I) {
    const FCyberlaneLeg& Leg = Gait->Legs[I];
    FFoot& Foot = Feet[I];
    FCyberlaneFootTarget& Target = Out.Feet.AddDefaulted_GetRef();
    Target.Upper = Leg.Upper;
    Target.Lower = Leg.Lower;
    Target.Foot = Leg.Foot;
    FVector2D Centre = FVector2D::ZeroVector;
    for (const FCyberlaneStance& S : Leg.Stances) Centre += (Place(S.Down) + Place(S.Up)) * (0.5 / Leg.Stances.Num());
    Target.Centre = Centre;
    // Where the clip has the standing foot at share U of a stance, with the stride of this frame: on a straight
    // line from where it comes down to where it lifts, so that it travels back evenly.
    const auto Standing = [&](const FCyberlaneStance& S, double U) {
      const FVector2D At = FMath::Lerp(Place(S.Down), Place(S.Up), U) - Centre;
      return Centre + FVector2D(At.X, 0.0) + Axis * (At.Y * Pace.Stride);
    };
    int32 Index = INDEX_NONE;
    double Share = 0.0;
    for (int32 S = 0; S < Leg.Stances.Num(); ++S) {
      for (const float T : {Time, Time + Gait->Length}) {
        if (T >= Leg.Stances[S].From && T <= Leg.Stances[S].To) {
          Index = S;
          Share = (T - Leg.Stances[S].From) / (Leg.Stances[S].To - Leg.Stances[S].From);
        }
      }
    }
    // A body faster than its longest stride at its quickest pace runs with both feet off the ground in between:
    // the foot stands only for the middle share of the clip's stance and is carried, a little lifted, before and after.
    const double Planted = FMath::Clamp(static_cast<double>(Pace.Plant), 0.3, 1.0), Before = (1.0 - Planted) / 2.0;
    // A standing foot keeps its spot wherever the leg reaches it, also when the clip is not where the body is
    // (a start before the pace has caught up, a turn). When the body has gone further than this stance carries
    // (it sped up in mid-step, it jumped), the foot lifts early and is carried for the rest of the clip's stance:
    // a foot in the air does not slide.
    if (Index != INDEX_NONE && Foot.bPinned && Foot.Stance == Index) {
      const FVector2D Off = Flat(Shown.InverseTransformPosition(FVector(Foot.World.X, Foot.World.Y, Shown.GetLocation().Z))) - Centre;
      const double Leash = kLeash * 0.5 * Gait->Reach * FVector2D::Distance(Place(Leg.Stances[Index].Down), Place(Leg.Stances[Index].Up));
      if (Off.SizeSquared() > Leash * Leash) {
        Foot.bPinned = false;
        Foot.Spent = Index;
        Foot.SpentAt = Share;
        Foot.Offset = Centre + Off.GetSafeNormal() * Leash - Standing(Leg.Stances[Index], 1.0);
      }
    }
    if (Foot.Spent != Index) Foot.Spent = INDEX_NONE;
    const bool bSpent = Index != INDEX_NONE && Foot.Spent == Index;
    if (Index != INDEX_NONE && (bSpent || Share < Before || Share > 1.0 - Before)) {
      const bool bAhead = !bSpent && Share < Before;
      if (Foot.bPinned) {
        Foot.bPinned = false;
        Foot.Offset = Foot.Last - Standing(Leg.Stances[Index], 1.0);
      }
      Foot.Stance = INDEX_NONE;
      Foot.Offset *= FMath::Exp(-DeltaSeconds * Pace.Rate * kRelease);
      Target.bStance = true;
      Target.Stance = Standing(Leg.Stances[Index], bAhead ? 0.0 : 1.0) + (bAhead ? FVector2D::ZeroVector : Foot.Offset);
      Target.Lift = bSpent ? 0.5 * kHop * Leg.Length * 100.0 * FMath::Sin(PI * FMath::Clamp((Share - Foot.SpentAt) / FMath::Max(1e-3, 1.0 - Foot.SpentAt), 0.0, 1.0))
                           : kHop * Leg.Length * 100.0 * (1.0 - Planted) * FMath::Sin(PI * (bAhead ? Share : 1.0 - Share) / Before);
    } else if (Index != INDEX_NONE) {
      const FVector2D Clip = Standing(Leg.Stances[Index], (Share - Before) / Planted);
      Target.bPinned = true;
      if (!Foot.bPinned || Foot.Stance != Index) {
        // It comes down: this spot of the street is its own until the clip lifts it.
        Foot.bPinned = true;
        Foot.Stance = Index;
        FVector2D Stands;
        if (Weight < 0.99f && bRising && FootNow(Leg.Foot, Stands)) {
          // The walk begins: the foot stands where the pose before had it (the idle's place), not where the clip would.
          Foot.World = Flat(Earlier.TransformPosition(FVector(Stands.X, Stands.Y, 0.0)));
          Foot.Last = Flat(Shown.InverseTransformPosition(FVector(Foot.World.X, Foot.World.Y, Shown.GetLocation().Z)));
        } else {
          Foot.World = Flat(Shown.TransformPosition(FVector(Clip.X, Clip.Y, 0.0)));
          Foot.Last = Clip;
        }
      } else {
        Foot.Last = Flat(Shown.InverseTransformPosition(FVector(Foot.World.X, Foot.World.Y, Shown.GetLocation().Z)));
      }
      Foot.Offset = FVector2D::ZeroVector;
      Target.bStance = true;
      Target.Stance = Foot.Last;
      Target.World = Foot.World;
      Target.Hold = bRising ? 1.f : 0.f;
    } else {
      if (Foot.bPinned) {
        // It lifts from where it stood, which may be a little off the clip's place, and swings in from there.
        Foot.bPinned = false;
        if (Leg.Stances.IsValidIndex(Foot.Stance)) Foot.Offset = Foot.Last - Standing(Leg.Stances[Foot.Stance], 1.0);
      }
      Foot.Offset *= FMath::Exp(-DeltaSeconds * Pace.Rate * kRelease);
      Target.Offset = Foot.Offset;
    }
  }
}

void CyberlaneFootPositions(const FCyberlaneFootFrame& Frame, const FCompactPose& Pose, FCyberlaneFootPositions& Out) {
  Out.Reset();
  for (const FCyberlaneFootTarget& Target : Frame.Feet) {
    const FCompactPoseBoneIndex Foot = BoneOf(Pose, Target.Foot);
    if (Foot.GetInt() == INDEX_NONE) {
      Out.Reset();
      return;
    }
    Out.Add(InComponent(Pose, Foot).GetLocation());
  }
}

void CyberlanePlantFeet(const FCyberlaneFootFrame& Frame, const FCyberlaneFootPositions& WalkFeet, float Weight, FCompactPose& Pose) {
  if (!Frame.Walk || Weight <= 0.001f || WalkFeet.Num() != Frame.Feet.Num() || !Frame.Feet.Num()) return;
  const FCompactPoseBoneIndex Carrier = BoneOf(Pose, Frame.Carrier);
  if (Carrier.GetInt() == INDEX_NONE) return;
  const FCompactPoseBoneIndex Above = Pose.GetParentBoneIndex(Carrier);
  const FTransform AboveSpace = Above.GetInt() != INDEX_NONE ? InComponent(Pose, Above) : FTransform::Identity;
  FTransform CarrierSpace = Pose[Carrier] * AboveSpace;

  struct FLeg {
    FCompactPoseBoneIndex Upper{INDEX_NONE}, Lower{INDEX_NONE}, Foot{INDEX_NONE};
    FTransform UpperSpace, LowerSpace, FootSpace;
    FVector Target = FVector::ZeroVector;
  };
  TArray<FLeg, TInlineAllocator<6>> Legs;
  for (int32 I = 0; I < Frame.Feet.Num(); ++I) {
    const FCyberlaneFootTarget& T = Frame.Feet[I];
    FLeg Leg;
    Leg.Upper = BoneOf(Pose, T.Upper);
    Leg.Lower = BoneOf(Pose, T.Lower);
    Leg.Foot = BoneOf(Pose, T.Foot);
    if (Leg.Upper.GetInt() == INDEX_NONE || Leg.Lower.GetInt() == INDEX_NONE || Leg.Foot.GetInt() == INDEX_NONE) continue;
    if (Pose.GetParentBoneIndex(Leg.Upper) != Carrier || Pose.GetParentBoneIndex(Leg.Lower) != Leg.Upper || Pose.GetParentBoneIndex(Leg.Foot) != Leg.Lower) continue;
    Leg.UpperSpace = Pose[Leg.Upper] * CarrierSpace;
    Leg.LowerSpace = Pose[Leg.Lower] * Leg.UpperSpace;
    Leg.FootSpace = Pose[Leg.Foot] * Leg.LowerSpace;
    FVector2D Plant;
    if (T.bStance) {
      Plant = T.Stance;
    } else {
      // The swing as the clip has it, as long as the stride of this frame, along the way the body travels.
      const FVector2D At = Flat(WalkFeet[I]) - T.Centre;
      Plant = T.Centre + FVector2D(At.X, 0.0) + Frame.Axis * (At.Y * Frame.Stride) + T.Offset;
    }
    const FVector Now = Leg.FootSpace.GetLocation();
    const FVector2D Blend = FMath::Lerp(Flat(Now), Plant, static_cast<double>(FMath::Max(Weight, T.Hold)));
    Leg.Target = FVector(Blend.X, Blend.Y, Now.Z + T.Lift * Weight);
    Legs.Add(Leg);
  }
  if (!Legs.Num()) return;

  // A stride longer than the leg lets the body down, as far as a leg may bend for it.
  double Drop = 0.0;
  for (const FLeg& Leg : Legs) {
    const FVector Hip = Leg.UpperSpace.GetLocation();
    const double Length = FVector::Dist(Hip, Leg.LowerSpace.GetLocation()) + FVector::Dist(Leg.LowerSpace.GetLocation(), Leg.FootSpace.GetLocation());
    const double Most = kStraight * Length;
    const double Away = FVector2D::Distance(Flat(Hip), Flat(Leg.Target));
    const double Need = Away >= Most ? kDrop * Length : (Hip.Z - Leg.Target.Z) - FMath::Sqrt(Most * Most - Away * Away);
    Drop = FMath::Max(Drop, FMath::Min(Need, kDrop * Length));
  }
  if (Drop > 0.0) {
    const FVector Down(0.0, 0.0, -Drop);
    CarrierSpace.AddToTranslation(Down);
    Pose[Carrier] = CarrierSpace.GetRelativeTransform(AboveSpace);
    Pose[Carrier].NormalizeRotation();
    for (FLeg& Leg : Legs) {
      Leg.UpperSpace.AddToTranslation(Down);
      Leg.LowerSpace.AddToTranslation(Down);
      Leg.FootSpace.AddToTranslation(Down);
    }
  }

  // Each leg: upper and lower bone turned so that the foot joint is at its place; the knee keeps the side it bends to.
  for (FLeg& Leg : Legs) {
    const FVector Hip = Leg.UpperSpace.GetLocation(), Knee = Leg.LowerSpace.GetLocation(), Foot = Leg.FootSpace.GetLocation();
    const double UpperLength = FVector::Dist(Hip, Knee), LowerLength = FVector::Dist(Knee, Foot);
    const FVector To = Leg.Target - Hip;
    if (UpperLength < 0.01 || LowerLength < 0.01 || To.IsNearlyZero()) continue;
    const FVector Along = To.GetSafeNormal();
    const double Reach = FMath::Clamp(To.Size(), FMath::Abs(UpperLength - LowerLength) + 0.01, (UpperLength + LowerLength) * (kStraight + 0.01));
    const FVector End = Hip + Along * Reach;
    const FVector Line = (Foot - Hip).GetSafeNormal();
    FVector Bend = (Knee - Hip) - Line * FVector::DotProduct(Knee - Hip, Line);
    if (Bend.SizeSquared() < FMath::Square(0.01 * UpperLength)) Bend = FVector(0.0, 1.0, 0.2);
    FVector Pole = Bend - Along * FVector::DotProduct(Bend, Along);
    if (!Pole.Normalize()) continue;
    const double Foot1 = (UpperLength * UpperLength - LowerLength * LowerLength + Reach * Reach) / (2.0 * Reach);
    const double Rise = FMath::Sqrt(FMath::Max(0.0, UpperLength * UpperLength - Foot1 * Foot1));
    const FVector NewKnee = Hip + Along * Foot1 + Pole * Rise;
    const FQuat TurnUpper = FQuat::FindBetweenNormals((Knee - Hip).GetSafeNormal(), (NewKnee - Hip).GetSafeNormal());
    const FQuat TurnLower = FQuat::FindBetweenNormals(TurnUpper.RotateVector(Foot - Knee).GetSafeNormal(), (End - NewKnee).GetSafeNormal());
    Leg.UpperSpace.SetRotation((TurnUpper * Leg.UpperSpace.GetRotation()).GetNormalized());
    Leg.LowerSpace.SetRotation((TurnLower * TurnUpper * Leg.LowerSpace.GetRotation()).GetNormalized());
    Leg.LowerSpace.SetLocation(NewKnee);
    Leg.FootSpace.SetLocation(End);
    Pose[Leg.Upper] = Leg.UpperSpace.GetRelativeTransform(CarrierSpace);
    Pose[Leg.Lower] = Leg.LowerSpace.GetRelativeTransform(Leg.UpperSpace);
    Pose[Leg.Foot] = Leg.FootSpace.GetRelativeTransform(Leg.LowerSpace);
    Pose[Leg.Upper].NormalizeRotation();
    Pose[Leg.Lower].NormalizeRotation();
    Pose[Leg.Foot].NormalizeRotation();
  }
}

void CyberlaneFootProbe(const USkeletalMeshComponent& Mesh, const FCyberlaneFootFrame& Frame, FName Model, const FCyberlanePace& Pace) {
  if (!Frame.Walk) return;
  const FVector Body = Mesh.GetComponentLocation();
  for (const FCyberlaneFootTarget& Target : Frame.Feet) {
    const FVector At = Mesh.GetSocketLocation(Target.Foot);
    UE_LOG(LogCyberlaneFeet, Display, TEXT("CYBERLANE loco %s %u %s t=%.4f stance=%d foot=%.2f,%.2f,%.2f body=%.2f,%.2f rate=%.3f stride=%.3f spot=%.2f,%.2f"), *Model.ToString(), Mesh.GetUniqueID(),
           *Target.Foot.ToString(), Mesh.GetWorld()->GetTimeSeconds(), Target.bPinned ? 1 : 0, At.X, At.Y, At.Z, Body.X, Body.Y, Pace.Rate, Pace.Stride, Target.World.X, Target.World.Y);
  }
}
