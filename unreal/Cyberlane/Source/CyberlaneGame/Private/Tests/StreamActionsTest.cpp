// Cyberlane.Game.StreamActions: the stand-in hands every action of a recorded match to the body in its turn. A cast
// followed closely by an attack is shown (the attack, taken ahead of the clock, waits for its start), the attack
// follows on its release at the latest, and chains are counted for ranged and melee apart.
#include "Misc/AutomationTest.h"
#include "Replay/CyberlaneStreamClient.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace cl::view;

namespace {
const EAutomationTestFlags kFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

FString Window(int32 Tick, const TCHAR* Events) {
  // The own Operative (id 12) stands 4 m from one enemy Drone (id 30, ranged reach) and 1 m from another (id 31).
  return FString::Printf(TEXT(R"({"t":%d,"self":12,"u":[[12,"operative","operative","B",1,100,50,0.5,600,600,0,-1,"","",""],[30,"drone","melee","A",-1,105,50,0.5,300,300,0,-1,"","","bottom"],[31,"drone","melee","A",-1,101.5,50,0.5,300,300,0,-1,"","","bottom"]],"s":[],"e":[%s],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})"), Tick, Events);
}
}  // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneStreamActionsTest, "Cyberlane.Game.StreamActions", kFlags)
bool FCyberlaneStreamActionsTest::RunTest(const FString&) {
  TArray<FString> Lines;
  Lines.Add(TEXT(R"({"replay":1,"match":"test","map":"district","mode":"1v1","seat":1,"team":"B","teamSize":1,"seats":2,"tickRate":30,"windowTicks":3,"figures":["lux","oma"]})"));
  for (int32 Tick = 0; Tick <= 240; Tick += 3) {
    const TCHAR* Events = TEXT("");
    if (Tick == 30) Events = TEXT(R"(["attack",30,12,30,0,0,"",0])");                 // 1.0 s ranged
    if (Tick == 60) Events = TEXT(R"(["cast",60,12,-1,0,0,"pulse",0,"none"])");       // 2.0 s an instant cast
    if (Tick == 72) Events = TEXT(R"(["attack",71,12,30,0,0,"",0])");                 // 2.367 s ranged, 0.37 s after the cast
    if (Tick == 102) Events = TEXT(R"(["attack",101,12,31,0,0,"",0])");               // 3.367 s melee
    if (Tick == 132) Events = TEXT(R"(["attack",131,12,30,0,0,"",0])");               // 4.367 s ranged again
    if (Tick == 150) Events = TEXT(R"(["cast",150,12,-1,104,50,"needle",9,"point"])");  // 5.0 s a cast with a wind-up of 0.3 s
    Lines.Add(Window(Tick, Events));
  }
  FString Error;
  std::unique_ptr<FCyberlaneStreamClient> Client = FCyberlaneStreamClient::Parse(Lines, Error);
  if (!TestTrue(TEXT("the replay parses"), Client != nullptr)) return false;

  struct FSeen { ActionKind Kind; uint32 Serial; double From, Release; int Combo; float Reach; AimShape Shape; };
  TArray<FSeen> Seen;
  const double Step = 1.0 / 60.0;
  for (double T = 0; T < 7.0; T += Step) {
    const Frame& F = Client->advance(Step);
    const Entity* Own = F.find(12);
    if (!Own) continue;
    const Action& A = Own->action;
    if (A.kind != ActionKind::Attack && A.kind != ActionKind::Cast) continue;
    if (!Seen.Num() || Seen.Last().Serial != A.serial) Seen.Add(FSeen{A.kind, A.serial, F.now, A.releaseAt, A.combo, A.reach, A.shape});
  }
  if (!TestEqual(TEXT("six actions shown"), Seen.Num(), 6)) return false;
  TestEqual(TEXT("first: the attack"), static_cast<int32>(Seen[0].Kind), static_cast<int32>(ActionKind::Attack));
  TestTrue(TEXT("its wind-up is seen before its release"), Seen[0].From < 1.0 - 0.2 && Seen[0].From > 1.0 - 0.3);
  TestEqual(TEXT("second: the cast, not lost to the attack after it"), static_cast<int32>(Seen[1].Kind), static_cast<int32>(ActionKind::Cast));
  TestTrue(TEXT("the cast shows from its beat"), FMath::Abs(Seen[1].From - 2.0) < 2 * Step);
  TestEqual(TEXT("third: the attack after the cast"), static_cast<int32>(Seen[2].Kind), static_cast<int32>(ActionKind::Attack));
  TestEqual(TEXT("its release"), Seen[2].Release, 71.0 / 30.0, 1e-6);
  TestTrue(TEXT("it leaves the cast 0.14 s past its marker and is there before its own release"), Seen[2].From >= 2.14 - 1e-6 && Seen[2].From <= 71.0 / 30.0 - 0.2);
  TestEqual(TEXT("the ranged chain goes on: second of it"), Seen[2].Combo, 1);
  TestEqual(TEXT("fourth: melee, the first of its own chain"), Seen[3].Combo, 0);
  TestTrue(TEXT("melee reach"), Seen[3].Reach <= 1.2f);
  TestEqual(TEXT("fifth: ranged, the chain broke after 1.85 s"), Seen[4].Combo, 0);
  TestEqual(TEXT("sixth: the cast with a wind-up"), static_cast<int32>(Seen[5].Kind), static_cast<int32>(ActionKind::Cast));
  TestEqual(TEXT("its release is 9 ticks after its beat"), Seen[5].Release, 5.3, 1e-6);
  TestEqual(TEXT("a point is a circle"), static_cast<int32>(Seen[5].Shape), static_cast<int32>(AimShape::Circle));
  return true;
}

#endif
