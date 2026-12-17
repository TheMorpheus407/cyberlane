// SUDO's tail against its upper-chest sphere and the floor (Anim/SpringChains.h, Anim/SudoSprings.h; Figures.md 4.8)
// (run: Build/remote.sh test Cyberlane.Figures.Springs).
#include "Anim/SudoSprings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSpringChainsTest, "Cyberlane.Figures.Springs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneSpringChainsTest::RunTest(const FString&) {
  const TArray<FCyberlaneSpringSet> Sets = CyberlaneSudoSprings();
  const FCyberlaneSpringSet& TailSet = Sets[0];
  const FCyberlaneSpringCollider* UpperChest = TailSet.Colliders.FindByPredicate([](const FCyberlaneSpringCollider& C) { return C.Bone == FName("upperChest"); });
  if (!TestNotNull(TEXT("the tail collides with the upper chest"), UpperChest)) return false;

  // Two chains with the tail's numbers, in component centimetres, every bone unturned: one whose joint a1 lies in the
  // upper-chest sphere, one whose joint b1 lies below the street. The pose is what the anim instance hands over:
  // chain joints in order, then the collider's bone.
  FCyberlaneSpringChain Chest = TailSet.Chains[0];
  Chest.Bones = {FName("a0"), FName("a1")};
  FCyberlaneSpringChain Floor = TailSet.Chains[0];
  Floor.Bones = {FName("b0"), FName("b1")};
  const FVector ChestBone(0, -0.8, 127);
  const FVector Centre = ChestBone + UpperChest->Offset;
  TArray<FVector> At = {FVector(25, -10, 130), FVector(8, 0, 131), FVector(0, -30, 12), FVector(0, -42, -8), ChestBone};
  TestTrue(TEXT("a1 starts inside the sphere"), FVector::Dist(At[1], Centre) < UpperChest->Radius);
  TestTrue(TEXT("b1 starts below the street"), At[3].Z < 0.0);

  TArray<FTransform> Pose;
  for (const FVector& Position : At) Pose.Add(FTransform(Position));
  FCyberlaneSpringChains Springs;
  Springs.Setup({Chest, Floor}, {*UpperChest});
  TMap<FName, FQuat> Turns;
  Springs.Step(Pose, 1.f / 60.f, Turns);

  // The turns as the anim instance puts them on: the joint's rotation x turn moves its child.
  const auto Child = [&](int32 Head, FName Bone) {
    const FQuat* Turn = Turns.Find(Bone);
    return At[Head] + (Turn ? Turn->RotateVector(At[Head + 1] - At[Head]) : At[Head + 1] - At[Head]);
  };
  const FVector A1 = Child(0, FName("a0"));
  const FVector B1 = Child(2, FName("b0"));
  TestTrue(FString::Printf(TEXT("a1 leaves the sphere (%.2f cm from its centre, radius %.2f)"), FVector::Dist(A1, Centre), UpperChest->Radius),
           FVector::Dist(A1, Centre) >= UpperChest->Radius);
  TestTrue(FString::Printf(TEXT("b1 stands on the street (z %.2f cm)"), B1.Z), B1.Z >= 0.0);
  TestEqual(TEXT("the segments keep their length"), FVector::Dist(A1, At[0]), FVector::Dist(At[1], At[0]), 1e-3);
  return true;
}

#endif
