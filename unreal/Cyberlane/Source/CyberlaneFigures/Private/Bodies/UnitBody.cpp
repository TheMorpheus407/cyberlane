// One unit on the map, from the body declarations and units in Figures.md §§3 and 6.
// Browser references: units.ts (placement and light) and unitAnim.ts (clip time and sway).
#include "UnitBody.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneUnitRegistry.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace UnitBody {
namespace {
const FName MoveClip(TEXT("move")), Death(TEXT("death"));
// The figure material (make_figure_toon.py) multiplies the delivered lamp mask by EmissiveFactor; it has no
// TeamColor or LedPower: the colour carries the power.
const FName EmissiveFactor(TEXT("EmissiveFactor"));
constexpr float VisiblePresence = 0.3f;  // Visibility threshold of BodyLayers.cpp, as specified by Figures.md:170.
// Figures.md:435-436 and unitAnim.ts:160-165.
constexpr float DeathLedFadeStart = 0.3f;
constexpr float DeathLedOff = 0.8f;
constexpr float DroneSwayMetres = 0.075f;
// Figures.md:421-422, in map metres.
constexpr double RelayLiftMetres = 0.16;
constexpr double SensorLiftMetres = 0.95;
// Figures.md:310 and units.ts:123-125 use the figure palette for team-owned units.
const FLinearColor TeamA = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff4f9a")));
const FLinearColor TeamB = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("d8f53a")));
// Figures.md:424-425 also specifies the neutral colours for table-only models.
const FLinearColor NeutralUnit = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("dcefff")));
const FLinearColor NeutralWrecker = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffa812")));
constexpr float RelayBlendSeconds = 0.38f;

FLinearColor UnitColour(cl::view::Team Team, const cl::view::Entity& Entity) {
  if (Team == cl::view::Team::A) return TeamA;
  if (Team == cl::view::Team::B) return TeamB;
  const FUTF8ToTCHAR Wide(Entity.subtype.data(), static_cast<int32>(Entity.subtype.size()));
  if (const FCyberlaneUnitEntry* Entry = CyberlaneUnitRegistry().Find(FName(Wide.Length(), Wide.Get()))) {
    return Entry->NeutralLed;
  }
  return Entity.subtype == "wrecker" ? NeutralWrecker : NeutralUnit;
}

struct FRelayBlend {
  FLinearColor From, Target, Shown;
  float Elapsed;
};

FLinearColor RelayColour(USkeletalMeshComponent& Lead, const FLinearColor& Target, float DeltaSeconds) {
  static TMap<TWeakObjectPtr<USkeletalMeshComponent>, FRelayBlend> Blends;
  const TWeakObjectPtr<USkeletalMeshComponent> Key(&Lead);
  FRelayBlend* Blend = Blends.Find(Key);
  if (!Blend) {
    for (auto It = Blends.CreateIterator(); It; ++It) {
      if (!It.Key().IsValid()) It.RemoveCurrent();
    }
    Blends.Add(Key, FRelayBlend{Target, Target, Target, RelayBlendSeconds});
    return Target;
  }
  if (Blend->Target != Target) {
    Blend->From = Blend->Shown;
    Blend->Target = Target;
    Blend->Elapsed = 0.f;
  }
  // units.ts:735-744 starts even an interrupted capture from the colour currently on screen.
  Blend->Elapsed = FMath::Clamp(Blend->Elapsed + DeltaSeconds, 0.f, RelayBlendSeconds);
  Blend->Shown = FMath::Lerp(Blend->From, Target, FMath::SmoothStep(0.f, RelayBlendSeconds, Blend->Elapsed));
  return Blend->Shown;
}

void DressUnitPiece(USkeletalMeshComponent& Piece, const FLinearColor& Colour, float Power) {
  for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot) {
    UMaterialInstanceDynamic* Skin = Cast<UMaterialInstanceDynamic>(Piece.GetMaterial(Slot));
    if (!Skin) Skin = Piece.CreateAndSetMaterialInstanceDynamic(Slot);
    if (!Skin) continue;

    Skin->SetVectorParameterValue(EmissiveFactor, FLinearColor(Colour.R * Power, Colour.G * Power, Colour.B * Power, 1.f));
  }
}
}  // namespace
}  // namespace UnitBody

void FCyberlaneUnitBody::Apply(const cl::view::Entity& Entity, const cl::view::Frame& Frame, double Now, float DeltaSeconds) {
  using namespace UnitBody;

  USkeletalMeshComponent* Lead = LeadMesh();
  if (!Lead) return;
  UWorld* World = Lead->GetWorld();
  if (!World) return;

  const bool bDead = Entity.action.kind == cl::view::ActionKind::Dead;
  const bool bRelay = Entity.subtype == "relay";
  const bool bWrecker = Entity.subtype == "wrecker";
  SetShown(Entity.presence > VisiblePresence && !(bRelay && bDead));
  if (bRelay && bDead) return;  // The Relay leaves no corpse.

  cl::view::Team LedTeam = Entity.team;
  if (bRelay) {
    for (const cl::view::Objective& Objective : Frame.objectives) {
      if (Objective.type == cl::view::ObjectiveType::Relay && Objective.entityId == Entity.id) {
        LedTeam = Objective.owned ? Objective.owner : cl::view::Team::Neutral;
        break;
      }
    }
  }

  const FCyberlaneModelInfo& Info = Model();
  UCyberlaneFiguresSubsystem* Figures = World->GetSubsystem<UCyberlaneFiguresSubsystem>();
  const auto Sequence = [Figures, &Info](FName Clip) {
    return Figures ? Figures->Sequence(Info, Clip) : nullptr;
  };
  const auto Length = [&Sequence](FName Clip) {
    const UAnimSequence* Asset = Sequence(Clip);
    return Asset ? Asset->GetPlayLength() : 0.f;
  };
  const FCyberlanePace Pace = CyberlaneWalkPace(Info, Entity);
  const FCyberlaneClipWish Wish = CyberlaneUnitClip(Info, Entity, Now, Length);

  // The model scale is supplied at construction. Ground height and hovering lift are in map metres.
  const UCyberlaneWorldSubsystem* Terrain = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  const double Ground = Terrain ? Terrain->GroundHeight(Entity.pos.x, Entity.pos.y) : 0.0;
  // Section 6 raises the hovering Relay and sensor above the terrain.
  const double Lift = bRelay ? RelayLiftMetres : Entity.kind == cl::view::EntityKind::Sensor ? SensorLiftMetres : 0.0;
  Place(CyberlaneCoords::MapToWorld(Entity.pos.x, Entity.pos.y, Ground + Lift), Entity.facing, DeltaSeconds);

  Walk(Pace, Entity.travel);
  Play(Wish, DeltaSeconds, Sequence);

  // Sample the move track after blending so the side-step stays in phase with the feet.
  if (!bWrecker && Entity.kind == cl::view::EntityKind::Drone && Wish.Clip == MoveClip) {
    const UAnimSequence* MoveSequence = Sequence(MoveClip);
    if (MoveSequence && MoveSequence->GetPlayLength() > 0.f) {
      for (const FCyberlaneClipTrack& Track : Playing()) {
        if (Track.Sequence != MoveSequence) continue;
        const double Side = DroneSwayMetres * Track.Weight * FMath::Sin(UE_TWO_PI * Track.Time / MoveSequence->GetPlayLength());
        Lead->AddWorldOffset(Lead->GetForwardVector() * CyberlaneCoords::MapToWorld(Side, 0).X);
      }
    }
  }

  float Power = 1.f;
  if (bDead) {
    const float Duration = Length(Death);
    Power = Duration > 0.f ? 1.f - FMath::SmoothStep(DeathLedFadeStart, DeathLedOff, Wish.Time / Duration) : 0.f;
  }
  FLinearColor Colour = UnitColour(LedTeam, Entity);
  if (bRelay) Colour = RelayColour(*Lead, Colour, DeltaSeconds);
  DressUnitPiece(*Lead, Colour, Power);
  for (USceneComponent* Child : Lead->GetAttachChildren()) {
    if (auto* Piece = Cast<USkeletalMeshComponent>(Child)) DressUnitPiece(*Piece, Colour, Power);
  }
}
