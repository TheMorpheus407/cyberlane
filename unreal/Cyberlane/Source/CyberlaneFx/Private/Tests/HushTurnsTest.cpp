// HUSH's flames lean back and his grille lies flat, as his sheet turns them (docs/unreal/modules/fx/hush.md: `rx`
// -0.38 for every flame, -pi/2 for the grille; the browser's rotation.x). The three beats that once wrote the sheet's
// pitch into the roll (the area's grille, the self cast's monolith flames, the flame over a target of his ultimate)
// are played in a world of their own, and the pools' instances are read back as the engine draws them (run:
// Build/remote.sh test Cyberlane.Fx).
#include "Components/InstancedStaticMeshComponent.h"
#include "CyberlaneFxSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include <string>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

namespace HushTurnsTest {
/** The pools drawn with that material (Fx.md 5.3: /Game/Fx/M_<Kit><Pool>). */
TArray<UInstancedStaticMeshComponent*> Pools(UWorld& World, const TCHAR* Material) {
  TArray<UInstancedStaticMeshComponent*> Out;
  for (TActorIterator<AActor> It(&World); It; ++It) {
    TArray<UInstancedStaticMeshComponent*> Components;
    It->GetComponents(Components);
    for (UInstancedStaticMeshComponent* Component : Components) {
      const UMaterialInterface* Look = Component->GetMaterial(0);
      if (Look && Look->GetName() == Material) Out.Add(Component);
    }
  }
  return Out;
}

/** The world transforms of a pool's live instances (one not in use has no size). */
TArray<FTransform> Live(UWorld& World, const TCHAR* Material) {
  TArray<FTransform> Out;
  for (UInstancedStaticMeshComponent* Component : Pools(World, Material)) {
    for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index) {
      FTransform Instance;
      if (Component->GetInstanceTransform(Index, Instance, true) && !Instance.GetScale3D().IsNearlyZero(1e-3)) Out.Add(Instance);
    }
  }
  return Out;
}

/** A sheet's flame turned by `rx` -0.38: its top leans away from the camera (towards map -y), its side stays on map x. */
const FVector FlameUp(0.0, -FMath::Sin(0.38), FMath::Cos(0.38));
}  // namespace HushTurnsTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneHushTurnsTest, "Cyberlane.Fx.Kits.HushTurns",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneHushTurnsTest::RunTest(const FString&) {
  using namespace cl::view;
  using namespace HushTurnsTest;

  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
  Context.SetCurrentWorld(World);
  UCyberlaneFxSubsystem* Fx = World->GetSubsystem<UCyberlaneFxSubsystem>();
  if (!TestNotNull(TEXT("the world has the effects subsystem"), Fx)) return false;

  // One HUSH, the viewer's own, at (60, 30): the frame builds his pools.
  const std::string Hush("hush");
  std::vector<Player> Players{{0, Team::A, Relation::Self, Hush, Hush, false, 1}};
  std::vector<Entity> Entities(1);
  Entity& Body = Entities[0];
  Body.id = 1;
  Body.kind = EntityKind::Operative;
  Body.subtype = Hush;
  Body.team = Team::A;
  Body.relation = Relation::Self;
  Body.pos = Vec2{60.f, 30.f};
  Body.facing = Vec2{0.f, 1.f};
  Body.radius = 0.5f;
  Body.presence = 1.f;
  Body.maxIntegrity = 600.f;
  Frame F;
  F.screen = Screen::Match;
  F.self.entity = 1;
  F.self.alive = true;
  const auto Step = [&](double Now) {
    F.now = Now;
    F.delta = 1.0 / 60.0;
    F.tick = static_cast<Tick>(Now * kTicksPerSecond);
    F.players = Players;
    F.entities = Entities;
    Fx->ApplyFrame(F);
  };
  Step(10.0);
  const bool bPanels = TestTrue(TEXT("hush:panels is built (M_HushPanels)"), Pools(*World, TEXT("M_HushPanels")).Num() == 1);
  const bool bFlames = TestTrue(TEXT("hush:flames is built (M_HushFlames)"), Pools(*World, TEXT("M_HushFlames")).Num() == 1);

  FCyberlaneFxBeat Beat;
  Beat.Team = FLinearColor(1.0f, 0.078f, 0.323f);
  Beat.Accent = FLinearColor(FColor::FromHex(TEXT("ede6d8")));
  Beat.Source = 1;
  Beat.Origin = FVector(6000.0, 3000.0, 0.0);
  Beat.Dir = FVector(1.0, 0.0, 0.0);

  // The circle's wind-up: the grille hangs over the aim point, laid flat, 2.7 m up (HushArea.cpp, Grille).
  if (bPanels) {
    Beat.Now = 10.0;
    Beat.At = Beat.Origin + FVector(0.0, 0.0, 100.0);
    Beat.Aim = FVector(6300.0, 3000.0, 0.0);
    Beat.Radius = 150.f;
    Beat.Windup = 0.15f;
    TestTrue(TEXT("hush.castCircleAnticipation plays"), Fx->Play(TEXT("hush.castCircleAnticipation"), Beat));
    Step(10.02);
    const TArray<FTransform> Panels = Live(*World, TEXT("M_HushPanels"));
    if (TestEqual(TEXT("one grille"), Panels.Num(), 1)) {
      const FTransform& Grille = Panels[0];
      const FVector Up = Grille.TransformVectorNoScale(FVector::UpVector);
      const FVector Side = Grille.TransformVectorNoScale(FVector::XAxisVector);
      TestTrue(*FString::Printf(TEXT("the grille lies flat, its top towards map -y (up axis %s)"), *Up.ToString()), Up.Equals(FVector(0.0, -1.0, 0.0), 1e-3));
      TestTrue(*FString::Printf(TEXT("its side along map x (%s)"), *Side.ToString()), Side.Equals(FVector::XAxisVector, 1e-3));
      const FVector Centre = Grille.GetLocation() + Up * (0.5 * Grille.GetScale3D().Z);
      TestTrue(*FString::Printf(TEXT("centred over the aim point, 2.7 m up (%s)"), *Centre.ToString()), Centre.Equals(FVector(6300.0, 3000.0, 270.0), 1.0));
    }
  }

  // The self cast: five monoliths, a flame on each, and the lights over his head (HushSelfCast.cpp, HushShapes.cpp).
  if (bFlames) {
    Beat.Now = 11.0;
    Beat.At = Beat.Origin;
    Beat.Radius = 0.f;
    Beat.Windup = 0.f;
    Step(Beat.Now);  // the beat plays inside its frame, on its clock
    TestTrue(TEXT("hush.castSelfRelease plays"), Fx->Play(TEXT("hush.castSelfRelease"), Beat));
    for (const double Now : {11.1, 11.2, 11.3}) Step(Now);
    const TArray<FTransform> Flames = Live(*World, TEXT("M_HushFlames"));
    TestTrue(*FString::Printf(TEXT("the monoliths' five flames and more burn (%d)"), Flames.Num()), Flames.Num() >= 5);
    for (const FTransform& Flame : Flames) {
      const FVector Up = Flame.TransformVectorNoScale(FVector::UpVector);
      const FVector Side = Flame.TransformVectorNoScale(FVector::XAxisVector);
      TestTrue(*FString::Printf(TEXT("a self-cast flame leans back by 0.38 (up axis %s)"), *Up.ToString()), Up.Equals(FlameUp, 1e-3));
      TestTrue(*FString::Printf(TEXT("and does not roll (side axis %s)"), *Side.ToString()), Side.Equals(FVector::XAxisVector, 1e-3));
    }

    // His ultimate hits a target: one flame over it, 0.95 m up (HushReactions.cpp, programHit). Every flame before is out.
    Beat.Now = 13.0;
    Beat.At = FVector(6600.0, 3000.0, 100.0);
    Beat.Target = 7;
    Beat.bUltimate = true;
    Beat.Shape = TEXT("nova");
    Step(Beat.Now);
    TestTrue(TEXT("hush.programHit plays"), Fx->Play(TEXT("hush.programHit"), Beat));
    Step(13.05);
    const TArray<FTransform> Over = Live(*World, TEXT("M_HushFlames"));
    if (TestEqual(TEXT("one flame over the target"), Over.Num(), 1)) {
      const FVector Up = Over[0].TransformVectorNoScale(FVector::UpVector);
      const FVector Side = Over[0].TransformVectorNoScale(FVector::XAxisVector);
      TestTrue(*FString::Printf(TEXT("the flame over the target leans back by 0.38 (up axis %s)"), *Up.ToString()), Up.Equals(FlameUp, 1e-3));
      TestTrue(*FString::Printf(TEXT("and does not roll (side axis %s)"), *Side.ToString()), Side.Equals(FVector::XAxisVector, 1e-3));
      TestTrue(*FString::Printf(TEXT("0.95 m over the hit (%s)"), *Over[0].GetLocation().ToString()), Over[0].GetLocation().Equals(FVector(6600.0, 3000.0, 195.0), 1.0));
    }
  }

  GEngine->DestroyWorldContext(World);
  World->DestroyWorld(false);
  return true;
}

#endif
