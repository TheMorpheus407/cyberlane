// Verlet chains for hair, tail and cloth, from Figures.md §4.8 and its Declarations.
// Browser references: spring.ts and springColliders.ts.
#include "SpringChains.h"

#include "Containers/ArrayView.h"

void FCyberlaneSpringChains::Setup(const TArray<FCyberlaneSpringChain>& Chains, const TArray<FCyberlaneSpringCollider>& Colliders) {
  StoredChains = Chains;
  StoredColliders = Colliders;
  Reset();
}

namespace SpringChains {
namespace {
constexpr float SubstepsPerSecond = 60.0f;
constexpr float MaxFrameSeconds = 0.1f;
constexpr double CentimetresPerMetre = 100.0;
constexpr double GravityCmPerSecondSquared = 9.81 * CentimetresPerMetre;
constexpr int32 SudoColliderCount = 13;
constexpr int32 CollisionPasses = 3;
constexpr double SegmentSamples[] = {0.35, 0.70, 1.0};

struct FSpringSphere {
  FVector Centre;
  double Radius;
};

FVector ResolveContacts(const FVector& Head, FVector Tip, const FVector& RestDirection, double Length, double Radius,
                        TConstArrayView<FSpringSphere> Spheres) {
  for (int32 Pass = 0; Pass < CollisionPasses; ++Pass) {
    for (const FSpringSphere& Sphere : Spheres) {
      const double Clearance = Sphere.Radius + Radius;
      for (const double Fraction : SegmentSamples) {
        const FVector Offset = FMath::Lerp(Head, Tip, Fraction) - Sphere.Centre;
        if (Offset.SizeSquared() < FMath::Square(Clearance)) {
          // A sphere centred on the segment needs a transverse push.
          FVector Normal = Offset;
          if (!Normal.Normalize()) {
            FVector OtherAxis;
            RestDirection.FindBestAxisVectors(Normal, OtherAxis);
          }
          const FVector Surface = Sphere.Centre + Normal * Clearance;
          Tip = Head + (Surface - Head).GetSafeNormal(UE_SMALL_NUMBER, RestDirection) * Length;
        }
      }
    }
    if (Tip.Z < Radius) {
      const double Height = FMath::Clamp(Radius - Head.Z, -Length, Length);
      const double Reach = FMath::Sqrt(FMath::Max(0.0, Length * Length - Height * Height));
      FVector Horizontal(Tip.X - Head.X, Tip.Y - Head.Y, 0.0);
      Horizontal = Horizontal.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
      Tip = Head + Horizontal * Reach + FVector::UpVector * Height;
    }
  }
  return Tip;
}
}  // namespace
}  // namespace SpringChains

void FCyberlaneSpringChains::Step(const TArray<FTransform>& BonesInComponent, float DeltaSeconds, TMap<FName, FQuat>& OutLocalTurns) {
  using namespace SpringChains;
  OutLocalTurns.Reset();

  // Match the binding in SudoSprings.cpp, which gathers the pose by this name order.
  TArray<FName> PoseOrder;
  PoseOrder.Reserve(BonesInComponent.Num());
  for (const FCyberlaneSpringChain& Chain : StoredChains) {
    PoseOrder.Append(Chain.Bones);
  }
  const int32 ChainBoneCount = PoseOrder.Num();
  if (BonesInComponent.Num() < ChainBoneCount) {
    Reset();
    return;
  }

  TArray<FSpringSphere, TInlineAllocator<SudoColliderCount>> Spheres;
  for (const FCyberlaneSpringCollider& Collider : StoredColliders) {
    const int32 Index = PoseOrder.AddUnique(Collider.Bone);
    if (!BonesInComponent.IsValidIndex(Index)) {
      Reset();
      return;
    }
    Spheres.Add(FSpringSphere{BonesInComponent[Index].TransformPosition(Collider.Offset), Collider.Radius});
  }

  if (BoneStates.Num() != ChainBoneCount) {
    BoneStates.Reset(ChainBoneCount);
    for (int32 Index = 0; Index < ChainBoneCount; ++Index) {
      const FVector Position = BonesInComponent[Index].GetLocation();
      BoneStates.Add(FBoneState{Position, Position});
    }
  }

  const float Duration = FMath::Clamp(DeltaSeconds, 0.0f, MaxFrameSeconds);
  const int32 Steps = FMath::Max(1, FMath::CeilToInt(Duration * SubstepsPerSecond));
  const double Dt = static_cast<double>(Duration) / Steps;
  const double StepFraction = Dt * SubstepsPerSecond;
  for (int32 StepIndex = 0; StepIndex < Steps; ++StepIndex) {
    int32 First = 0;
    for (const FCyberlaneSpringChain& Chain : StoredChains) {
      const int32 End = First + Chain.Bones.Num();
      FQuat ParentTurn = FQuat::Identity;
      FVector PreviousDirection = FVector::ZeroVector;
      if (First < End) {
        BoneStates[First].CurrentPosition = BonesInComponent[First].GetLocation();
      }
      for (int32 Index = First; Index + 1 < End; ++Index) {
        const FTransform& Bone = BonesInComponent[Index];
        const FVector Head = BoneStates[Index].CurrentPosition;
        const FVector Rest = ParentTurn.RotateVector(BonesInComponent[Index + 1].GetLocation() - Bone.GetLocation());
        const double Length = Rest.Size();
        FBoneState& Tail = BoneStates[Index + 1];
        if (Length <= UE_SMALL_NUMBER) {
          Tail = FBoneState{Head, Head};
          continue;
        }

        const FVector RestDirection = Rest / Length;
        if (Chain.bFollowAnimatedPath) {
          FVector Next = ResolveContacts(Head, Head + Rest, RestDirection, Length, Chain.Radius, Spheres);
          if (Chain.MaxJointBend > 0.f && Index > First) {
            const FQuat Bend = FQuat::FindBetweenNormals(PreviousDirection, (Next - Head).GetSafeNormal(UE_SMALL_NUMBER, RestDirection));
            const double Angle = Bend.GetAngle();
            if (Angle > Chain.MaxJointBend) {
              const FVector Bent = FQuat::Slerp(FQuat::Identity, Bend, Chain.MaxJointBend / Angle).RotateVector(PreviousDirection);
              Next = ResolveContacts(Head, Head + Bent * Length, RestDirection, Length, Chain.Radius, Spheres);
            }
          }
          Tail = FBoneState{Next, Next};
        } else if (Dt > 0.0) {
          const double Retention = FMath::Pow(FMath::Clamp(1.0 - Chain.Drag, 0.0, 1.0), StepFraction);
          const FVector Velocity = (Tail.CurrentPosition - Tail.PreviousPosition) * (StepFraction * Retention);
          const double Pull = FMath::Clamp(Chain.Stiffness * StepFraction, 0.0, 1.0);
          FVector Tip = FMath::Lerp(Tail.CurrentPosition + Velocity, Head + Rest, Pull);
          Tip.Z -= Chain.Gravity * GravityCmPerSecondSquared * Dt * Dt;

          FVector Direction = (Tip - Head).GetSafeNormal(UE_SMALL_NUMBER, RestDirection);
          const FQuat Swing = FQuat::FindBetweenNormals(RestDirection, Direction);
          const double Angle = Swing.GetAngle();
          if (Angle > Chain.SwingLimit && Angle > UE_SMALL_NUMBER) {
            Direction = FQuat::Slerp(FQuat::Identity, Swing, FMath::Max(0.0f, Chain.SwingLimit) / Angle).RotateVector(RestDirection);
          }
          const FVector Next = ResolveContacts(Head, Head + Direction * Length, RestDirection, Length, Chain.Radius, Spheres);
          // Keep the history displacement in units of one reference step, even when the next frame has a different duration.
          Tail.PreviousPosition = Next - (Next - Tail.CurrentPosition) / StepFraction;
          Tail.CurrentPosition = Next;
        }

        const FVector Direction = (Tail.CurrentPosition - Head).GetSafeNormal(UE_SMALL_NUMBER, RestDirection);
        PreviousDirection = Direction;
        const FQuat Turn = FQuat::FindBetweenNormals(RestDirection, Direction);
        if (StepIndex + 1 == Steps) {
          const FQuat Basis = ParentTurn * Bone.GetRotation();
          OutLocalTurns.Add(Chain.Bones[Index - First], (Basis.Inverse() * Turn * Basis).GetNormalized());
        }
        ParentTurn = (Turn * ParentTurn).GetNormalized();
      }
      First = End;
    }
  }
}

void FCyberlaneSpringChains::Reset() {
  // Discard both samples so the next pose can seed the tails at rest.
  BoneStates.Reset();
}
