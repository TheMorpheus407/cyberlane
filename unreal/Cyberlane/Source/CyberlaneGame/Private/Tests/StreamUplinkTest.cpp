// The stand-in client's Uplinks from a small replay: the channel's progress and anticipation, the beats of a
// completed Uplink (start, depart, arrive) and of a broken one (run: Build/remote.sh test Cyberlane.Game.Uplink).
#include "Misc/AutomationTest.h"
#include "Replay/CyberlaneStreamClient.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace cl::view;

namespace {
/** One window: the own Operative (id 12, seat 1) at x, channelling the Uplink with `Left` ticks left, or not (-1). */
FString Window(int32 Tick, float X, int32 Left) {
  const FString Cast = Left >= 0 ? FString::Printf(TEXT("\"uplink\",\"channel\",\"\",%d"), Left) : FString(TEXT("\"\",\"\",\"\",-1"));
  return FString::Printf(TEXT("{\"t\":%d,\"self\":12,\"u\":[[12,\"operative\",\"operative\",\"B\",1,%.1f,50,0.5,600,600,0,-1,%s]],\"s\":[],\"e\":[],\"p\":[[0,11,1,0,0,0],[1,12,1,0,0,0]],\"o\":[]}"), Tick, X, *Cast);
}

/** A channel of 30 ticks from tick 3 on; `bBroken`: it ends at tick 18 where the body stands, else the body is 60 m away at tick 33. */
TArray<FString> UplinkReplay(bool bBroken) {
  TArray<FString> Lines{TEXT(R"({"replay":1,"match":"test","map":"district","mode":"1v1","seat":1,"team":"B","teamSize":1,"seats":2,"tickRate":30,"windowTicks":3,"figures":["lux","oma"]})")};
  Lines.Add(Window(0, 100.f, -1));
  for (int32 Tick = 3; Tick <= 30; Tick += 3) {
    const bool bChannels = !bBroken || Tick < 18;
    Lines.Add(Window(Tick, 100.f, bChannels ? 33 - Tick - 3 : -1));
  }
  Lines.Add(Window(33, bBroken ? 100.f : 160.f, -1));
  Lines.Add(Window(90, bBroken ? 100.f : 160.f, -1));
  return Lines;
}

/** Plays to the end in steps of 1/60 s and writes down the Uplink beats as letters (S, B, D, A). */
FString Beats(FCyberlaneStreamClient& Client, float& OutLargestProgress, float& OutLargestAnticipation, bool& bMonotonic) {
  FString Out;
  float LastProgress = 0.f;
  OutLargestProgress = OutLargestAnticipation = 0.f;
  bMonotonic = true;
  for (int32 I = 0; I < 120; ++I) {
    const Frame& F = Client.advance(1.0 / 60.0);
    for (const Event& E : F.events)
      if (const Uplink* Link = std::get_if<Uplink>(&E.beat))
        Out += Link->step == UplinkStep::Start ? TEXT("S") : Link->step == UplinkStep::Break ? TEXT("B") : Link->step == UplinkStep::Depart ? TEXT("D") : TEXT("A");
    const Entity* Own = F.find(12);
    if (!Own || Own->action.kind != ActionKind::Uplink) { LastProgress = 0.f; continue; }
    bMonotonic &= Own->action.progress >= LastProgress;
    LastProgress = Own->action.progress;
    OutLargestProgress = FMath::Max(OutLargestProgress, Own->action.progress);
    OutLargestAnticipation = FMath::Max(OutLargestAnticipation, Own->action.anticipation);
  }
  return Out;
}
}  // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneStreamUplinkTest, "Cyberlane.Game.Uplink", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneStreamUplinkTest::RunTest(const FString&) {
  FString Error;
  float Progress = 0.f, Anticipation = 0.f;
  bool bMonotonic = false;
  {
    std::unique_ptr<FCyberlaneStreamClient> Client = FCyberlaneStreamClient::Parse(UplinkReplay(false), Error);
    if (!TestTrue(TEXT("the replay parses"), Client != nullptr)) return false;
    // In the channel's middle: an Uplink with its times and a serial of its own.
    const Frame& Mid = Client->advance(0.5);
    const Entity* Own = Mid.find(12);
    if (TestNotNull(TEXT("the own Operative is listed"), Own)) {
      TestEqual(TEXT("it channels the Uplink"), static_cast<int32>(Own->action.kind), static_cast<int32>(ActionKind::Uplink));
      TestTrue(TEXT("the channel has a serial"), Own->action.serial > 0);
      TestEqual(TEXT("it ends with the window after its last tick, where the jump is seen"), Own->action.endsAt, 1.1, 1e-6);
      TestEqual(TEXT("0.6 s of 1 s left"), Own->action.progress, 0.4f, 0.01f);
      TestEqual(TEXT("no anticipation yet"), Own->action.anticipation, 0.f);
    }
    Client->Seek(0.0);
    TestEqual(TEXT("a completed Uplink starts, departs and arrives"), Beats(*Client, Progress, Anticipation, bMonotonic), FString(TEXT("SDA")));
    TestTrue(TEXT("the progress never goes back"), bMonotonic);
    TestTrue(TEXT("the progress reaches its end"), Progress > 0.95f);
    TestTrue(TEXT("the anticipation reaches its end (a frame of 1/60 s before the jump is 92 % of a 0.22 s window)"), Anticipation > 0.9f);
    const Entity* After = Client->frame().find(12);
    TestTrue(TEXT("and the action is over"), After && After->action.kind != ActionKind::Uplink);
  }
  {
    std::unique_ptr<FCyberlaneStreamClient> Client = FCyberlaneStreamClient::Parse(UplinkReplay(true), Error);
    if (!TestTrue(TEXT("the broken replay parses"), Client != nullptr)) return false;
    TestEqual(TEXT("a broken Uplink starts and breaks"), Beats(*Client, Progress, Anticipation, bMonotonic), FString(TEXT("SB")));
    TestTrue(TEXT("it never came to the anticipation"), Anticipation < 0.01f);
  }
  // The anticipation's window: min(0.45 s, 22 % of the channel).
  TestEqual(TEXT("window of 4 s"), FCyberlaneStreamUplinks::AnticipationWindow(4.0), 0.45, 1e-9);
  TestEqual(TEXT("window of 1 s"), FCyberlaneStreamUplinks::AnticipationWindow(1.0), 0.22, 1e-9);
  return true;
}

#endif
