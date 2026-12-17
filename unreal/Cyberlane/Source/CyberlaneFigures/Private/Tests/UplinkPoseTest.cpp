// What a body shows of its Uplink (Anim/UplinkPose.h) against Figures.md 4.2, rules 4 and 8
// (run: Build/remote.sh test Cyberlane.Figures.Uplink).
#include "Anim/UplinkPose.h"
#include "Misc/AutomationTest.h"
#include <string>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

using namespace cl::view;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneUplinkPoseTest, "Cyberlane.Figures.Uplink", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneUplinkPoseTest::RunTest(const FString&) {
  // The table's clips: uplink_depart 0.467 s, uplink_arrive 0.7 s with `land` at 0.14 s.
  FCyberlaneModelInfo Model;
  Model.Clips.Add(FName("uplink_depart"));
  Model.Clips.Add(FName("uplink_arrive")).Markers.Add(FName("land"), 0.14f);
  const auto Length = [](FName Clip) { return Clip == FName("uplink_depart") ? 0.467f : Clip == FName("uplink_arrive") ? 0.7f : 1.6f; };
  std::vector<Entity> Bodies(1);
  Entity& Body = Bodies[0];
  Body.id = 7;
  Body.kind = EntityKind::Operative;
  std::vector<Event> Events;
  Frame F;
  const auto Take = [&](FCyberlaneUplinkPoses& Poses, double Now) {
    F.now = Now;
    F.entities = Bodies;
    F.events = Events;
    Poses.TakeBeats(F);
    Events.clear();
  };
  FCyberlaneUplinkPoses Poses;
  FCyberlaneClipWish Wish;

  // The channel before its last moments is the clip director's loop.
  Body.action.kind = ActionKind::Uplink;
  Body.action.serial = 3;
  Body.action.progress = 0.5f;
  Take(Poses, 1.0);
  TestFalse(TEXT("the loop is not decided here"), Poses.Wish(Model, Body, 1.0, Length, Wish));
  Body.action.anticipation = 0.01f;
  TestFalse(TEXT("an anticipation of 0.01 is still the loop"), Poses.Wish(Model, Body, 1.0, Length, Wish));

  // The departure is held at anticipation x its length and never goes back.
  Body.action.anticipation = 0.5f;
  TestTrue(TEXT("the departure begins"), Poses.Wish(Model, Body, 1.1, Length, Wish));
  TestEqual(TEXT("its clip"), Wish.Clip, FName("uplink_depart"));
  TestTrue(TEXT("placed, not running"), Wish.bTimed);
  TestEqual(TEXT("at half its length"), Wish.Time, 0.2335f, 1e-4f);
  TestEqual(TEXT("with the action's serial"), Wish.Serial, 3u);
  Body.action.anticipation = 0.3f;
  Poses.Wish(Model, Body, 1.12, Length, Wish);
  TestEqual(TEXT("a wavering estimate does not run it backwards"), Wish.Time, 0.2335f, 1e-4f);
  Body.action.anticipation = 0.f;
  TestTrue(TEXT("nor back into the loop"), Poses.Wish(Model, Body, 1.13, Length, Wish) && Wish.Clip == FName("uplink_depart"));
  Body.action.anticipation = 1.f;
  Poses.Wish(Model, Body, 1.3, Length, Wish);
  TestTrue(TEXT("it stops just before its end"), Wish.Time < 0.467f && Wish.Time > 0.466f);

  // The arrival plays from the beat on, through the clip.
  Body.action = Action();
  Events.push_back(Event{2.0, -1, Uplink{7, UplinkStep::Arrive, Vec2{}}});
  Take(Poses, 2.0);
  TestTrue(TEXT("the arrival shows"), Poses.Wish(Model, Body, 2.0, Length, Wish) && Wish.Clip == FName("uplink_arrive"));
  TestEqual(TEXT("from its start"), Wish.Time, 0.f, 1e-6f);
  const uint32 First = Wish.Serial;
  Take(Poses, 2.3);
  TestTrue(TEXT("0.3 s later it is 0.3 s in"), Poses.Wish(Model, Body, 2.3, Length, Wish) && FMath::IsNearlyEqual(Wish.Time, 0.3f, 1e-4f));
  TestFalse(TEXT("it ends with the clip"), Poses.Wish(Model, Body, 2.71, Length, Wish));
  TestFalse(TEXT("and stays ended"), Poses.Wish(Model, Body, 2.72, Length, Wish));

  // Walking cuts it once the landing has shown (land + 0.08 s), not before.
  Events.push_back(Event{5.0, -1, Uplink{7, UplinkStep::Arrive, Vec2{}}});
  Take(Poses, 5.0);
  Body.speed = 4.f;
  TestTrue(TEXT("walking at once does not cut the landing"), Poses.Wish(Model, Body, 5.2, Length, Wish));
  TestTrue(TEXT("a second arrival is a new clip start"), Wish.Serial != First);
  TestFalse(TEXT("walking after land + 0.08 s cuts it"), Poses.Wish(Model, Body, 5.23, Length, Wish));
  Body.speed = 0.f;

  // A death ends an arrival; a broken channel leaves nothing behind.
  Events.push_back(Event{8.0, -1, Uplink{7, UplinkStep::Arrive, Vec2{}}});
  Take(Poses, 8.0);
  Body.action.kind = ActionKind::Dead;
  TestFalse(TEXT("the dead do not land"), Poses.Wish(Model, Body, 8.1, Length, Wish));
  Body.action = Action();
  TestFalse(TEXT("nor afterwards"), Poses.Wish(Model, Body, 8.2, Length, Wish));
  Body.action.kind = ActionKind::Uplink;
  Body.action.anticipation = 0.6f;
  TestTrue(TEXT("a departure had begun"), Poses.Wish(Model, Body, 9.0, Length, Wish));
  Body.action = Action();
  Events.push_back(Event{9.1, -1, Uplink{7, UplinkStep::Break, Vec2{}}});
  Take(Poses, 9.1);
  TestFalse(TEXT("broken: the body goes back to what it does"), Poses.Wish(Model, Body, 9.1, Length, Wish));
  Body.action.kind = ActionKind::Uplink;
  Body.action.anticipation = 0.f;
  TestFalse(TEXT("and the next channel starts in its loop"), Poses.Wish(Model, Body, 9.5, Length, Wish));
  return true;
}

#endif
