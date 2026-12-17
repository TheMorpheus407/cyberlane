// The dispatch against docs/unreal/modules/Fx.md, section 4, and the rules of BeatDispatch.cpp on top of it:
// one release per action, a cast's release at now + clamp(releaseAt - now, 0.02, 0.45) and inside a frame, a shot's
// beats from its first frame to `shotEnd`, a hit's beats and their order, and nothing kept across a clock that jumps
// back (run: Build/remote.sh test Cyberlane.Fx).
// The beats are raised for a figure of the test's own, `fxtest`, whose abilities only write down that they were played.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Runtime/BeatDispatch.h"
#include <string>
#include <vector>

namespace CyberlaneFxDispatchTest {
/** One played beat: its name, the beat, and whether the frame was there for it. */
struct FPlayed {
  FName Beat;
  FCyberlaneFxBeat With;
  bool bFrame = false;
};
TArray<FPlayed>* Record = nullptr;  // set by the running test only

template <int32 Index>
void Play(FCyberlaneFxRuntime&, const FCyberlaneFxBeat& Beat);

const TCHAR* const Beats[] = {TEXT("basicRangedRelease"), TEXT("basicMeleeRelease"), TEXT("basicShot"), TEXT("shotEnd"),          TEXT("basicHit"),
                              TEXT("takeHit"),            TEXT("castLineAnticipation"), TEXT("castLineRelease"), TEXT("castConeAnticipation"),
                              TEXT("castConeRelease"),    TEXT("castCircleAnticipation"), TEXT("castCircleRelease"), TEXT("castSelfAnticipation"),
                              TEXT("castSelfRelease"),    TEXT("death"), TEXT("figure")};

template <int32 Index>
void Play(FCyberlaneFxRuntime&, const FCyberlaneFxBeat& Beat) {
  if (Record) Record->Add({FName(Beats[Index]), Beat, CyberlaneFxFrame().now == Beat.Now && CyberlaneFxFrame().players.size() > 0});
}
}  // namespace CyberlaneFxDispatchTest

CYBERLANE_REGISTER(Ability, FxDispatchTest) {
#if WITH_DEV_AUTOMATION_TESTS
  using namespace CyberlaneFxDispatchTest;
  void (*const Functions[])(FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) = {&Play<0>,  &Play<1>,  &Play<2>,  &Play<3>,  &Play<4>,  &Play<5>,
                                                                              &Play<6>,  &Play<7>,  &Play<8>,  &Play<9>,  &Play<10>, &Play<11>,
                                                                              &Play<12>, &Play<13>, &Play<14>, &Play<15>};
  for (int32 Index = 0; Index < UE_ARRAY_COUNT(Beats); ++Index) {
    Registry.Add(FName(*(FString(TEXT("fxtest.")) + Beats[Index])), FCyberlaneAbilityEntry{TEXT("fxtest"), Functions[Index]});
  }
#endif
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneFxDispatchTest, "Cyberlane.Fx.Dispatch",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneFxDispatchTest::RunTest(const FString&) {
  using namespace CyberlaneFxDispatchTest;
  using namespace cl::view;
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
  Context.SetCurrentWorld(World);
  UCyberlaneFxSubsystem* Fx = World->GetSubsystem<UCyberlaneFxSubsystem>();
  if (!TestNotNull(TEXT("the world has the effects' subsystem"), Fx)) return false;

  TArray<FPlayed> Played;
  Record = &Played;
  const auto Count = [&Played](const TCHAR* Beat) {
    int32 Found = 0;
    for (const FPlayed& P : Played) Found += P.Beat == FName(Beat) ? 1 : 0;
    return Found;
  };
  const auto Last = [&Played](const TCHAR* Beat) -> const FPlayed* {
    for (int32 Index = Played.Num() - 1; Index >= 0; --Index) {
      if (Played[Index].Beat == FName(Beat)) return &Played[Index];
    }
    return nullptr;
  };

  // Two Operatives of the test's figure, 6 m apart, and the roster that names them.
  std::vector<Player> Roster(2);
  Roster[0] = {0, Team::A, Relation::Self, "one", "fxtest", false, 1};
  Roster[1] = {1, Team::B, Relation::Enemy, "two", "fxtest", false, 2};
  std::vector<Entity> Bodies(2);
  for (int32 Index = 0; Index < 2; ++Index) {
    Entity& E = Bodies[Index];
    E.id = Index + 1;
    E.kind = EntityKind::Operative;
    E.subtype = "fxtest";
    E.team = Index == 0 ? Team::A : Team::B;
    E.pos = Vec2{10.f + 6.f * Index, 20.f};
    E.radius = 0.5f;
    E.maxIntegrity = 600.f;
  }
  std::vector<Event> Events;
  Frame F;
  F.screen = Screen::Match;
  F.self.entity = 1;
  F.self.alive = true;
  const auto Apply = [&](double Now) {
    F.now = Now;
    F.delta = 1.0 / 60.0;
    F.tick = static_cast<Tick>(Now * kTicksPerSecond);
    F.players = Roster;
    F.entities = Bodies;
    F.events = Events;
    Fx->ApplyFrame(F);
    Events.clear();
  };

  // A release, delivered twice for one action (predicted, then confirmed): one beat.
  Bodies[0].action.kind = ActionKind::Attack;
  Bodies[0].action.serial = 7;
  AttackRelease Release;
  Release.attacker = 1;
  Release.target = 2;
  Release.from = Bodies[0].pos;
  Release.to = Bodies[1].pos;
  Release.predicted = true;
  Events.push_back({100.0, -1, Release});
  Apply(100.0);
  Release.predicted = false;
  Events.push_back({100.05, 3001, Release});
  Apply(100.05);
  TestEqual(TEXT("one release for one action"), Count(TEXT("basicRangedRelease")), 1);
  if (const FPlayed* P = Last(TEXT("basicRangedRelease"))) {
    TestTrue(TEXT("the release has the frame"), P->bFrame);
    TestTrue(TEXT("its direction is target - attacker, not normalised"), P->With.Dir.Equals(FVector(600.0, 0.0, 0.0), 0.01));
    TestTrue(TEXT("the own Operative acts"), P->With.bOwn);
  }
  Bodies[0].action.serial = 8;
  Events.push_back({100.5, 3015, Release});
  Apply(100.5);
  TestEqual(TEXT("the next action has its own release"), Count(TEXT("basicRangedRelease")), 2);

  // A hit: the attacker's basicHit, the target's takeHit, in that order.
  Damage Hit;
  Hit.target = 2;
  Hit.attacker = 1;
  Hit.pos = Bodies[1].pos;
  Hit.amount = 60.f;
  Hit.sourceKind = SourceKind::BasicAttack;
  Events.push_back({100.6, 3018, Hit});
  Apply(100.6);
  TestEqual(TEXT("a basic hit"), Count(TEXT("basicHit")), 1);
  TestEqual(TEXT("a hit taken"), Count(TEXT("takeHit")), 1);
  if (const FPlayed* P = Last(TEXT("basicHit"))) TestEqual(TEXT("the contact height of an Operative"), P->With.At.Z, 115.0, 0.01);
  if (const FPlayed* P = Last(TEXT("takeHit"))) {
    TestTrue(TEXT("a tenth of the integrity is heavy for the one hit"), P->With.bHeavy);
    TestEqual(TEXT("the attacker's distance"), P->With.Distance, 600.f, 0.01f);
  }

  // A cast: the anticipation at once, the release at now + clamp(releaseAt - now, 0.02, 0.45), inside a frame.
  Bodies[1].action.kind = ActionKind::Cast;
  Bodies[1].action.serial = 3;
  CastStart Cast;
  Cast.caster = 2;
  Cast.program = "needle";
  Cast.shape = AimShape::Line;
  Cast.from = Bodies[1].pos;
  Cast.to = Bodies[0].pos;
  Cast.releaseAt = 103.0;  // two seconds away: clamped to 0.45
  Events.push_back({101.0, 3030, Cast});
  Events.push_back({101.0, 3030, Cast});
  Apply(101.0);
  TestEqual(TEXT("one anticipation for one cast"), Count(TEXT("castLineAnticipation")), 1);
  Apply(101.4);
  TestEqual(TEXT("no release before its time"), Count(TEXT("castLineRelease")), 0);
  Apply(101.46);
  TestEqual(TEXT("the release 0.45 s after the cast"), Count(TEXT("castLineRelease")), 1);
  if (const FPlayed* P = Last(TEXT("castLineRelease"))) {
    TestTrue(TEXT("the release is played inside a frame"), P->bFrame);
    TestEqual(TEXT("at the frame's clock"), P->With.Now, 101.46, 1e-9);
    TestTrue(TEXT("the aim's unit vector"), P->With.Dir.Equals(FVector(-1.0, 0.0, 0.0), 1e-6));
  }

  // A basic shot: a beat per frame with its first place as origin, and shotEnd once it has been gone for 0.06 s.
  Entity Shot;
  Shot.id = 50;
  Shot.kind = EntityKind::Projectile;
  Shot.subtype = "basic";
  Shot.team = Team::A;
  Shot.sourceId = 1;
  Shot.targetId = 2;
  Shot.pos = Vec2{11.f, 20.f};
  Shot.facing = Vec2{1.f, 0.f};
  Bodies.push_back(Shot);
  Apply(102.0);
  Bodies[2].pos = Vec2{13.f, 20.f};
  Apply(102.05);
  TestEqual(TEXT("a shot's beat per frame"), Count(TEXT("basicShot")), 2);
  if (const FPlayed* P = Last(TEXT("basicShot"))) {
    TestEqual(TEXT("the shot's id"), P->With.Id, 50);
    TestEqual(TEXT("seconds since it was first seen"), P->With.Since, 0.05f, 1e-4f);
    TestTrue(TEXT("its origin is where it left"), FMath::Abs(P->With.Origin.X - P->With.At.X) > 150.0);
  }
  Bodies.pop_back();
  Apply(102.08);
  TestEqual(TEXT("not ended after 0.03 s"), Count(TEXT("shotEnd")), 0);
  Apply(102.12);
  Apply(102.2);
  TestEqual(TEXT("ended once"), Count(TEXT("shotEnd")), 1);

  // The own Operative falls by the frame's word; the fallen get no `figure` beat.
  const int32 FiguresBefore = Count(TEXT("figure"));
  F.self.alive = false;
  Bodies[0].action.kind = ActionKind::Dead;
  Apply(103.0);
  TestEqual(TEXT("the own death"), Count(TEXT("death")), 1);
  TestEqual(TEXT("a figure beat for the living one only"), Count(TEXT("figure")), FiguresBefore + 1);

  // A clock that jumps back by more than a second is another match: a pending release is forgotten.
  Bodies[1].action.serial = 4;
  Events.push_back({103.1, 3093, Cast});
  Apply(103.1);
  const int32 ReleasesBefore = Count(TEXT("castLineRelease"));
  Apply(50.0);
  Apply(51.0);
  TestEqual(TEXT("nothing of the match before"), Count(TEXT("castLineRelease")), ReleasesBefore);

  // ProgramLook radii/angles flow into circle, cone and ultimate beats, and predicted casts anchor to F.now.
  std::vector<ProgramLook> Looks;
  ProgramLook ConeLook;
  ConeLook.id = "sweep";
  ConeLook.owner = 0;
  ConeLook.shape = AimShape::Cone;
  ConeLook.range = 5.f;
  ConeLook.angle = FMath::DegreesToRadians(60.f);
  Looks.push_back(ConeLook);
  ProgramLook CircleLook;
  CircleLook.id = "ripple";
  CircleLook.owner = 0;
  CircleLook.shape = AimShape::Circle;
  CircleLook.range = 5.f;
  CircleLook.radius = 1.5f;
  Looks.push_back(CircleLook);
  ProgramLook UltLook;
  UltLook.id = "pulse";
  UltLook.owner = 0;
  UltLook.shape = AimShape::Nova;
  UltLook.radius = 3.f;
  UltLook.ultimate = true;
  Looks.push_back(UltLook);
  F.programs = Looks;
  F.self.alive = true;
  Bodies[0].seat = 0;
  Bodies[0].action.kind = ActionKind::Cast;
  Bodies[0].action.serial = 11;
  CastStart OwnCone;
  OwnCone.caster = 1;
  OwnCone.program = "sweep";
  OwnCone.shape = AimShape::Cone;
  OwnCone.aim = CastAim::Point;
  OwnCone.from = Bodies[0].pos;
  OwnCone.to = Bodies[1].pos;
  OwnCone.releaseAt = 52.30;  // prediction clock 52.15 + 0.15 s wind-up while F.now is 52.00
  OwnCone.predicted = true;
  Events.push_back({52.15, -1, OwnCone});
  Apply(52.00);
  if (const FPlayed* P = Last(TEXT("castConeAnticipation"))) {
    TestEqual(TEXT("cone radius from ProgramLook"), P->With.Radius, 500.f, 0.1f);
    TestEqual(TEXT("cone angle converted from radians to degrees"), P->With.AngleDegrees, 60.f, 0.1f);
    TestEqual(TEXT("predicted cast release anchored to F.now + windup"), P->With.Until, 52.15, 1e-4);
  } else {
    AddError(TEXT("expected castConeAnticipation"));
  }
  Apply(52.16);
  TestEqual(TEXT("predicted cone release fires after 0.15 s, not delayed by render lag"), Count(TEXT("castConeRelease")), 1);

  Bodies[0].action.serial = 12;
  CastStart OwnCircle;
  OwnCircle.caster = 1;
  OwnCircle.program = "ripple";
  OwnCircle.shape = AimShape::Circle;
  OwnCircle.aim = CastAim::Point;
  OwnCircle.from = Bodies[0].pos;
  OwnCircle.to = Bodies[1].pos;
  OwnCircle.releaseAt = 53.30;
  OwnCircle.predicted = true;
  Events.push_back({53.15, -1, OwnCircle});
  Apply(53.00);
  if (const FPlayed* P = Last(TEXT("castCircleAnticipation"))) {
    TestEqual(TEXT("circle radius from ProgramLook"), P->With.Radius, 150.f, 0.1f);
  } else {
    AddError(TEXT("expected castCircleAnticipation"));
  }

  Bodies[0].action.serial = 13;
  CastStart OwnUlt;
  OwnUlt.caster = 1;
  OwnUlt.program = "pulse";
  OwnUlt.shape = AimShape::Nova;
  OwnUlt.aim = CastAim::None;
  OwnUlt.from = Bodies[0].pos;
  OwnUlt.to = Bodies[0].pos;
  OwnUlt.releaseAt = 54.30;
  OwnUlt.ultimate = true;
  OwnUlt.predicted = true;
  Events.push_back({54.15, -1, OwnUlt});
  Apply(54.00);
  if (const FPlayed* P = Last(TEXT("castSelfAnticipation"))) {
    TestEqual(TEXT("ultimate radius from ProgramLook"), P->With.Radius, 300.f, 0.1f);
    TestTrue(TEXT("ultimate flag set"), P->With.bUltimate);
  } else {
    AddError(TEXT("expected castSelfAnticipation"));
  }

  Record = nullptr;
  GEngine->DestroyWorldContext(World);
  World->DestroyWorld(false);
  return true;
}

#endif
