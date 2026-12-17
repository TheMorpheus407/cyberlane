// Automation tests of the game's spine without a world: the key table from a frame's settings, the stand-in
// client's frames from a small replay, the flow of screens, the input's intents (run: Build/remote.sh test).
#include "Flow/ScreenFlow.h"
#include "Input/Bindings.h"
#include "Input/MatchInput.h"
#include "Misc/AutomationTest.h"
#include "Replay/CyberlaneFlowClient.h"
#include "Replay/CyberlaneStreamClient.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace cl::view;

namespace {
const EAutomationTestFlags kFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

/** Three windows of a 1v1: the own Operative (seat 1, id 12) walks east, an enemy Drone (id 30) is hit and dies. */
TArray<FString> SmallReplay() {
  return {
    TEXT(R"({"replay":1,"match":"test","map":"district","mode":"1v1","seat":1,"team":"B","teamSize":1,"seats":2,"tickRate":30,"windowTicks":3,"figures":["lux","hush"]})"),
    TEXT(R"({"t":0,"self":12,"u":[[12,"operative","operative","B",1,100,50,0.5,600,600,0,-1,"","",""],[30,"drone","melee","A",-1,104,50,0.6,300,300,0,-1,"","","bottom"]],"s":[[5,"A.bottom.outer","outer","A","bottom",88,123.8,1.5,9,"up",1,2500,2500,-1]],"e":[],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})"),
    TEXT(R"({"t":3,"self":12,"u":[[12,"operative","operative","B",1,101,50,0.5,600,600,0,30,"","",""],[30,"drone","melee","A",-1,104,50,0.6,300,300,0,-1,"","","bottom"]],"s":[[5,"A.bottom.outer","outer","A","bottom",88,123.8,1.5,9,"up",1,2500,2500,-1]],"e":[["attack",5,12,30,0,0,"",0],["damage",5,30,12,0,0,"",120]],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})"),
    TEXT(R"({"t":6,"self":12,"u":[[12,"operative","operative","B",1,102,50,0.5,600,600,0,-1,"","",""]],"s":[[5,"A.bottom.outer","outer","A","bottom",88,123.8,1.5,9,"destroyed",1,0,2500,-1]],"e":[["death",6,30,-1,0,0,"",0]],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})"),
    TEXT(R"({"t":60,"self":12,"u":[[12,"operative","operative","B",1,102,50,0.5,600,600,0,-1,"","",""]],"s":[[5,"A.bottom.outer","outer","A","bottom",88,123.8,1.5,9,"destroyed",1,0,2500,-1]],"e":[],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})"),
  };
}

Settings SettingsOf(const Frame& F) { return F.settings; }
}  // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneBindingsTest, "Cyberlane.Game.Bindings", kFlags)
bool FCyberlaneBindingsTest::RunTest(const FString&) {
  FCyberlaneFlowClient Client(nullptr);
  FCyberlaneBindings Table;
  Table.Read(Client.advance(0.0).settings);
  // The defaults of keybindings.ts arrive through the frame's settings.
  TestEqual(TEXT("37 keys: 13 actions and 24 Program slots"), Table.Num(), 37);
  TestEqual(TEXT("Q is the first Program"), Table.ActionFor(EKeys::Q, false), FName("program1"));
  TestEqual(TEXT("Shift+Q is the thirteenth"), Table.ActionFor(EKeys::Q, true), FName("program13"));
  TestEqual(TEXT("1 is the seventh"), Table.ActionFor(EKeys::One, false), FName("program7"));
  TestEqual(TEXT("slot of program7"), FCyberlaneBindings::ProgramSlot(FName("program7")), 6);
  TestEqual(TEXT("A arms the attack-move"), Table.ActionFor(EKeys::A, false), FName("attackMove"));
  TestTrue(TEXT("Shift+A is nothing"), Table.ActionFor(EKeys::A, true).IsNone());
  TestEqual(TEXT("held actions match with Shift"), Table.ActionFor(EKeys::SpaceBar, true), FName("cameraCenter"));
  TestEqual(TEXT("arrows pan"), Table.ActionFor(EKeys::Left, false), FName("panLeft"));
  TestEqual(TEXT("pan speed"), Table.Value(TEXT("panSpeed"), 0.f), 36.f);
  TestTrue(TEXT("edge pan on"), Table.Toggle(TEXT("edgePan"), false));
  TestFalse(TEXT("camera free at the start"), Table.Toggle(TEXT("cameraLocked"), true));
  // A rebind swaps: stop goes to Q, the first Program takes S.
  KeyBind Bind;
  Bind.action = "stop";
  Bind.key = "KeyQ";
  Client.send(Bind);
  Table.Read(Client.advance(0.0).settings);
  TestEqual(TEXT("Q stops"), Table.ActionFor(EKeys::Q, false), FName("stop"));
  TestEqual(TEXT("S is the first Program now"), Table.ActionFor(EKeys::S, false), FName("program1"));
  TestEqual(TEXT("its Shift twin stays"), Table.ActionFor(EKeys::Q, true), FName("program13"));
  SettingSet Lock;
  Lock.id = "cameraLocked";
  Lock.on = true;
  Client.send(Lock);
  Table.Read(Client.advance(0.0).settings);
  TestTrue(TEXT("camera locked by SettingSet"), Table.Toggle(TEXT("cameraLocked"), false));
  TestTrue(TEXT("a key code the engine does not know is invalid"), !FCyberlaneBindings::KeyOfCode("IntlBackslashX").IsValid());
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneStreamClientTest, "Cyberlane.Game.StreamClient", kFlags)
bool FCyberlaneStreamClientTest::RunTest(const FString&) {
  FString Error;
  std::unique_ptr<FCyberlaneStreamClient> Client = FCyberlaneStreamClient::Parse(SmallReplay(), Error);
  if (!TestTrue(TEXT("the replay parses"), Client != nullptr)) return false;
  TestEqual(TEXT("two seconds of match"), Client->Duration(), 2.0);
  // Half a window in: the own Operative stands between its two recorded places and faces where it walks.
  const Frame& A = Client->advance(0.05);
  const Entity* Own = A.find(12);
  if (!TestNotNull(TEXT("the own Operative is listed"), Own)) return false;
  TestEqual(TEXT("interpolated x"), Own->pos.x, 100.5f, 0.01f);
  TestEqual(TEXT("figure of seat 1"), FString(UTF8_TO_TCHAR(std::string(Own->subtype).c_str())), FString(TEXT("hush")));
  TestEqual(TEXT("relation"), static_cast<int32>(Own->relation), static_cast<int32>(Relation::Self));
  TestEqual(TEXT("drawn speed is the walk's (1 m per window of 0.1 s)"), Own->speed, 10.f, 0.5f);
  TestEqual(TEXT("faces east"), Own->facing.x, 1.f, 0.01f);
  TestEqual(TEXT("an enemy Drone"), static_cast<int32>(A.find(30)->relation), static_cast<int32>(Relation::Enemy));
  TestEqual(TEXT("structures listed"), static_cast<int32>(A.structures.size()), 1);
  // The attack beat of tick 5 is an action before its release, with the release on the beat's time.
  TestEqual(TEXT("attacking"), static_cast<int32>(Own->action.kind), static_cast<int32>(ActionKind::Attack));
  TestEqual(TEXT("release at tick 5"), Own->action.releaseAt, 5.0 / 30.0, 1e-6);
  TestEqual(TEXT("target"), Own->action.target, 30);
  TestEqual(TEXT("reach edge to edge, as they stood in the beat's window"), Own->action.reach, 3.f - 0.5f - 0.6f, 0.01f);
  // The hit arrives as a beat when the clock reaches it, once.
  int32 Hits = 0;
  for (int32 Step = 0; Step < 4; ++Step) {
    const Frame& F = Client->advance(0.04);
    for (const Event& E : F.events) if (const Damage* Hit = std::get_if<Damage>(&E.beat)) { ++Hits; TestEqual(TEXT("hit's target"), Hit->target, 30); TestTrue(TEXT("120 of 300 is heavy"), Hit->heavy); }
  }
  TestEqual(TEXT("one hit"), Hits, 1);
  // After its death the Drone stays listed, dead, while its clip plays; then it is gone. The Node fell.
  const Frame& B = Client->advance(0.2);
  const Entity* Fallen = B.find(30);
  if (TestNotNull(TEXT("the dead Drone is listed"), Fallen)) {
    TestEqual(TEXT("dead"), static_cast<int32>(Fallen->action.kind), static_cast<int32>(ActionKind::Dead));
    TestEqual(TEXT("fell at tick 6"), Fallen->action.startedAt, 0.2, 1e-6);
    TestEqual(TEXT("where it stood"), Fallen->pos.x, 104.f, 0.01f);
  }
  TestEqual(TEXT("the Node is destroyed"), static_cast<int32>(B.structures[0].status), static_cast<int32>(StructureStatus::Destroyed));
  const double At = Client->Now();
  // A seek to the same time gives the same places.
  const float X = B.find(12)->pos.x;
  Client->Seek(At);
  TestEqual(TEXT("a seek gives the same place"), Client->frame().find(12)->pos.x, X, 0.001f);
  TestNotNull(TEXT("and the same fallen body"), Client->frame().find(30));
  Client->advance(1.59);
  TestNull(TEXT("the body is gone after its time"), Client->frame().find(30));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneFlowTest, "Cyberlane.Game.Flow", kFlags)
bool FCyberlaneFlowTest::RunTest(const FString&) {
  FString Error;
  FCyberlaneFlowClient Client(FCyberlaneStreamClient::Parse(SmallReplay(), Error));
  TestEqual(TEXT("starts at Boot"), static_cast<int32>(Client.frame().screen), static_cast<int32>(Screen::Boot));
  TestEqual(TEXT("then the menu"), static_cast<int32>(Client.advance(0.5).screen), static_cast<int32>(Screen::Home));
  Client.send(QuickPlay{});
  const Frame& Loading = Client.advance(0.1);
  TestEqual(TEXT("a match against bots loads"), static_cast<int32>(Loading.screen), static_cast<int32>(Screen::Loading));
  TestEqual(TEXT("both seats on the loading screen"), static_cast<int32>(Loading.loading.seats.size()), 2);
  TestEqual(TEXT("nothing of the match is drawn yet"), static_cast<int32>(Loading.entities.size()), 0);
  TestEqual(TEXT("the map is known"), FString(UTF8_TO_TCHAR(std::string(Loading.map.id).c_str())), FString(TEXT("district")));
  // It waits for the drawing side, however long.
  TestEqual(TEXT("still loading"), static_cast<int32>(Client.advance(5.0).loading.phase), static_cast<int32>(LoadingPhase::Loading));
  LoadingProgress Ready;
  Ready.built = 1.f; Ready.warm = 1.f; Ready.settled = true; Ready.ready = true;
  Client.send(Ready);
  const Frame& Count = Client.advance(0.1);
  TestEqual(TEXT("everybody in: the countdown"), static_cast<int32>(Count.loading.phase), static_cast<int32>(LoadingPhase::Countdown));
  TestEqual(TEXT("three seconds"), Count.loading.countdownEndsAt - Count.now, FCyberlaneFlowClient::CountdownSeconds, 1e-6);
  TestEqual(TEXT("not yet"), static_cast<int32>(Client.advance(2.8).screen), static_cast<int32>(Screen::Loading));
  const Frame& Go = Client.advance(0.3);
  TestEqual(TEXT("the common start"), static_cast<int32>(Go.screen), static_cast<int32>(Screen::Match));
  TestEqual(TEXT("the match starts at its beginning"), Client.advance(0.05).now, 0.05, 1e-6);
  Client.send(LeaveMatch{});
  TestEqual(TEXT("leaving shows the result"), static_cast<int32>(Client.advance(0.1).screen), static_cast<int32>(Screen::Result));
  TestTrue(TEXT("result shown"), Client.frame().result.shown);
  Client.send(LeaveMatch{});
  TestEqual(TEXT("and back to the menu"), static_cast<int32>(Client.advance(0.1).screen), static_cast<int32>(Screen::Home));
  // The loading's bar: nothing is 0, everything is 1, and it is full only when every part is done.
  FCyberlaneScreenFlow::FParts LoadParts;
  TestEqual(TEXT("nothing loaded"), FCyberlaneScreenFlow::Share(LoadParts), 0.f);
  LoadParts.Sounds = LoadParts.Built = LoadParts.Models = LoadParts.Pictures = 1.f;
  TestEqual(TEXT("the world, the models, the pictures and the sounds are 40 %"), FCyberlaneScreenFlow::Share(LoadParts), 0.4f);
  LoadParts.Pipelines = 0.5f;
  TestEqual(TEXT("half the pipelines are 15 % more"), FCyberlaneScreenFlow::Share(LoadParts), 0.55f);
  LoadParts.Pipelines = LoadParts.Textures = LoadParts.Warm = 1.f;
  TestTrue(TEXT("not full before the frame time has settled"), FCyberlaneScreenFlow::Share(LoadParts) < 1.f);
  LoadParts.Settled = 1.f;
  TestEqual(TEXT("everything"), FCyberlaneScreenFlow::Share(LoadParts), 1.f);

  // The warm-up's steadiness: 0.3 s of frames within a quarter of their mean.
  FCyberlaneScreenFlow::FSteady Steady;
  for (int32 I = 0; I < 30; ++I) Steady.Add(0.008);
  TestFalse(TEXT("0.24 s is not enough"), Steady.IsSteady());
  for (int32 I = 0; I < 10; ++I) Steady.Add(0.0085);
  TestTrue(TEXT("0.32 s is"), Steady.IsSteady());
  Steady.Add(0.05);
  TestFalse(TEXT("a hitch starts it again"), Steady.IsSteady());
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneMenuEnterTest, "Cyberlane.Game.MenuEnter", kFlags)
bool FCyberlaneMenuEnterTest::RunTest(const FString&) {
  const auto Ground = [](const FVector2D&, FVector2D&) { return false; };
  const auto Pick = [](const FVector2D&, const FVector2D&, FCyberlaneMatchInput::FCounts) { return FCyberlanePicked{}; };
  const auto EnterOn = [&](const Frame& Last) {
    FCyberlaneMatchInput Input;
    TArray<FString> Sent;
    Input.Key(EKeys::Enter, true);
    Input.Key(EKeys::Enter, false);
    Input.Flush(Last, Ground, Pick, [&](const Intent& I) {
      Sent.Add(std::holds_alternative<QuickPlay>(I) ? TEXT("QuickPlay") : std::holds_alternative<RoomStart>(I) ? TEXT("RoomStart") : TEXT("Other"));
    });
    return FString::Join(Sent, TEXT(" "));
  };
  Frame Home;
  Home.screen = Screen::Home;
  TestEqual(TEXT("at home Enter plays a quick match"), EnterOn(Home), FString(TEXT("QuickPlay")));
  Frame Host;
  Host.screen = Screen::Room;
  Host.room.canConfigure = Host.room.canStart = true;
  TestEqual(TEXT("in a room the host's Enter starts that room"), EnterOn(Host), FString(TEXT("RoomStart")));
  Frame Guest;
  Guest.screen = Screen::Room;
  TestEqual(TEXT("a guest's Enter neither starts nor leaves the room"), EnterOn(Guest), FString());
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneMatchInputTest, "Cyberlane.Game.MatchInput", kFlags)
bool FCyberlaneMatchInputTest::RunTest(const FString&) {
  FString Error;
  FCyberlaneFlowClient Client(FCyberlaneStreamClient::Parse(SmallReplay(), Error), true);
  FCyberlaneMatchInput Input;
  TArray<FString> Sent;
  const auto Ground = [](const FVector2D& Pixel, FVector2D& Out) { Out = Pixel / 10.0; return true; };  // 10 px per metre
  const auto Pick = [](const FVector2D&, const FVector2D& At, FCyberlaneMatchInput::FCounts Counts) {
    FCyberlanePicked P;
    if (FVector2D::Distance(At, FVector2D(104, 50)) < 1.0 && Counts(30)) { P.Id = 30; P.Relation = Relation::Enemy; }
    return P;
  };
  const auto Flush = [&] {
    Sent.Reset();
    Input.Flush(Client.advance(0.016), Ground, Pick, [&](const Intent& I) {
      Client.send(I);
      Sent.Add(std::holds_alternative<MoveTo>(I) ? (std::get<MoveTo>(I).held ? TEXT("MoveHeld") : TEXT("Move")) : std::holds_alternative<AttackUnit>(I) ? TEXT("Attack")
        : std::holds_alternative<AttackMoveTo>(I) ? TEXT("AttackMove") : std::holds_alternative<AttackMoveMode>(I) ? TEXT("Mode") : std::holds_alternative<ProgramDown>(I) ? TEXT("Down")
        : std::holds_alternative<ProgramUp>(I) ? TEXT("Up") : std::holds_alternative<CancelAim>(I) ? TEXT("Cancel") : std::holds_alternative<Stop>(I) ? TEXT("Stop")
        : std::holds_alternative<Pointer>(I) ? TEXT("Pointer") : std::holds_alternative<ShiftLayer>(I) ? TEXT("Shift") : std::holds_alternative<SettingSet>(I) ? TEXT("Setting")
        : std::holds_alternative<UplinkKey>(I) ? TEXT("Uplink") : std::holds_alternative<ShopToggle>(I) ? TEXT("Shop") : std::holds_alternative<LeaveMatch>(I) ? TEXT("Leave") : TEXT("Other"));
    });
    return FString::Join(Sent, TEXT(" "));
  };
  Flush();
  Input.Pointer(FVector2D(1000, 600), FVector2D(3440, 1440), true);
  TestEqual(TEXT("the pointer is told once"), Flush(), FString(TEXT("Pointer")));
  TestEqual(TEXT("and not again while it rests"), Flush(), FString());
  Input.Key(EKeys::RightMouseButton, true);
  TestEqual(TEXT("right click on the ground moves"), Flush(), FString(TEXT("Move")));
  Input.Pointer(FVector2D(1010, 600), FVector2D(3440, 1440), true);
  TestEqual(TEXT("held and dragged: a held move, then the pointer"), Flush(), FString(TEXT("MoveHeld Pointer")));
  Input.Key(EKeys::RightMouseButton, false);
  Input.Pointer(FVector2D(1040, 500), FVector2D(3440, 1440), true);
  Flush();
  TestEqual(TEXT("hovering the enemy Drone"), Input.Hovered.Id, 30);
  Input.Key(EKeys::RightMouseButton, true);
  Input.Key(EKeys::RightMouseButton, false);
  TestEqual(TEXT("right click on an enemy attacks"), Flush(), FString(TEXT("Attack")));
  Input.Key(EKeys::Q, true);
  TestEqual(TEXT("a Program key aims"), Flush(), FString(TEXT("Down")));
  TestEqual(TEXT("slot"), Input.AimingSlot, 0);
  Input.Key(EKeys::LeftMouseButton, true);
  TestEqual(TEXT("a left click casts"), Flush(), FString(TEXT("Up")));
  Input.Key(EKeys::Q, false);
  TestEqual(TEXT("the key's release after the click sends nothing"), Flush(), FString());
  Input.Key(EKeys::E, true);
  Input.Key(EKeys::RightMouseButton, true);
  Input.Key(EKeys::RightMouseButton, false);
  TestEqual(TEXT("a right click while aiming cancels and orders nothing"), Flush(), FString(TEXT("Down Cancel")));
  Input.Key(EKeys::A, true);
  Input.Key(EKeys::LeftMouseButton, true);
  TestEqual(TEXT("A, then a left click: attack-move"), Flush(), FString(TEXT("Mode AttackMove")));
  Input.Key(EKeys::LeftShift, true);
  Input.Key(EKeys::W, true);
  Input.Key(EKeys::W, false);
  Input.Key(EKeys::LeftShift, false);
  TestEqual(TEXT("the second layer"), Flush(), FString(TEXT("Shift Down Up Shift")));
  Input.Key(EKeys::S, true);
  Input.Key(EKeys::B, true);
  Input.Key(EKeys::Y, true);
  TestEqual(TEXT("stop, Uplink, camera lock"), Flush(), FString(TEXT("Stop Uplink Setting")));
  // Escape: the menu opens when nothing else is to close; in it only the menu's keys count.
  Input.Key(EKeys::A, true);
  Input.Key(EKeys::Escape, true);
  TestEqual(TEXT("Escape first drops the attack-move"), Flush(), FString(TEXT("Mode Mode")));
  TestFalse(TEXT("no menu yet"), Input.bMenuOpen);
  Input.Key(EKeys::Escape, true);
  Flush();
  TestTrue(TEXT("then the menu"), Input.bMenuOpen);
  Input.Key(EKeys::S, true);
  TestEqual(TEXT("suspended: no orders"), Flush(), FString());
  TestTrue(TEXT("the camera is told"), Input.bSuspended);
  Input.Key(EKeys::L, true);
  TestEqual(TEXT("L leaves the match"), Flush(), FString(TEXT("Leave")));
  // Edge and keys pan.
  FCyberlaneFlowClient Second(FCyberlaneStreamClient::Parse(SmallReplay(), Error), true);
  FCyberlaneMatchInput Free;
  const auto None = [](const Intent&) {};
  Free.Pointer(FVector2D(3438, 5), FVector2D(3440, 1440), true);
  Free.Flush(Second.advance(0.016), Ground, Pick, None);
  TestEqual(TEXT("the right and top edge pan east and north"), Free.Pan, FVector2D(1, -1));
  Free.Pointer(FVector2D(1000, 600), FVector2D(3440, 1440), true);
  Free.Key(EKeys::Left, true);
  Free.Key(EKeys::SpaceBar, true);
  Free.Flush(Second.advance(0.016), Ground, Pick, None);
  TestEqual(TEXT("the left key pans west"), Free.Pan, FVector2D(-1, 0));
  TestTrue(TEXT("centre held"), Free.bCentreHeld);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneClickAttackTest, "Cyberlane.Game.ClickAttack", kFlags)
bool FCyberlaneClickAttackTest::RunTest(const FString&) {
  // The own Operative (team B) beside a camp's Vending Mimic (40, neutral), an own Drone (31) standing in front of an
  // enemy Drone (30), and an own Drone alone (32).
  const FString Units = TEXT(R"("u":[[12,"operative","operative","B",1,100,50,0.5,600,600,0,-1,"","",""],[30,"drone","melee","A",-1,112.3,50,0.6,300,300,0,-1,"","","top"],)"
                             R"([31,"drone","melee","B",-1,112,50,0.6,300,300,0,-1,"","","top"],[32,"drone","melee","B",-1,100,56,0.6,300,300,0,-1,"","","top"],)"
                             R"([40,"neutral","vendor","N",-1,108,50,0.6,900,900,0,-1,"","",""]],"s":[],"e":[],"p":[[0,11,1,0,0,0],[1,12,1,0,0,0]],"o":[]})");
  const TArray<FString> Replay = {
    TEXT(R"({"replay":1,"match":"test","map":"district","mode":"1v1","seat":1,"team":"B","teamSize":1,"seats":2,"tickRate":30,"windowTicks":3,"figures":["lux","hush"]})"),
    TEXT(R"({"t":0,"self":12,)") + Units,
    TEXT(R"({"t":30,"self":12,)") + Units,
  };
  FString Error;
  FCyberlaneFlowClient Client(FCyberlaneStreamClient::Parse(Replay, Error), true);
  struct FBody { EntityId Id; FVector2D At; Relation Is; };
  const TArray<FBody> Bodies = {{30, {112.3, 50}, Relation::Enemy}, {31, {112, 50}, Relation::Ally}, {32, {100, 56}, Relation::Ally}, {40, {108, 50}, Relation::Neutral}};
  const auto Ground = [](const FVector2D& Pixel, FVector2D& Out) { Out = Pixel / 10.0; return true; };  // 10 px per metre
  // The picker of the drawn bodies, reduced to the nearest body within a metre among those the input lets count.
  const auto Pick = [&Bodies](const FVector2D&, const FVector2D& At, FCyberlaneMatchInput::FCounts Counts) {
    FCyberlanePicked P;
    double Best = 1.0;
    for (const FBody& B : Bodies)
      if (FVector2D::Distance(At, B.At) < Best && Counts(B.Id)) { Best = FVector2D::Distance(At, B.At); P.Id = B.Id; P.Relation = B.Is; }
    return P;
  };
  FCyberlaneMatchInput Input;
  const auto Flush = [&] {
    TArray<FString> Sent;
    Input.Flush(Client.advance(0.016), Ground, Pick, [&](const Intent& I) {
      if (const AttackUnit* Attack = std::get_if<AttackUnit>(&I)) Sent.Add(FString::Printf(TEXT("Attack %d"), Attack->target));
      else if (const AttackMoveTo* Move = std::get_if<AttackMoveTo>(&I)) Sent.Add(FString::Printf(TEXT("AttackMove %d"), Move->target));
      else if (std::holds_alternative<MoveTo>(I)) Sent.Add(TEXT("Move"));
      else if (std::holds_alternative<AttackMoveMode>(I)) Sent.Add(TEXT("Mode"));
    });
    return FString::Join(Sent, TEXT(" "));
  };
  const auto RightClick = [&] {
    Input.Key(EKeys::RightMouseButton, true);
    Input.Key(EKeys::RightMouseButton, false);
    return Flush();
  };
  Flush();
  Input.Pointer(FVector2D(1080, 500), FVector2D(3440, 1440), true);
  Flush();
  TestEqual(TEXT("the Vending Mimic is picked"), Input.Hovered.Id, 40);
  TestEqual(TEXT("a right click on a camp's monster attacks it (it was a move)"), RightClick(), FString(TEXT("Attack 40")));
  Input.Pointer(FVector2D(1120, 500), FVector2D(3440, 1440), true);
  TestEqual(TEXT("an own Drone in front does not take the click on the enemy behind it"), RightClick(), FString(TEXT("Attack 30")));
  Input.Pointer(FVector2D(1000, 560), FVector2D(3440, 1440), true);
  TestEqual(TEXT("a right click on an own Drone walks there"), RightClick(), FString(TEXT("Move")));
  Input.Key(EKeys::A, true);
  Input.Key(EKeys::A, false);
  TestEqual(TEXT("A arms the attack-move"), Flush(), FString(TEXT("Mode")));
  Input.Key(EKeys::LeftMouseButton, true);
  TestEqual(TEXT("then a left click on the own Drone denies it"), Flush(), FString(TEXT("AttackMove 32")));
  Input.Key(EKeys::A, true);
  Input.Key(EKeys::A, false);
  Flush();
  Input.Pointer(FVector2D(1080, 500), FVector2D(3440, 1440), true);
  TestEqual(TEXT("a right click after A attacks and ends the attack-move"), RightClick(), FString(TEXT("Attack 40")));
  TestFalse(TEXT("no attack-move armed after it"), Input.bAttackMoveArmed);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCastModesTest, "Cyberlane.Game.CastModes", kFlags)
bool FCyberlaneCastModesTest::RunTest(const FString&) {
  const auto Ground = [](const FVector2D& Pixel, FVector2D& Out) { Out = Pixel / 10.0; return true; };
  const auto Pick = [](const FVector2D&, const FVector2D&, FCyberlaneMatchInput::FCounts) { return FCyberlanePicked{}; };
  auto MakeFrame = [](bool bQuickCast, bool bWithPrograms) {
    Frame F;
    F.screen = Screen::Match;
    F.self.alive = true;
    static std::vector<Setting> Settings;
    Settings.clear();
    Setting QC;
    QC.id = "quickCast";
    QC.kind = SettingKind::Toggle;
    QC.on = bQuickCast;
    Settings.push_back(QC);
    F.settings.settings = Settings;
    static std::vector<ProgramSlot> Slots;
    Slots.clear();
    if (bWithPrograms) {
      for (int32 i = 0; i < 24; ++i) {
        ProgramSlot S;
        S.slot = i;
        if (i == 0) S.id = "needle";
        else if (i == 1) S.id = "";  // empty slot
        else if (i == 2) S.id = "sweep";
        else if (i == 13) S.id = "ripple";
        Slots.push_back(S);
      }
      F.self.programs = Slots;
    }
    return F;
  };
  auto Describe = [](const Intent& I) -> FString {
    if (const ProgramDown* D = std::get_if<ProgramDown>(&I)) return FString::Printf(TEXT("Down(%d)"), D->slot);
    if (const ProgramUp* U = std::get_if<ProgramUp>(&I)) return FString::Printf(TEXT("Up(%d)"), U->slot);
    if (std::holds_alternative<CancelAim>(I)) return TEXT("Cancel");
    if (std::holds_alternative<MoveTo>(I)) return TEXT("Move");
    if (std::holds_alternative<Pointer>(I)) return TEXT("Pointer");
    if (std::holds_alternative<ShiftLayer>(I)) return TEXT("Shift");
    return TEXT("Other");
  };
  auto RunFlush = [&](FCyberlaneMatchInput& Input, const Frame& F) {
    TArray<FString> Sent;
    Input.Flush(F, Ground, Pick, [&](const Intent& I) { Sent.Add(Describe(I)); });
    return FString::Join(Sent, TEXT(" "));
  };

  // 1. Quick cast ON: key down aims, key up casts; Shift released before layer-2 key still casts layer-2 slot!
  {
    FCyberlaneMatchInput Input;
    Frame F = MakeFrame(true, true);
    Input.Pointer(FVector2D(1000, 500), FVector2D(3840, 2560), true);
    RunFlush(Input, F);
    Input.Key(EKeys::Q, true);
    TestEqual(TEXT("quick cast key down"), RunFlush(Input, F), FString(TEXT("Down(0)")));
    TestEqual(TEXT("aiming slot 0"), Input.AimingSlot, 0);
    Input.Key(EKeys::Q, false);
    TestEqual(TEXT("quick cast key up casts"), RunFlush(Input, F), FString(TEXT("Up(0)")));
    TestEqual(TEXT("aim cleared"), Input.AimingSlot, -1);

    // Shift + W (slot 13), then release Shift BEFORE releasing W!
    Input.Key(EKeys::LeftShift, true);
    Input.Key(EKeys::W, true);
    Input.Key(EKeys::LeftShift, false);
    Input.Key(EKeys::W, false);
    TestEqual(TEXT("shift released before key still casts slot 13"), RunFlush(Input, F), FString(TEXT("Shift Down(13) Shift Up(13)")));
    TestEqual(TEXT("aim cleared after layer-2 cast"), Input.AimingSlot, -1);

    // Pressing an empty slot sends Down (for toast) without sticking AimingSlot, so right-click still moves!
    Input.Key(EKeys::W, true);
    TestEqual(TEXT("empty slot sends Down"), RunFlush(Input, F), FString(TEXT("Down(1)")));
    TestEqual(TEXT("empty slot does not arm AimingSlot"), Input.AimingSlot, -1);
    Input.Key(EKeys::W, false);
    Input.Key(EKeys::RightMouseButton, true);
    Input.Key(EKeys::RightMouseButton, false);
    TestEqual(TEXT("right click after empty slot still moves"), RunFlush(Input, F), FString(TEXT("Move")));
  }

  // 2. Normal cast (quickCast OFF): key press+release keeps targeting active until left click confirms or right click / Esc cancels.
  {
    FCyberlaneMatchInput Input;
    Frame F = MakeFrame(false, true);
    Input.Pointer(FVector2D(1000, 500), FVector2D(3840, 2560), true);
    RunFlush(Input, F);
    Input.Key(EKeys::Q, true);
    Input.Key(EKeys::Q, false);
    TestEqual(TEXT("normal cast tap sends Down only"), RunFlush(Input, F), FString(TEXT("Down(0)")));
    TestEqual(TEXT("normal cast stays aiming after key release"), Input.AimingSlot, 0);
    Input.Pointer(FVector2D(1200, 520), FVector2D(3840, 2560), true);
    TestEqual(TEXT("pointer updates while aiming"), RunFlush(Input, F), FString(TEXT("Pointer")));
    TestEqual(TEXT("still aiming after pointer move"), Input.AimingSlot, 0);
    Input.Key(EKeys::LeftMouseButton, true);
    TestEqual(TEXT("left click confirms cast"), RunFlush(Input, F), FString(TEXT("Up(0)")));
    TestEqual(TEXT("aim cleared after left click"), Input.AimingSlot, -1);

    // Switch slot in normal cast: Q -> E -> left click casts slot 2.
    Input.Key(EKeys::Q, true);
    Input.Key(EKeys::Q, false);
    RunFlush(Input, F);
    Input.Key(EKeys::E, true);
    Input.Key(EKeys::E, false);
    TestEqual(TEXT("pressing another slot switches target"), RunFlush(Input, F), FString(TEXT("Down(2)")));
    Input.Key(EKeys::LeftMouseButton, true);
    TestEqual(TEXT("left click casts switched slot"), RunFlush(Input, F), FString(TEXT("Up(2)")));

    // Right click cancels without moving.
    Input.Key(EKeys::Q, true);
    Input.Key(EKeys::Q, false);
    RunFlush(Input, F);
    Input.Key(EKeys::RightMouseButton, true);
    Input.Key(EKeys::RightMouseButton, false);
    TestEqual(TEXT("right click cancels normal cast without moving"), RunFlush(Input, F), FString(TEXT("Cancel")));
    TestEqual(TEXT("aim cleared"), Input.AimingSlot, -1);

    // Escape cancels without opening menu.
    Input.Key(EKeys::Q, true);
    Input.Key(EKeys::Q, false);
    RunFlush(Input, F);
    Input.Key(EKeys::Escape, true);
    TestEqual(TEXT("Escape cancels normal cast"), RunFlush(Input, F), FString(TEXT("Cancel")));
    TestFalse(TEXT("menu stays closed"), Input.bMenuOpen);
  }
  return true;
}

#endif
