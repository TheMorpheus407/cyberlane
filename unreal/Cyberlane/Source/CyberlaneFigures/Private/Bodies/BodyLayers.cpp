// The live path of the Figures module: what the frame lists stands on the map this frame.
// A body exists exactly while its entity is in Frame::entities: the client lists only what the viewer's team sees
// (and the dead as long as they are to be seen), so what is not seen is not drawn. Structures are always listed
// and change state. Projectiles, pickups and zones are the Fx module's.
#include "Anim/ClipDirector.h"
#include "Anim/FallPose.h"
#include "Anim/StructureLayers.h"
#include "Anim/UplinkPose.h"
#include "Animation/AnimSequence.h"
#include "Body.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFigureTable.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Proof/BodyTrace.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneBodies, Log, All);

namespace {
FName NameOf(cl::view::Text Text) {
  const FUTF8ToTCHAR Wide(Text.data(), static_cast<int32>(Text.size()));
  return FName(Wide.Length(), Wide.Get());
}

/** The figures show their side, not the relation (Figures.md 4.8): A 0xff4f9a, B 0xd8f53a, neutral 0xe9edf4. */
FLinearColor TeamColour(cl::view::Team Team) {
  switch (Team) {
    case cl::view::Team::A: return FLinearColor(1.0f, 0.078f, 0.323f);
    case cl::view::Team::B: return FLinearColor(0.686f, 0.913f, 0.042f);
    default: return FLinearColor(0.815f, 0.846f, 0.905f);
  }
}

/** A structure's own light in its team's colour, softened so that it tints the street instead of painting it. */
FLinearColor TeamLight(cl::view::Team Team) {
  return Team == cl::view::Team::A ? FLinearColor(1.0f, 0.3f, 0.5f) : FLinearColor(0.72f, 1.0f, 0.3f);
}
// The figure's mark for the drawn look (Build/make_figure_toon.py), carried by the material parameter RimStrength:
// 0.10 team A, 0.20 team B, 0.30 no team, 0.05 more for a structure. The pass redraws exactly what carries it.
float ToonMark(cl::view::Team Team, bool bStructure) {
  return (Team == cl::view::Team::A ? 0.10f : Team == cl::view::Team::B ? 0.20f : 0.30f) + (bStructure ? 0.05f : 0.f);
}
const FName AimBone("aim");

// ---- The Relay (Figures.md 6; browser: units.ts:123-126, 638-644, 735-744, game.ts:221-240, 2466-2472).
const cl::view::Text RelaySubtype("relay");
constexpr float RelayBlendSeconds = 0.38f;

/** The side the Relay shows: its holder, which the view tells both teams (Frame::objectives is public), else nobody. */
cl::view::Team RelayHolder(const cl::view::Frame& Frame, cl::view::EntityId Id, cl::view::Team Listed) {
  for (const cl::view::Objective& Objective : Frame.objectives) {
    if (Objective.type == cl::view::ObjectiveType::Relay && Objective.entityId == Id) return Objective.owned ? Objective.owner : cl::view::Team::Neutral;
  }
  return Listed;
}

/**
 * A unit's lamps (Figures.md 6): a team's unit in its team's colour (team A 0xff4f9a, team B 0xd8f53a), a neutral
 * 0xdcefff, the neutral Wrecker 0xffa812. The delivered lamp textures of all unit models are white masks, which the
 * drawn look passes through as lamps because they outshine the light on them (make_figure_toon.py, "self-lit
 * parts"). A colour of the same weight in that measure (luminance, or 0.55 of its strongest channel for a saturated
 * pink) burns as clearly as the white did.
 */
FLinearColor UnitLamps(cl::view::Team Team, cl::view::Text Subtype) {
  static const FLinearColor Neutral = FLinearColor::FromSRGBColor(FColor(0xdc, 0xef, 0xff));
  static const FLinearColor NeutralWrecker = FLinearColor::FromSRGBColor(FColor(0xff, 0xa8, 0x12));
  const FLinearColor Colour = Team != cl::view::Team::Neutral ? TeamColour(Team) : Subtype == cl::view::Text("wrecker") ? NeutralWrecker : Neutral;
  const float Weight = FMath::Max(0.3f * Colour.R + 0.5f * Colour.G + 0.2f * Colour.B, 0.55f * FMath::Max3(Colour.R, Colour.G, Colour.B));
  const float Gain = 1.f / FMath::Max(Weight, 0.05f);
  return FLinearColor(Colour.R * Gain, Colour.G * Gain, Colour.B * Gain, 1.f);
}

/** A fallen unit's lamps go out between 30 % and 80 % of its death clip (Figures.md 6). */
float UnitLampPower(const FCyberlaneClipWish& Wish, float DeathSeconds) {
  if (Wish.Clip != FName("death")) return 1.f;
  return DeathSeconds > 0.f ? 1.f - FMath::SmoothStep(0.3f, 0.8f, Wish.Time / DeathSeconds) : 0.f;
}

/**
 * The match is on the screen: Match and Result, and the countdown once the loading card is gone (the own client ready
 * and the server counting down: the card's rule, LoadingScreen.cpp; the camera stands on the spawn from the loading on).
 * The browser drew the bodies at their spawns under the countdown; they did not appear with the match's first frame.
 * Behind the card they wait until the loading has brought their models in one per frame and asks for them
 * (ScreenFlow.cpp, WarmStand): then they stand behind it, so that the countdown's first frame draws nothing for the
 * first time.
 */
bool ShowsMatch(const cl::view::Frame& Frame) {
  if (Frame.screen == cl::view::Screen::Match || Frame.screen == cl::view::Screen::Result) return true;
  if (Frame.screen != cl::view::Screen::Loading || Frame.loading.phase == cl::view::LoadingPhase::Loading) return false;
  for (const cl::view::LoadingSeat& Seat : Frame.loading.seats) {
    if (Seat.own) return Seat.ready;
  }
  return false;
}
}  // namespace

void UCyberlaneFiguresSubsystem::WarmStand(TConstArrayView<TPair<int32, FName>> Models, const FVector2D& At) {
  bBehindCard = true;
  Stand.Reset();
  const FCyberlaneFigureTable& Table = FCyberlaneFigureTable::Get();
  UWorld* World = GetWorld();
  if (!Table.IsLoaded() || !World) return;
  const UCyberlaneWorldSubsystem* Ground = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  const auto Load = [this](const FString& Path) { return Asset(Path); };
  TSet<const FCyberlaneModelInfo*> Standing;
  int32 Count = 0;
  for (const TPair<int32, FName>& Wanted : Models) {
    float Scale = 1.f, Lift = 0.f;
    const FCyberlaneModelInfo* Model = Wanted.Key == 0 ? Table.Operative(Wanted.Value) : Wanted.Key == 1 ? Table.Unit(Wanted.Value, Scale, Lift) : nullptr;
    if (!Model || Standing.Contains(Model)) continue;
    Standing.Add(Model);
    FCyberlaneBodyLook Look;
    Look.Team = TeamColour(cl::view::Team::A);
    Look.RimStrength = ToonMark(cl::view::Team::A, false);
    Look.RingRadius = 0.5f;
    TSharedPtr<FCyberlaneBody> Body = MakeShared<FCyberlaneBody>(*World, *Model, Scale, Look, Load);
    if (!Body->IsValid()) continue;
    // Two rows around the point, 1.6 m apart: inside the match camera's view of the own spawn.
    const double X = At.X + (Count / 2 - 3.5) * 1.6, Y = At.Y + (Count % 2 == 0 ? -2.4 : 2.4);
    ++Count;
    Body->SetShown(true);
    Body->Place(CyberlaneCoords::MapToWorld(X, Y, (Ground ? Ground->GroundHeight(X, Y) : 0.0) + Lift), cl::view::Vec2{0.f, 1.f}, 0.f);
    FCyberlaneClipWish Wish;
    Wish.Clip = FName("idle");
    Body->Play(Wish, 0.f, [this, Model](FName Clip) { return Sequence(*Model, Clip); });
    Stand.Add(Body);
  }
  UE_LOG(LogCyberlaneBodies, Display, TEXT("CYBERLANE bodies: %d models stand behind the loading card at %.1f/%.1f"), Stand.Num(), At.X, At.Y);
}

void UCyberlaneFiguresSubsystem::ApplyFrame(const cl::view::Frame& Frame) {
  Pickable.Reset();
  // The loading's rule holds for its own loading: any other screen ends it.
  if (Frame.screen != cl::view::Screen::Loading) {
    bBehindCard = false;
    Stand.Reset();
  }
  if (!ShowsMatch(Frame) && !bBehindCard) {
    Bodies.Reset();
    StructureBodies.Reset();
    return;
  }
  const FCyberlaneFigureTable& Table = FCyberlaneFigureTable::Get();
  if (!Table.IsLoaded()) {
    if (!bWarnedNoData) UE_LOG(LogCyberlaneBodies, Error, TEXT("CYBERLANE bodies: no figure data, nothing is drawn"));
    bWarnedNoData = true;
    return;
  }
  UWorld* World = GetWorld();
  const UCyberlaneWorldSubsystem* Ground = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  if (RimStrength < 0.f && Ground && Ground->IsLoaded()) {
    // The look of a scene file names the rim's strength; without one the rim of the reference frames holds.
    double Value = 1.6;
    Ground->GetScene()->TryGetNumberField(TEXT("rimStrength"), Value);
    RimStrength = Value;
  }
  const double Now = Frame.now;
  const float Dt = static_cast<float>(Frame.delta);
  const auto Load = [this](const FString& Path) { return Asset(Path); };

  if (!Uplinks.IsValid()) Uplinks = MakeShared<FCyberlaneUplinkPoses>();
  Uplinks->TakeBeats(Frame);

  // ---- Operatives, Drones, neutrals.
  // The Relay's mast stands also where the team does not see it (game.ts:2466-2472): its place and its holder are
  // public, and the view lists the mast only while it is seen. Drawn then from its objective, as the browser's
  // stand-in was (game.ts:221-240), under the same id, so that the body stays the same when the mast comes into sight.
  TArray<cl::view::Entity, TInlineAllocator<2>> Masts;
  for (const cl::view::Objective& Objective : Frame.objectives) {
    if (Objective.type != cl::view::ObjectiveType::Relay || Objective.entityId == cl::view::kNoEntity || Frame.find(Objective.entityId)) continue;
    cl::view::Entity& Mast = Masts.AddDefaulted_GetRef();
    Mast.id = Objective.entityId;
    Mast.kind = cl::view::EntityKind::Neutral;
    Mast.subtype = RelaySubtype;
    Mast.team = Objective.owned ? Objective.owner : cl::view::Team::Neutral;
    Mast.pos = Objective.pos;
    Mast.radius = Objective.radius;
    Mast.inert = true;
    // The ring at its foot, as the view gives every listed unit (frame.cpp: `ring.shown` for units, at its radius): a
    // body made by the stand-in keeps it when the mast comes into sight.
    Mast.ring.shown = true;
    Mast.ring.radius = Objective.radius;
  }
  TArray<const cl::view::Entity*> Drawn;
  Drawn.Reserve(static_cast<int32>(Frame.entities.size()) + Masts.Num());
  for (const cl::view::Entity& E : Frame.entities) Drawn.Add(&E);
  for (const cl::view::Entity& Mast : Masts) Drawn.Add(&Mast);
  TSet<int32> Seen;
  TArray<FCyberlaneJointTurn> FallTurns;
  for (int32 Index = 0; Index < Drawn.Num(); ++Index) {
    const cl::view::Entity& E = *Drawn[Index];
    const bool bStandIn = Index >= static_cast<int32>(Frame.entities.size());
    const FCyberlaneModelInfo* Model = nullptr;
    float Scale = 1.f, Lift = 0.f;
    const bool bOperative = E.kind == cl::view::EntityKind::Operative;
    if (bOperative) {
      Model = Table.Operative(NameOf(E.subtype));
      Scale = FMath::Max(1.f, E.radius / 0.5f);  // the Chassis Augment grows the body
    } else if (E.kind == cl::view::EntityKind::Drone || E.kind == cl::view::EntityKind::Neutral || E.kind == cl::view::EntityKind::Sensor) {
      Model = Table.Unit(NameOf(E.subtype), Scale, Lift);
    }
    if (!Model) continue;
    Seen.Add(E.id);
    // A body takes its side's look when it is made; the Relay changes sides while it stands (a capture).
    const bool bRelay = E.kind == cl::view::EntityKind::Neutral && E.subtype == RelaySubtype;
    const cl::view::Team Side = bRelay ? RelayHolder(Frame, E.id, E.team) : E.team;
    FCyberlaneBodyLook Look;
    Look.Team = TeamColour(Side);
    Look.RimStrength = ToonMark(Side, false);
    Look.RingRadius = E.ring.shown ? E.ring.radius : 0.f;
    TSharedPtr<FCyberlaneBody>& Body = Bodies.FindOrAdd(E.id);
    if (!Body.IsValid() || &Body->Model() != Model) Body = MakeShared<FCyberlaneBody>(*World, *Model, Scale, Look, Load);
    if (!Body->IsValid()) continue;
    // The own Operative's ring carries the own accent outside the team's line (Figures.md 4.8).
    Body->SetOwn(bOperative && E.relation == cl::view::Relation::Self);
    if (bRelay) Body->SetLook(Look);
    const bool bDead = E.action.kind == cl::view::ActionKind::Dead;
    const double Height = (Ground ? Ground->GroundHeight(E.pos.x, E.pos.y) : 0.0) + Lift;
    // A fallen body lies until its action ends and goes into the ground over its last 0.8 s.
    Body->SetGone(bDead && E.action.endsAt > 0.0 ? FMath::Clamp(1.f - static_cast<float>((E.action.endsAt - Now) / 0.8), 0.f, 1.f) : 0.f);
    Body->SetShown(E.presence > 0.3f);
    const bool bUplink = E.action.kind == cl::view::ActionKind::Uplink;
    Body->Place(CyberlaneCoords::MapToWorld(E.pos.x, E.pos.y, Height), E.facing, Dt, bUplink);
    const auto Length = [this, Model](FName Clip) {
      const UAnimSequence* Asset = Sequence(*Model, Clip);
      return Asset ? Asset->GetPlayLength() : 0.f;
    };
    FCyberlaneClipWish Wish;
    if (!bOperative) Wish = CyberlaneUnitClip(*Model, E, Now, Length);
    else if (!Uplinks->Wish(*Model, E, Now, Length, Wish)) Wish = CyberlaneOperativeClip(*Model, E, Now, Length);
    // Every unit burns its lamps in its side's colour; the Relay blends to a new holder's over 0.38 s, a fallen
    // unit's go out with its death clip.
    if (!bOperative) {
      const FLinearColor Lit = UnitLamps(Side, E.subtype) * UnitLampPower(Wish, Length(FName("death")));
      Body->Lamps(FLinearColor(Lit.R, Lit.G, Lit.B, 1.f), Dt, bRelay ? RelayBlendSeconds : 0.f);
    }
    // An Operative that falls is drawn falling on top of its clip (Figures.md 4.7); SUDO's tail spinner turns live.
    FallTurns.Reset();
    if (bOperative && bDead) CyberlaneFallTurns(static_cast<float>(Now - E.action.startedAt), FallTurns);
    else if (bOperative) Body->StepSpinner(Dt, E.action.kind, FallTurns);
    Body->Turns(FallTurns);
    Body->Walk(CyberlaneWalkPace(*Model, E), E.travel);
    Body->Play(Wish, Dt, [this, Model](FName Clip) { return Sequence(*Model, Clip); });
    if (bOperative && E.presence > 0.3f) Body->RefreshPose();
    CyberlaneTraceBody(Now, E.id, Model->Id, E.action, E.speed, Wish, Body->Playing());
    if (!bDead && E.presence > 0.3f && !bStandIn) {
      FPickable P;
      P.Id = E.id;
      P.At = FVector2D(E.pos.x, E.pos.y);
      // game.ts HEIGHT and pick: a Sensor is clicked on its disc; the tolerance is 0.35 m.
      P.Radius = (E.kind == cl::view::EntityKind::Sensor ? FMath::Max(E.radius, 0.55f) : E.radius) + 0.35f;
      const FName Sub = NameOf(E.subtype);
      P.Height = bOperative ? 1.8f : E.kind == cl::view::EntityKind::Sensor ? 1.75f : Sub == FName("melee") ? 0.75f : Sub == FName("ranged") ? 0.95f
               : Sub == FName("siege") ? 1.2f : Sub == FName("wrecker") ? 3.6f : E.kind == cl::view::EntityKind::Neutral ? 1.2f : 1.f;
      P.bOperative = bOperative;
      P.Relation = E.relation;
      P.bOwn = E.relation == cl::view::Relation::Self;
      Pickable.Add(P);
    }
  }
  for (auto It = Bodies.CreateIterator(); It; ++It)
    if (!Seen.Contains(It.Key())) It.RemoveCurrent();

  // ---- Hits show on the body: a recoil away from the attacker and a flare of the rim.
  for (const cl::view::Event& Beat : Frame.events) {
    const cl::view::Damage* Hit = std::get_if<cl::view::Damage>(&Beat.beat);
    if (!Hit) continue;
    const TSharedPtr<FCyberlaneBody>* Body = Bodies.Find(Hit->target);
    if (!Body || !Body->IsValid() || Hit->lethal) continue;
    const cl::view::Entity* Attacker = Frame.find(Hit->attacker);
    (*Body)->Hit(Attacker ? Attacker->pos : cl::view::Vec2{Hit->pos.x, Hit->pos.y - 1.f}, Hit->heavy);
  }

  // ---- Structures: Nodes, Gates, the Cores.
  TSet<int32> SeenStructures;
  for (const cl::view::Structure& S : Frame.structures) {
    const FCyberlaneModelInfo* Model = Table.Structure(NameOf(S.kind));
    if (!Model) continue;
    SeenStructures.Add(S.id);
    FStructureState& State = StructureBodies.FindOrAdd(S.id);
    // A structure is no larger than its footprint in the rules; smaller bodies keep their authored size.
    const float Scale = FMath::Min(1.f, S.radius / (Model->Radius + 0.001f));
    if (!State.Body.IsValid()) {
      FCyberlaneBodyLook Look;
      Look.Team = TeamColour(S.team);
      Look.RimStrength = ToonMark(S.team, true);
      State.Body = MakeShared<FCyberlaneBody>(*World, *Model, Scale, Look, Load);
      // One first seen down fell before: its clip stands at its end.
      State.DownSince = S.status == cl::view::StructureStatus::Up ? -1.0 : Now - 60.0;
    }
    if (!State.Body->IsValid()) continue;
    const bool bUp = S.status == cl::view::StructureStatus::Up;
    if (bUp) State.DownSince = -1.0;
    else if (State.DownSince < 0.0) State.DownSince = Now;
    State.Body->Place(CyberlaneCoords::MapToWorld(S.pos.x, S.pos.y, 0.0), cl::view::Vec2{0.f, 1.f}, Dt);
    // The head turns to what it aims at and back to rest, at 6 per second; a fallen one stays as it fell.
    const bool bAims = bUp && (S.targetId != cl::view::kNoEntity || S.action.kind == cl::view::ActionKind::Attack);
    const float Wanted = bAims ? FMath::Atan2(-S.aim.x, S.aim.y) : 0.f;
    if (bUp) State.AimYaw += FMath::FindDeltaAngleRadians(State.AimYaw, Wanted) * FMath::Min(1.f, Dt * 6.f);
    State.Body->Aim(AimBone, State.AimYaw);
    // Its team's light: on while it stands, out over a second when it falls.
    const float Lit = bUp ? 1.f : FMath::Clamp(1.f - static_cast<float>(Now - State.DownSince), 0.f, 1.f);
    const bool bCore = S.kind == cl::view::Text("core");
    State.Body->Light(TeamLight(S.team), (bCore ? 190.f : 260.f) * Lit, Model->Height * Scale * 0.92f, bCore ? 18.f : 12.f);
    const auto Length = [this, Model](FName Clip) {
      const UAnimSequence* Asset = Sequence(*Model, Clip);
      return Asset ? Asset->GetPlayLength() : 0.f;
    };
    // Its state clips (damaged, a Gate's reboot, the Core's petals) lie over what it plays.
    if (!State.Layers.IsValid()) State.Layers = MakeShared<FCyberlaneStructureLayers>();
    TArray<FCyberlaneClipTrack> StateLayers;
    State.Layers->Update(*Model, S, Now, [this, Model](FName Clip) { return Sequence(*Model, Clip); }, StateLayers);
    State.Body->Overlay(StateLayers);
    const FCyberlaneClipWish Wish = CyberlaneStructureClip(*Model, S, Now, State.DownSince, Length);
    State.Body->Play(Wish, Dt, [this, Model](FName Clip) { return Sequence(*Model, Clip); });
    CyberlaneTraceBody(Now, S.id, Model->Id, S.action, 0.f, Wish, State.Body->Playing());
    if (S.status == cl::view::StructureStatus::Up) {
      FPickable P;
      P.Id = S.id;
      P.At = FVector2D(S.pos.x, S.pos.y);
      P.Radius = S.radius + 0.2f;
      P.Height = S.kind == cl::view::Text("outer") ? 5.2f : S.kind == cl::view::Text("middle") ? 5.8f : S.kind == cl::view::Text("gate") ? 5.6f : 6.f;
      P.Relation = S.relation;
      P.bStructure = true;
      Pickable.Add(P);
    }
  }
  for (auto It = StructureBodies.CreateIterator(); It; ++It)
    if (!SeenStructures.Contains(It.Key())) It.RemoveCurrent();
}
