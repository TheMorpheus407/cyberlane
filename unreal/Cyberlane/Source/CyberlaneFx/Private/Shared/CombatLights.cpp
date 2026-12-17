// Coloured light on the wet road under what fights: zones, shots in flight, Operatives (stronger while they cast).
// The browser handed its road shader up to eight entries, a system beside its effect lights; here they are eight
// point lights of this file's own, beside the runtime's, so the road's answer is the engine's. Fixed: which things
// carry a light, their colours, radii, relative strengths and the choice of eight.
// docs/unreal/modules/fx/shared.md, "CombatLights.cpp"; Fx.md 7.1 (`shared.combatLights`, once per frame).
// Browser reference: render/combatLights.ts:5-81, game.ts:3082-3102.
#include "Components/PointLightComponent.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/LightUnits.h"

namespace CyberlaneFxCombatLights {
namespace view = cl::view;
using CyberlaneFxRead::Metres;

constexpr int32 MaxLights = 8;

struct FLight {
  FVector At = FVector::ZeroVector;
  FLinearColor Colour = FLinearColor::White;
  double Radius = 0.0;  // metres
  float Intensity = 0.f;
  double Score = 0.0;
};

/** The eight best of a frame, the best first. */
struct FChosen {
  TArray<FLight, TInlineAllocator<MaxLights>> Lights;
  FVector2D Focus = FVector2D::ZeroVector;  // the camera's focus on the road, map metres

  // score = priority / (1 + 0.08 x metres on the ground to the camera's focus): a fight off screen never takes a
  // light from one in view. The browser also dropped an intensity of 0.01 or a radius of 0.05 m and less
  // (combatLights.ts:47); none of the four sources below comes near either.
  void Consider(view::Vec2 Pos, double Height, double Radius, const FLinearColor& Colour, float Intensity, double Priority) {
    const double Score = Priority / (1.0 + 0.08 * FVector2D::Distance(FVector2D(Pos.x, Pos.y), Focus));
    int32 Index = Lights.Num();
    while (Index > 0 && Lights[Index - 1].Score < Score) --Index;
    if (Index == MaxLights) return;
    if (Lights.Num() == MaxLights) Lights.Pop(EAllowShrinking::No);
    Lights.Insert(FLight{CyberlaneFxRead::Point(Pos, Height), Colour, Radius, Intensity, Score}, Index);
  }
};

/** The eight lights, made once per runtime as components of its spark actor, which owns them. */
struct FLamps {
  TWeakObjectPtr<UPointLightComponent> Lamps[MaxLights];
  bool bMade = false;
};

// Set up as the runtime's own lights are (Runtime/CyberlaneFxRuntime.cpp, the constructor): movable, in candelas,
// without shadows, hidden while dark.
FLamps& LampsOf(FCyberlaneFxRuntime& Fx) {
  FLamps& Kept = Fx.Part<FLamps>();
  if (Kept.bMade) return Kept;
  Kept.bMade = true;
  ACyberlaneFxSparks& Actor = Fx.Sparks();
  for (TWeakObjectPtr<UPointLightComponent>& Lamp : Kept.Lamps) {
    UPointLightComponent* Component = NewObject<UPointLightComponent>(&Actor);
    Actor.AddInstanceComponent(Component);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetIntensityUnits(ELightUnits::Candelas);
    Component->SetIntensity(0.f);
    Component->SetCastShadows(false);
    Component->SetSourceRadius(CyberlaneFxLight::SourceRadius);
    Component->SetVisibility(false);
    Component->RegisterComponent();
    Lamp = Component;
  }
  return Kept;
}

// None at the lowest world detail (game.ts:3083). A world without the settings (a trial, a test) keeps them.
bool WorldDetailIsLow(const UWorld& World) {
  static const FName WorldDetail(TEXT("world.detail"));
  const UCyberlaneSettingsSubsystem* Settings = UGameInstance::GetSubsystem<UCyberlaneSettingsSubsystem>(World.GetGameInstance());
  return Settings && Settings->Level(WorldDetail) <= 0;
}

// The frame's candidates into the eight best. Empty while the camera has no focus on the road.
void Choose(const FCyberlaneFxRuntime& Fx, const view::Frame& F, FChosen& Chosen) {
  static const FLinearColor NeutralShot = CyberlaneFxRead::Hex(TEXT("44d2ff"));
  // The camera's focus: where its centre ray meets the road (the browser's rig kept that point as its own).
  FVector Eye;
  FQuat Turn;
  if (!Fx.View(Eye, Turn)) return;
  const FVector Forward = Turn.GetForwardVector();
  if (Forward.Z > -UE_KINDA_SMALL_NUMBER) return;
  Chosen.Focus = CyberlaneCoords::WorldToMap(Eye - Forward * (Eye.Z / Forward.Z));

  for (const view::Zone& Zone : F.zones) {
    Chosen.Consider(Zone.pos, 0.45, FMath::Clamp(0.95 * Zone.radius, 1.5, 2.8), CyberlaneFxRead::TeamColour(Zone.team), 0.72f, 1.5);
  }
  for (const view::Entity& Seen : F.entities) {
    if (Seen.kind == view::EntityKind::Projectile) {
      if (Seen.presence <= 0.f) continue;
      // The browser lifted the light to the shot's drawn height, at least 0.55 m, and its road shader did not read
      // the height. The view carries no height of a shot: the light stands at that least height.
      const FLinearColor Colour = Seen.team == view::Team::Neutral ? NeutralShot : CyberlaneFxRead::TeamColour(Seen.team);
      Chosen.Consider(Seen.pos, 0.55, 1.85, Colour, 0.78f, 2.0);
    } else if (Seen.kind == view::EntityKind::Operative && Seen.team != view::Team::Neutral && Seen.presence > 0.3f) {
      // Drawn as Figures draws a body (presence above 0.3). Casting: a wind-up or a channel, the Uplink included.
      const view::ActionKind Doing = Seen.action.kind;
      const bool bCasting = Doing == view::ActionKind::Cast || Doing == view::ActionKind::Channel || Doing == view::ActionKind::Uplink;
      Chosen.Consider(Seen.pos, 0.70, bCasting ? 2.1 : 1.35, CyberlaneFxRead::TeamColour(Seen.team), bCasting ? 0.68f : 0.22f, bCasting ? 1.4 : 0.45);
    }
  }
}

// The beat: Now only. The list is rebuilt each frame: the chosen are written, the rest hidden. The strength is the
// sheet's as it stands (the browser's road lights did not follow the effects' budget).
void SharedCombatLights(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  const UWorld* World = Fx.World();
  if (!World) return;
  FChosen Chosen;
  if (!WorldDetailIsLow(*World)) Choose(Fx, CyberlaneFxFrame(), Chosen);

  FLamps& Kept = LampsOf(Fx);
  for (int32 Index = 0; Index < MaxLights; ++Index) {
    UPointLightComponent* Lamp = Kept.Lamps[Index].Get();
    if (!Lamp) continue;
    const bool bLit = Index < Chosen.Lights.Num();
    if (bLit) {
      const FLight& Light = Chosen.Lights[Index];
      Lamp->SetWorldLocation(Light.At);
      Lamp->SetLightColor(Light.Colour);
      Lamp->SetAttenuationRadius(static_cast<float>(Metres(Light.Radius)) * CyberlaneFxLight::AttenuationPerRadius);
      Lamp->SetIntensity(Light.Intensity * CyberlaneFxLight::CandelasPerStrength);
    }
    // A light that is off is hidden, so that it costs nothing in the renderer's light list.
    if (Lamp->IsVisible() != bLit) Lamp->SetVisibility(bLit);
  }
}
}  // namespace CyberlaneFxCombatLights

CYBERLANE_REGISTER(Ability, SharedCombatLights) {
  Registry.Add(TEXT("shared.combatLights"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxCombatLights::SharedCombatLights});
}
