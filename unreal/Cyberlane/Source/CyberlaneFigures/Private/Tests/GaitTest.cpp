// Automation tests of walking (run: Build/remote.sh test Cyberlane.Figures): the pace fits the body's speed, and a
// standing foot keeps its spot of the street while the body moves, speeds up, slows and turns.
#include "Anim/FootPlant.h"
#include "Anim/Gait.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace {
/** A biped whose feet stand alternately for half the clip each and cover 0.4 m: planted at 1 m/s. */
FCyberlaneGait TwoLegs() {
  FCyberlaneGait Gait;
  Gait.Clip = TEXT("run");
  Gait.Length = 0.8f;
  Gait.Planted = 1.f;
  Gait.Reach = 2.f;
  for (int32 Side = 0; Side < 2; ++Side) {
    FCyberlaneLeg Leg;
    Leg.Upper = TEXT("upper");
    Leg.Lower = TEXT("lower");
    Leg.Foot = TEXT("foot");
    Leg.Carrier = TEXT("hips");
    Leg.Length = 0.8f;
    FCyberlaneStance Stance;
    Stance.From = Side * 0.4f;
    Stance.To = Stance.From + 0.4f;
    Stance.Down = FVector2D(Side ? -0.1 : 0.1, 0.2);
    Stance.Up = FVector2D(Side ? -0.1 : 0.1, -0.2);
    Leg.Stances.Add(Stance);
    Gait.Legs.Add(Leg);
  }
  return Gait;
}
}  // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneGaitPaceTest, "Cyberlane.Figures.Gait.Pace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneGaitPaceTest::RunTest(const FString&) {
  const FCyberlaneGait Gait = TwoLegs();
  // Rate x stride x planted speed x scale, over the share of the stance that stands, is the body's speed.
  for (const float Scale : {1.f, 1.3f, 2.5f}) {
    for (float Speed = 0.4f; Speed < 11.f; Speed += 0.37f) {
      const FCyberlanePace Pace = CyberlanePace(&Gait, 4.2f, Speed, Scale, true);
      const float Carried = Pace.Rate * Pace.Stride * Gait.Planted * Scale / Pace.Plant;
      if (Pace.Plant > 0.3f) TestTrue(FString::Printf(TEXT("speed %.2f at scale %.1f is carried (%.3f)"), Speed, Scale, Carried), FMath::IsNearlyEqual(Carried, Speed, 0.01f));
      TestTrue(TEXT("stride within reach"), Pace.Stride <= Gait.Reach + 1e-4f);
      TestTrue(TEXT("rate within bounds"), Pace.Rate >= 0.45f && Pace.Rate <= 3.f);
    }
  }
  // At the delivered speed the clip plays as delivered; faster, the stride grows before the pace does.
  const FCyberlanePace Own = CyberlanePace(&Gait, 4.2f, 1.f, 1.f, true);
  TestTrue(TEXT("delivered speed, delivered walk"), FMath::IsNearlyEqual(Own.Rate, 1.f, 1e-3f) && FMath::IsNearlyEqual(Own.Stride, 1.f, 1e-3f) && Own.Plant == 1.f);
  const FCyberlanePace Fast = CyberlanePace(&Gait, 4.2f, 3.f, 1.f, true);
  TestTrue(TEXT("faster: longer strides first"), Fast.Stride > Fast.Rate && Fast.Plant == 1.f);
  TestTrue(TEXT("beyond pace and stride it flies"), CyberlanePace(&Gait, 4.2f, 9.f, 1.f, true).Plant < 1.f);
  // A model without measured legs keeps the browser client's rule.
  TestEqual(TEXT("no gait, Operative"), CyberlanePace(nullptr, 4.f, 5.f, 1.f, true).Rate, 1.25f);
  TestEqual(TEXT("no gait, unit, bounded"), CyberlanePace(nullptr, 1.5f, 6.f, 1.f, false).Rate, 2.6f);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneFootPlantTest, "Cyberlane.Figures.Gait.FootPlant", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneFootPlantTest::RunTest(const FString&) {
  const FCyberlaneGait Gait = TwoLegs();
  // The walk clip is only told apart by its address here; nothing reads it.
  UAnimSequence* Walk = reinterpret_cast<UAnimSequence*>(this);
  FCyberlaneFootPlant Plant;
  const auto NoPose = [](FName, FVector2D&) { return false; };
  FCyberlaneFootFrame Frame;
  const float Dt = 1.f / 60.f;
  float Time = 0.f, Yaw = 0.f;
  FVector At(1000.0, 2000.0, 0.0);
  double Worst = 0.0, WorstAt = 0.0, Off = 0.0;
  int32 Stood = 0, Astray = 0;
  for (int32 Step = 0; Step < 600; ++Step) {
    // Ten seconds: speeding up, a slow, a turn of the way and of the body, a sprint beyond the stride.
    const float Seconds = Step * Dt;
    const float Speed = Seconds < 1.f ? 0.5f + 2.5f * Seconds : Seconds < 3.f ? 3.f : Seconds < 4.f ? 1.2f : Seconds < 8.f ? 3.f : 9.f;
    const float Heading = Seconds < 5.f ? 0.f : FMath::Min(90.f, (Seconds - 5.f) * 180.f);  // degrees, the way it travels
    Yaw += FMath::FindDeltaAngleDegrees(Yaw, Heading) * FMath::Min(1.f, Dt * 14.f);
    // The model's front is +y: a body turned by Yaw faces (-sin, cos); it travels along its heading the same way.
    const FVector2D Travel(-FMath::Sin(FMath::DegreesToRadians(Heading)), FMath::Cos(FMath::DegreesToRadians(Heading)));
    At += FVector(Travel.X, Travel.Y, 0.0) * (Speed * 100.0 * Dt);
    const FTransform ToWorld(FRotator(0.f, Yaw, 0.f), At);
    const FCyberlanePace Pace = CyberlanePace(&Gait, 4.2f, Speed, 1.f, true);
    Time = FMath::Fmod(Time + Dt * Pace.Rate, Gait.Length);
    TArray<FCyberlaneClipTrack> Tracks;
    Tracks.Add(FCyberlaneClipTrack{Walk, Time, 1.f});
    Plant.Update(&Gait, Walk, Tracks, ToWorld, Pace, Travel, 1.f, Dt, NoPose, Frame);
    // The feet of a frame are drawn in it, with its transform (Game.md 4): a standing foot is on its spot.
    for (const FCyberlaneFootTarget& Foot : Frame.Feet) {
      if (!Foot.bPinned) continue;
      const FVector World = ToWorld.TransformPosition(FVector(Foot.Stance.X, Foot.Stance.Y, 0.0));
      const double Away = FVector2D::Distance(FVector2D(World.X, World.Y), Foot.World);
      if (Away > Worst) WorstAt = Seconds;
      Worst = FMath::Max(Worst, Away);
      Off += Away;
      ++Stood;
      if (Away > 0.05) ++Astray;
    }
    TestEqual(TEXT("two feet"), Frame.Feet.Num(), 2);
    for (const FCyberlaneFootTarget& Foot : Frame.Feet)
      if (Foot.bStance) TestTrue(TEXT("a foot stays near the body"), Foot.Stance.Size() < 120.0);
  }
  // A standing foot is off its spot only in the frames in which
  // the body changes its speed or its way (the ramp of the first second, three jumps of speed, the turn).
  TestTrue(FString::Printf(TEXT("standing feet are on their spot (%d of %d frames off, mean %.3f cm, worst %.2f cm at %.2f s)"), Astray, Stood, Off / FMath::Max(1, Stood), Worst, WorstAt),
           Stood > 300 && Astray < Stood / 20 && Off / FMath::Max(1, Stood) < 0.05 && Worst < 6.0);
  // Without the walk clip in the blend nothing is planted.
  TArray<FCyberlaneClipTrack> None;
  Plant.Update(&Gait, Walk, None, FTransform::Identity, FCyberlanePace(), FVector2D::ZeroVector, 1.f, Dt, NoPose, Frame);
  TestTrue(TEXT("no walk clip, no feet"), Frame.Walk == nullptr && Frame.Feet.Num() == 0);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneGaitDataTest, "Cyberlane.Figures.Gait.Delivered", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneGaitDataTest::RunTest(const FString&) {
  // Every figure and every unit with legs has its measured gait (Build/measure_stride.py through figures.json).
  for (const TCHAR* Model : {TEXT("afk"), TEXT("halo"), TEXT("hush"), TEXT("lux"), TEXT("magpie"), TEXT("mvp"), TEXT("oma"), TEXT("opal"), TEXT("sudo"), TEXT("volty"),
                             TEXT("drone_melee"), TEXT("drone_ranged"), TEXT("drone_siege"), TEXT("scrap_hound"), TEXT("wrecker_mech")}) {
    const FCyberlaneGait* Gait = CyberlaneGaitOf(Model);
    if (!TestNotNull(FString::Printf(TEXT("gait of %s"), Model), Gait)) continue;
    TestTrue(FString::Printf(TEXT("%s has legs"), Model), Gait->Legs.Num() >= 2);
    TestTrue(FString::Printf(TEXT("%s plants at a speed"), Model), Gait->Planted > 0.5f && Gait->Planted < 6.f && Gait->Reach >= 0.5f);
    for (const FCyberlaneLeg& Leg : Gait->Legs)
      for (const FCyberlaneStance& Stance : Leg.Stances)
        TestTrue(FString::Printf(TEXT("%s %s stands within the clip"), Model, *Leg.Foot.ToString()), Stance.From >= 0.f && Stance.From < Gait->Length && Stance.To > Stance.From && Stance.To - Stance.From < Gait->Length);
  }
  return true;
}

#endif
