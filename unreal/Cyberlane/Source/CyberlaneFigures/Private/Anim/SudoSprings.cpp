// SUDO's spring chains and colliders, from Figures.md 4.8 and 4.9 and operatives_table.json.
#include "SudoSprings.h"

#include "Components/SkeletalMeshComponent.h"

namespace SudoSprings {
namespace {
constexpr float CentimetresPerMetre = 100.f;

// A set bound to the mesh: SpringChains consumes the chain joints in order, then one transform per distinct
// collider bone.
struct FBoundSet {
  FCyberlaneSpringChains Solver;
  TArray<int32> PoseIndices;
  TArray<FTransform> Packed;
  TMap<FName, FQuat> SetTurns;

  FBoundSet(const FCyberlaneSpringSet& Set, const USkeletalMeshComponent& Mesh) {
    TArray<FName> Order;
    for (const FCyberlaneSpringChain& Chain : Set.Chains) Order.Append(Chain.Bones);
    for (const FCyberlaneSpringCollider& Collider : Set.Colliders) Order.AddUnique(Collider.Bone);
    PoseIndices.Reserve(Order.Num());
    for (FName Name : Order) PoseIndices.Add(Mesh.GetBoneIndex(Name));
    Packed.SetNum(Order.Num());
    Solver.Setup(Set.Chains, Set.Colliders);
  }

  void Advance(const TArray<FTransform>& Pose, float DeltaSeconds, TMap<FName, FQuat>& Turns) {
    for (int32 Slot = 0; Slot < PoseIndices.Num(); ++Slot) {
      const int32 Index = PoseIndices[Slot];
      if (!Pose.IsValidIndex(Index)) {
        Solver.Reset();
        return;
      }
      Packed[Slot] = Pose[Index];
    }
    Solver.Step(Packed, DeltaSeconds, SetTurns);
    Turns.Append(SetTurns);
  }
};
}  // namespace
}  // namespace SudoSprings

TArray<FCyberlaneSpringSet> CyberlaneSudoSprings() {
  using namespace SudoSprings;
  TArray<FCyberlaneSpringSet> Sets;
  Sets.SetNum(4);
  FCyberlaneSpringSet& Tail = Sets[0];
  FCyberlaneSpringSet& Hair = Sets[1];
  FCyberlaneSpringSet& Lanyard = Sets[2];
  FCyberlaneSpringSet& Skirt = Sets[3];
  struct FChainSpec {
    int32 Bones;
    float Stiffness, Drag, Gravity, RadiusMetres, Swing;
    bool bFollow = false;
    float MaxBend = 0.f;
  };
  constexpr FChainSpec TailSpec{17, 0.36f, 0.36f, 0.10f, 0.03f, 0.72f, true, 1.15f};
  constexpr FChainSpec HairSpec{4, 0.20f, 0.30f, 0.30f, 0.03f, 0.55f};
  constexpr FChainSpec BangSpec{2, 0.55f, 0.45f, 0.06f, 0.02f, 0.16f};
  constexpr FChainSpec LockSpec{2, 0.42f, 0.40f, 0.12f, 0.02f, 0.24f};
  constexpr FChainSpec EarSpec{2, 0.70f, 0.50f, 0.f, 0.02f, 0.10f};
  constexpr FChainSpec HoodSpec{2, 0.35f, 0.40f, 0.15f, 0.04f, 0.25f};
  constexpr FChainSpec LanyardSpec{2, 0.20f, 0.25f, 0.45f, 0.02f, 0.70f};
  constexpr FChainSpec SkirtSpec{2, 0.40f, 0.45f, 0.12f, 0.035f, 1.3f};
  auto AddChain = [](FCyberlaneSpringSet& Set, const FString& Stem, const FChainSpec& Spec, bool bNumbered = true) {
    FCyberlaneSpringChain Chain{{}, Spec.Stiffness, Spec.Drag, Spec.Gravity, Spec.RadiusMetres * CentimetresPerMetre, Spec.Swing, Spec.bFollow, Spec.MaxBend};
    for (int32 Joint = 1; Joint < Spec.Bones; ++Joint) {
      const FString Name = bNumbered ? Stem + FString::Printf(TEXT("_%d"), Joint) : Stem;
      Chain.Bones.Emplace(*Name);
    }
    Chain.Bones.Emplace(*(Stem + TEXT("_end")));
    Set.Chains.Add(MoveTemp(Chain));
  };
  AddChain(Tail, TEXT("spring_tail"), TailSpec);
  for (const FString& Side : {FString(TEXT("l")), FString(TEXT("r"))}) {
    AddChain(Hair, TEXT("spring_hair_") + Side, HairSpec);
    AddChain(Hair, TEXT("spring_bang_") + Side, BangSpec);
    AddChain(Hair, TEXT("spring_lock_") + Side, LockSpec);
    AddChain(Hair, TEXT("spring_ear_") + Side, EarSpec);
  }
  AddChain(Hair, TEXT("spring_bang_c"), BangSpec);
  AddChain(Hair, TEXT("spring_hood"), HoodSpec);
  AddChain(Lanyard, TEXT("lanyard"), LanyardSpec, false);
  for (const TCHAR* Side : {TEXT("f"), TEXT("fl"), TEXT("l"), TEXT("bl"), TEXT("b"), TEXT("br"), TEXT("r"), TEXT("fr")}) {
    AddChain(Skirt, FString(TEXT("skirt_")) + Side, SkirtSpec, false);
  }

  // The table's offsets are in the bone's axes of the delivered file (x, up, front); the bones rest unturned, and
  // Unreal's are (x, front, up).
  auto AddCollider = [](FCyberlaneSpringSet& Set, FName Bone, FVector OffsetMetres, float RadiusMetres) {
    Set.Colliders.Add({Bone, OffsetMetres * CentimetresPerMetre, RadiusMetres * CentimetresPerMetre});
  };
  constexpr float HipRadius = 0.13f, SpineRadius = 0.11f, ChestRadius = 0.125f, UpperChestRadius = 0.135f;
  constexpr float HeadRadius = 0.195f, HeadBack = -0.026f, HeadLift = 0.135f;
  constexpr float HipDrop = -0.02f;
  const FVector UpperChestOffset(0, 0.03, 0.02);
  const FVector ChestOffset(0, 0.02, 0.02);
  AddCollider(Tail, TEXT("hips"), FVector(0, 0, HipDrop), HipRadius);
  AddCollider(Tail, TEXT("spine"), FVector::ZeroVector, SpineRadius);
  AddCollider(Tail, TEXT("upperChest"), UpperChestOffset, UpperChestRadius);
  AddCollider(Tail, TEXT("head"), FVector(0, HeadBack, HeadLift), HeadRadius);
  AddCollider(Lanyard, TEXT("chest"), ChestOffset, ChestRadius);
  constexpr float ThighNear = -0.14f, ThighFar = -0.30f, NearRadius = 0.086f, FarRadius = 0.072f;
  constexpr float ArmSide = 0.04f, UpperDrop = -0.10f, LowerDrop = -0.09f, UpperRadius = 0.06f, LowerRadius = 0.05f;
  for (const FString& Side : {FString(TEXT("left")), FString(TEXT("right"))}) {
    const FName Thigh(*(Side + TEXT("UpperLeg")));
    AddCollider(Skirt, Thigh, FVector(0, 0, ThighNear), NearRadius);
    AddCollider(Skirt, Thigh, FVector(0, 0, ThighFar), FarRadius);
    const float X = Side == TEXT("left") ? ArmSide : -ArmSide;
    AddCollider(Tail, FName(*(Side + TEXT("UpperArm"))), FVector(X, 0, UpperDrop), UpperRadius);
    AddCollider(Tail, FName(*(Side + TEXT("LowerArm"))), FVector(X, 0, LowerDrop), LowerRadius);
  }
  Tail.Colliders.Append(Lanyard.Colliders);
  Tail.Colliders.Append(Skirt.Colliders);
  return Sets;
}

FCyberlanePostMix CyberlaneSpringsOf(FName Figure, const USkeletalMeshComponent& Lead) {
  using namespace SudoSprings;
  static const FName Sudo(TEXT("sudo"));
  if (Figure != Sudo) return {};
  TSharedRef<TArray<FBoundSet>> Bound = MakeShared<TArray<FBoundSet>>();
  for (const FCyberlaneSpringSet& Set : CyberlaneSudoSprings()) Bound->Emplace(Set, Lead);
  return [Bound](const TArray<FTransform>& Pose, float DeltaSeconds, TMap<FName, FQuat>& OutTurns) {
    OutTurns.Reset();
    for (FBoundSet& Set : *Bound) Set.Advance(Pose, DeltaSeconds, OutTurns);
  };
}
