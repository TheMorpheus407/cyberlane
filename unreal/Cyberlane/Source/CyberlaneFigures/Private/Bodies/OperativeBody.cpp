// One map Operative, from Figures.md §4.8 and the body declarations in §3.
// Browser references: game/figures.ts and game/units.ts, lines 670–716.
#include "OperativeBody.h"

#include "Anim/FallPose.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectAnnotation.h"

namespace OperativeBody {
using cl::view::ActionKind;

constexpr float CentimetresPerMetre = 100.f;

static FLinearColor TeamColor(cl::view::Team Team) {
  // The sheet gives sRGB triplets. FColor stores an additional alpha channel.
  const uint32 RGB = Team == cl::view::Team::A ? 0xff4f9a : Team == cl::view::Team::B ? 0xd8f53a : 0xe9edf4;
  FColor Opaque(RGB);
  Opaque.A = MAX_uint8;
  return FLinearColor::FromSRGBColor(Opaque);
}

static void UpdateRing(AActor& Owner, const FVector& Ground, const cl::view::Entity& Entity, float Chassis, const FLinearColor& Team, bool bOwn,
                       cl::view::Hud::Cursor Cursor) {
  // Body creates the ring as a separate plane, so scaling the lead mesh does not scale the ring.
  UStaticMeshComponent* Disc = Owner.FindComponentByClass<UStaticMeshComponent>();
  if (!Disc) return;

  constexpr float QuadMetres = 2.2f;
  constexpr float LiftMetres = 0.03f;
  constexpr float LineGlow = 1.75f;
  Disc->SetWorldLocation(Ground + FVector::UpVector * (LiftMetres * CentimetresPerMetre));
  Disc->SetWorldScale3D(FVector(QuadMetres * Chassis));
  Disc->SetVisibility(Entity.ring.shown && Entity.action.kind != ActionKind::Dead);
  if (UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Disc->GetMaterial(0))) {
    constexpr float Radius = 0.8f;
    constexpr float LineWidth = 0.045f;
    constexpr float OwnLineWidth = 0.06f;
    constexpr float OwnRadius = 0.98f;
    constexpr float DashCount = 16.f;
    constexpr float WashAttenuation = 0.7f;
    constexpr float HoverOffset = 0.35f;
    static const FLinearColor OwnColour(0.25f, 1.f, 0.91f);
    static const FLinearColor AttackColour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff4040")));

    const bool bAlly = bOwn || Entity.relation == cl::view::Relation::Ally;
    const FLinearColor HoverColour = bAlly ? FLinearColor::White : Cursor == cl::view::Hud::Cursor::Attack ? AttackColour : FLinearColor::Gray;
    Material->SetVectorParameterValue(TEXT("RingColour"), FLinearColor(Team.R * LineGlow, Team.G * LineGlow, Team.B * LineGlow));
    Material->SetVectorParameterValue(TEXT("WashColour"), Team);
    Material->SetScalarParameterValue(TEXT("RingRadius"), Radius);
    Material->SetScalarParameterValue(TEXT("LineWidth"), bOwn ? OwnLineWidth : LineWidth);
    Material->SetScalarParameterValue(TEXT("OwnRing"), bOwn ? 1.f : 0.f);
    Material->SetScalarParameterValue(TEXT("OwnRadius"), OwnRadius);
    Material->SetVectorParameterValue(TEXT("OwnColour"), OwnColour);
    Material->SetScalarParameterValue(TEXT("Conceal"), Entity.concealed);
    Material->SetScalarParameterValue(TEXT("DashCount"), DashCount);
    Material->SetScalarParameterValue(TEXT("WashStrength"), 1.f - WashAttenuation * Entity.concealed);
    Material->SetScalarParameterValue(TEXT("Hovered"), Entity.ring.hovered ? 1.f : 0.f);
    Material->SetScalarParameterValue(TEXT("HoverRadius"), Radius + HoverOffset);
    Material->SetVectorParameterValue(TEXT("HoverColour"), HoverColour);
  }
}

static float LedMultiplier(FName Figure, ActionKind Action, double Now, float DeltaSeconds, float Current) {
  static const FName Volty(TEXT("volty")), Oma(TEXT("oma"));
  if (Figure == Volty || Figure == Oma) return 1.f;
  const bool bActive = Action == ActionKind::Uplink || Action == ActionKind::Cast || Action == ActionKind::Attack;
  constexpr float ActivePulse = 1.48f;
  constexpr float IdleAmplitude = 0.10f;
  constexpr double IdleAngularFrequency = 2.6;
  constexpr float ApproachPerSecond = 12.f;
  const float Target = bActive ? ActivePulse : static_cast<float>(1.f + IdleAmplitude * FMath::Sin(IdleAngularFrequency * Now));
  return FMath::Lerp(Current, Target, FMath::Clamp(DeltaSeconds * ApproachPerSecond, 0.f, 1.f));
}

static void ApplySkin(USkeletalMeshComponent& Piece, const FLinearColor& Colour, float LedCore, float LedPower, const cl::view::Entity& Entity,
                      bool bOutline) {
  // The post process needs the whole posed silhouette, including pieces following the lead.
  constexpr int32 OwnStencil = 2;
  Piece.SetCustomDepthStencilValue(bOutline ? OwnStencil : 0);
  Piece.SetRenderCustomDepth(bOutline);
  for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot) {
    UMaterialInstanceDynamic* Skin = Cast<UMaterialInstanceDynamic>(Piece.GetMaterial(Slot));
    if (!Skin) Skin = Piece.CreateAndSetMaterialInstanceDynamic(Slot);
    if (!Skin) continue;
    // The figure material has no TeamColor, LedCore or LedPower: the rim carries the side, and the delivered lamp
    // mask is multiplied by EmissiveFactor (emissive = mask x team colour x LED power x LED core, section 4.8).
    const float Led = LedCore * LedPower;
    Skin->SetVectorParameterValue(TEXT("RimColour"), Colour);
    Skin->SetVectorParameterValue(TEXT("EmissiveFactor"), FLinearColor(Colour.R * Led, Colour.G * Led, Colour.B * Led, 1.f));
    // The concealment material evaluates Fresnel and height per pixel.
    Skin->SetScalarParameterValue(TEXT("Conceal"), Entity.concealed);
    Skin->SetScalarParameterValue(TEXT("Presence"), Entity.presence);
    Skin->SetScalarParameterValue(TEXT("Decoy"), Entity.decoy ? 1.f : 0.f);
  }
}

constexpr float BaseRadiusMetres = 0.5f;
constexpr float MaxChassisScale = 2.5f;
constexpr double CorpseSinkSeconds = 0.8;
constexpr float DefaultLedCore = 0.68f;
constexpr float RespawnLedSeconds = 0.6f;
constexpr float MaterialiseSeconds = 0.24f;
constexpr float MinimumHeight = 0.1f;
constexpr float BaseWidth = 0.84f;
constexpr float WidthGrowth = 0.16f;

struct FDecoyBirth {
  cl::view::EntityId Id = cl::view::kNoEntity;
  double At = 0.0;
  bool IsDefault() const { return Id == cl::view::kNoEntity; }
};

// The first sighting is on the display clock. Keep it across action changes,
// and start again when a pooled mesh is assigned to another projection.
static FUObjectAnnotationSparse<FDecoyBirth, true> DecoyBirths;

static FVector DecoyScale(USkeletalMeshComponent& Mesh, const cl::view::Entity& Entity, double Now) {
  FDecoyBirth Birth = DecoyBirths.GetAnnotation(&Mesh);
  if (Birth.IsDefault() || Birth.Id != Entity.id || Now < Birth.At) {
    Birth = {Entity.id, Now};
    DecoyBirths.AddAnnotation(&Mesh, Birth);
  }
  const float Progress = FMath::Clamp(static_cast<float>(Now - Birth.At) / MaterialiseSeconds, 0.f, 1.f);
  const float Height = FMath::Max(MinimumHeight, 1.f - FMath::Cube(1.f - Progress));
  const float Width = BaseWidth + WidthGrowth * Height;
  return FVector(Width, Width, Height);
}
}  // namespace OperativeBody

void FCyberlaneOperativeBody::Apply(const cl::view::Entity& Entity, const cl::view::Frame& Frame, double Now, float DeltaSeconds) {
  using namespace OperativeBody;
  USkeletalMeshComponent* Lead = LeadMesh();
  if (!Lead) return;
  UWorld* World = Lead->GetWorld();
  if (!World) return;

  const float Chassis = FMath::Clamp(Entity.radius / BaseRadiusMetres, 1.f, MaxChassisScale);
  const UCyberlaneWorldSubsystem* Terrain = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  const double GroundZ = Terrain ? Terrain->GroundHeight(Entity.pos.x, Entity.pos.y) : 0.0;
  const FVector Ground = CyberlaneCoords::MapToWorld(Entity.pos.x, Entity.pos.y, GroundZ);
  const ActionKind Action = Entity.action.kind;
  const bool bDead = Action == ActionKind::Dead;
  const float Gone =
      bDead && Entity.action.endsAt > 0.0 ? static_cast<float>(FMath::Clamp(1.0 - (Entity.action.endsAt - Now) / CorpseSinkSeconds, 0.0, 1.0)) : 0.f;
  SetGone(Gone);
  Place(Ground, Entity.facing, DeltaSeconds);

  const FLinearColor Colour = TeamColor(Entity.team);
  const bool bOwn = Entity.id == Frame.self.entity;
  const FVector MeshScale = Entity.decoy ? DecoyScale(*Lead, Entity, Now) * Chassis : FVector(Chassis);
  Lead->SetWorldScale3D(MeshScale);
  UpdateRing(*Lead->GetOwner(), Ground, Entity, Chassis, Colour, bOwn, Frame.hud.cursor);
  const FCyberlaneFigureEntry* Entry = CyberlaneFigureRegistry().Find(Model().Id);
  const float LedCore = Entry ? Entry->LedCore : DefaultLedCore;
  CurrentLedMultiplier = LedMultiplier(Model().Id, Action, Now, DeltaSeconds, CurrentLedMultiplier);
  const float ActionAge = static_cast<float>(FMath::Max(0.0, Now - Entity.action.startedAt));
  float LedPower = CurrentLedMultiplier;
  if (bDead)
    LedPower *= CyberlaneFallLedPower(ActionAge);
  else if (Action == ActionKind::Spawn)
    LedPower *= FMath::SmoothStep(0.f, RespawnLedSeconds, ActionAge);

  // Body owns the ring and enables engine contact shadows on all skinned pieces.
  TInlineComponentArray<USkeletalMeshComponent*> Pieces(Lead->GetOwner());
  for (USkeletalMeshComponent* Piece : Pieces) {
    ApplySkin(*Piece, Colour, LedCore, LedPower, Entity, bOwn && !bDead);
  }

  if (UCyberlaneFiguresSubsystem* Figures = World->GetSubsystem<UCyberlaneFiguresSubsystem>()) {
    const auto Sequence = [this, Figures](FName Clip) {
      return Figures->Sequence(Model(), Clip);
    };
    const auto Length = [&Sequence](FName Clip) {
      const UAnimSequence* Animation = Sequence(Clip);
      return Animation ? Animation->GetPlayLength() : 0.f;
    };
    const FCyberlaneClipWish Wish = CyberlaneOperativeClip(Model(), Entity, Now, Length);
    Walk(CyberlaneWalkPace(Model(), Entity), Entity.travel);
    Play(Wish, DeltaSeconds, Sequence);
  }

  SetShown(Entity.presence > 0.f);
}
