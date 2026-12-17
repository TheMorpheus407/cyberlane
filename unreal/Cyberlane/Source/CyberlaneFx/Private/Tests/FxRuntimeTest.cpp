// The effect runtime against the numbers of docs/unreal/modules/Fx.md, section 5, and fx/shared.md, "Scheduler.cpp",
// "Budget.cpp": what a file keeps in the runtime and when it is dropped, the scheduler's order and lateness, the
// budget's knee, floor and easing, the tags of two kits, the sheet's angles (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneFxRuntime.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CyberlaneFxRuntimeTest {
/** Counts its own objects, to see a part made once and destroyed with its owner. */
struct FCounted {
  static inline int32 Alive = 0;
  int32 Value = 0;
  FCounted() { ++Alive; }
  ~FCounted() { --Alive; }
};
struct FOfTheMatch {
  int32 Value = 0;
};
}  // namespace CyberlaneFxRuntimeTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneFxRuntimeTest, "Cyberlane.Fx.Runtime",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneFxRuntimeTest::RunTest(const FString&) {
  using namespace CyberlaneFxRuntimeTest;
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
  Context.SetCurrentWorld(World);
  {
    FCyberlaneFxRuntime Fx(World);

    // A part is made on the first call, is the same object afterwards, and a match's part goes with the match.
    TestNull(TEXT("no part before the first call"), Fx.FindPart<FCounted>());
    Fx.Part<FCounted>().Value = 7;
    TestEqual(TEXT("the same part again"), Fx.Part<FCounted>().Value, 7);
    TestEqual(TEXT("one object"), FCounted::Alive, 1);
    Fx.MatchPart<FOfTheMatch>().Value = 3;
    Fx.EndMatch();
    TestNull(TEXT("a match's part is dropped with the match"), Fx.FindPart<FOfTheMatch>());
    TestEqual(TEXT("a runtime's part stays"), Fx.Part<FCounted>().Value, 7);

    // The scheduler: nothing early, nothing dropped for being late, same-frame calls in reverse order of storing,
    // a call scheduled by a call waits for the next frame.
    FString Order;
    Fx.SetClock(10.0);
    Fx.Schedule(10.5, [&Order](FCyberlaneFxRuntime&) { Order += TEXT("a"); });
    Fx.Schedule(10.2, [&Order](FCyberlaneFxRuntime& Later) {
      Order += TEXT("b");
      Later.Schedule(0.0, [&Order](FCyberlaneFxRuntime&) { Order += TEXT("c"); });
    });
    Fx.RunScheduled();
    TestEqual(TEXT("nothing runs before its time"), Order, FString());
    Fx.SetClock(11.0);
    Fx.RunScheduled();
    TestEqual(TEXT("due calls in reverse order of storing"), Order, FString(TEXT("ba")));
    Fx.RunScheduled();
    TestEqual(TEXT("a call from a call runs on the next frame, however late"), Order, FString(TEXT("bac")));

    // A scheduled call runs under the kit that scheduled it, so its tags are that kit's.
    static const FName Halo(TEXT("halo")), Oma(TEXT("oma"));
    int32 TagWhenRun = 0, HaloTag = 0;
    {
      FCyberlaneFxRuntime::FKitScope Scope(Fx, Halo);
      HaloTag = Fx.KitTag(5);
      Fx.Schedule(0.0, [&TagWhenRun](FCyberlaneFxRuntime& Later) { TagWhenRun = Later.KitTag(5); });
    }
    {
      FCyberlaneFxRuntime::FKitScope Scope(Fx, Oma);
      TestNotEqual(TEXT("two kits' equal tags differ"), Fx.KitTag(5), HaloTag);
      TestEqual(TEXT("no tag stays no tag"), Fx.KitTag(0), 0);
      Fx.RunScheduled();
    }
    TestEqual(TEXT("the scheduling kit's tag"), TagWhenRun, HaloTag);
    TestTrue(TEXT("no kit outside a scope"), Fx.PlayingKit().IsNone());

    // The budget: 1 up to a load of 0.7 (18.2 meshes), then 1 - (load - 0.7) x 0.65 down to 0.45, eased at 8 per second.
    TestEqual(TEXT("the budget starts at 1"), Fx.Budget(), 1.f);
    Fx.StepBudget(18, 0, 1.f);
    TestEqual(TEXT("below the knee"), Fx.Budget(), 1.f);
    Fx.StepBudget(26, 0, 1.f);
    TestEqual(TEXT("a load of 1"), Fx.Budget(), 1.f - 0.3f * 0.65f, 1e-5f);
    Fx.StepBudget(200, 0, 1.f);
    TestEqual(TEXT("the floor"), Fx.Budget(), 0.45f, 1e-5f);
    Fx.StepBudget(0, 320, 1.f);
    TestEqual(TEXT("sparks load it too"), Fx.Budget(), 1.f - 0.3f * 0.65f, 1e-5f);
    Fx.StepBudget(0, 0, 0.0625f);
    TestEqual(TEXT("half the way in a sixteenth of a second"), Fx.Budget(), 0.805f + (1.f - 0.805f) * 0.5f, 1e-5f);
    TestEqual(TEXT("a count is scaled"), Fx.ScaledCount(10), 9);
    TestEqual(TEXT("and never below two"), Fx.ScaledCount(1), 2);

    // The sheet's angles: the yaw changes its sense, pitch and roll are carried as they are.
    const FRotator Turn = CyberlaneFxRot(UE_DOUBLE_HALF_PI, 0.5, -0.25);
    TestEqual(TEXT("yaw"), Turn.Yaw, -90.0, 1e-9);
    TestEqual(TEXT("pitch"), Turn.Pitch, FMath::RadiansToDegrees(0.5), 1e-9);
    TestEqual(TEXT("roll"), Turn.Roll, FMath::RadiansToDegrees(-0.25), 1e-9);
  }
  TestEqual(TEXT("a part is destroyed with its runtime"), FCounted::Alive, 0);
  GEngine->DestroyWorldContext(World);
  World->DestroyWorld(false);
  return true;
}

#endif
