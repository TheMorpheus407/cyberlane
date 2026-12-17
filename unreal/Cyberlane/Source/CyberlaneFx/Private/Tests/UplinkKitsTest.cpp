// All ten Operative kits register Uplink channel, depart, arrive, break and respawn recipes,
// and running an Uplink lifecycle through UCyberlaneFxSubsystem succeeds cleanly for every figure
// (run: Build/remote.sh test Cyberlane.Fx).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneKitRegistry.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include <string>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneUplinkKitsTest, "Cyberlane.Fx.UplinkKits",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneUplinkKitsTest::RunTest(const FString&) {
  using namespace cl::view;

  static const TCHAR* const Operatives[] = {TEXT("sudo"), TEXT("afk"), TEXT("volty"), TEXT("halo"), TEXT("hush"),
                                            TEXT("mvp"),  TEXT("lux"), TEXT("magpie"), TEXT("oma"),  TEXT("opal")};
  static const TCHAR* const RequiredBeats[] = {TEXT("uplinkChannel"), TEXT("uplinkDepart"), TEXT("uplinkArrive"), TEXT("uplinkBreak"),
                                               TEXT("respawn")};

  for (const TCHAR* Figure : Operatives) {
    const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(FName(Figure));
    TestNotNull(*FString::Printf(TEXT("kit %s is registered"), Figure), Kit);
    if (Kit) {
      TestTrue(*FString::Printf(TEXT("kit %s paces Uplink motes"), Figure), static_cast<bool>(Kit->MoteInterval));
    }
    for (const TCHAR* Beat : RequiredBeats) {
      const FName Id(*(FString(Figure) + TEXT(".") + Beat));
      const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(Id);
      TestNotNull(*FString::Printf(TEXT("%s is registered"), *Id.ToString()), Entry);
      if (Entry) {
        TestEqual(*FString::Printf(TEXT("%s belongs to kit %s"), *Id.ToString(), Figure), Entry->Kit, FName(Figure));
        TestTrue(*FString::Printf(TEXT("%s has a recipe"), *Id.ToString()), Entry->Play != nullptr);
      }
    }
    const FCyberlaneAbilityEntry* Arrive = CyberlaneAbilityRegistry().Find(FName(*(FString(Figure) + TEXT(".uplinkArrive"))));
    const FCyberlaneAbilityEntry* Respawn = CyberlaneAbilityRegistry().Find(FName(*(FString(Figure) + TEXT(".respawn"))));
    // LUX's re-entry is the arrival's recipe and her ring light coming back on (fx/lux.md, "lux.respawn"): a recipe of its own.
    const bool bOwnReentry = FName(Figure) == FName(TEXT("lux"));
    TestTrue(*FString::Printf(TEXT("%s respawn shares uplinkArrive"), Figure), Arrive && Respawn && (bOwnReentry || Arrive->Play == Respawn->Play));
  }

  // Exercise channel, anticipation, depart, arrive and break for all ten kits in one world.
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
  Context.SetCurrentWorld(World);
  UCyberlaneFxSubsystem* Fx = World->GetSubsystem<UCyberlaneFxSubsystem>();
  if (!TestNotNull(TEXT("the world has the effects subsystem"), Fx)) return false;

  std::vector<Player> Players;
  std::vector<Entity> Entities;
  std::vector<Event> Events;
  Frame F;
  F.screen = Screen::Match;
  F.self.entity = 1;
  F.self.alive = true;
  for (int32 Index = 0; Index < UE_ARRAY_COUNT(Operatives); ++Index) {
    const std::string Name(TCHAR_TO_UTF8(Operatives[Index]));
    Players.push_back({Index, Index < 5 ? Team::A : Team::B, Index == 0 ? Relation::Self : Index < 5 ? Relation::Ally : Relation::Enemy, Name, Name,
                       false, Index + 1});
    Entity E;
    E.id = Index + 1;
    E.kind = EntityKind::Operative;
    E.subtype = Name;
    E.team = Index < 5 ? Team::A : Team::B;
    E.relation = Index == 0 ? Relation::Self : Index < 5 ? Relation::Ally : Relation::Enemy;
    E.pos = Vec2{60.f + 4.f * Index, 30.f};
    E.facing = Vec2{0.f, 1.f};
    E.radius = 0.5f;
    E.presence = 1.f;
    E.maxIntegrity = 600.f;
    Entities.push_back(E);
  }

  const auto Step = [&](double Now) {
    F.now = Now;
    F.delta = 1.0 / 60.0;
    F.tick = static_cast<Tick>(Now * kTicksPerSecond);
    F.players = Players;
    F.entities = Entities;
    F.events = Events;
    Fx->ApplyFrame(F);
    Events.clear();
  };

  // Start + mid-channel + anticipation.
  for (Entity& E : Entities) {
    E.action.kind = ActionKind::Uplink;
    E.action.startedAt = 10.0;
    E.action.progress = 0.5f;
    E.action.anticipation = 0.f;
    Events.push_back({10.0, 300, Uplink{E.id, UplinkStep::Start, E.pos}});
  }
  Step(12.0);
  for (Entity& E : Entities) {
    E.action.progress = 0.95f;
    E.action.anticipation = 0.6f;
  }
  Step(13.8);

  // Depart + arrive for first five, break for last five.
  for (int32 Index = 0; Index < UE_ARRAY_COUNT(Operatives); ++Index) {
    Entity& E = Entities[Index];
    E.action.kind = ActionKind::Idle;
    E.action.progress = 0.f;
    E.action.anticipation = 0.f;
    if (Index < 5) {
      const Vec2 From = E.pos;
      E.pos = Vec2{12.f, 70.f};
      Events.push_back({14.0, 420, Uplink{E.id, UplinkStep::Depart, From}});
      Events.push_back({14.0, 420, Uplink{E.id, UplinkStep::Arrive, E.pos}});
    } else {
      Events.push_back({14.0, 420, Uplink{E.id, UplinkStep::Break, E.pos}});
    }
  }
  Step(14.0);
  Step(14.2);

  GEngine->DestroyWorldContext(World);
  World->DestroyWorld(false);
  return true;
}

#endif
