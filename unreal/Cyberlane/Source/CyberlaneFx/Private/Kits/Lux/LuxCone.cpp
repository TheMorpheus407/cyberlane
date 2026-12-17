// LUX's key-light cone wind-up and release, from docs/unreal/modules/fx/lux.md, section "LuxCone.cpp".
// Browser reference: packages/client/src/game/luxFx/coneKeyLightFx.ts, lines 1-82.
// LuxMarks.cpp resolves the socket trail and PIP helpers. Its “on socket” and “the … point”
// conventions keep their bone lookups and fallback heights inside those helpers.
#include "LuxMarks.h"
#include "CyberlaneAbilityRegistry.h"

namespace {
namespace LuxCone {
constexpr float Cm = 100.f;
constexpr float MaxConeAngleDegrees = 170.f;  // Upper clamp in the sheet's opening half-angle formula.
constexpr int32 Blades = 7;
constexpr float Sweep = 0.13f;
constexpr float LampHeight = 3.2f;
const FLinearColor Pearl(FColor::FromHex(TEXT("fff4e4")));

struct FCone {
  explicit FCone(const FCyberlaneFxBeat& Beat)
      : Aim(CyberlaneLuxAimOf(Beat.Dir)),
        Half(FMath::Clamp(Beat.AngleDegrees, 20.f, MaxConeAngleDegrees) * UE_PI / 360.f),
        Reach(FMath::Max(2.f, Beat.Radius / Cm)) {}  // the beat gives centimetres

  FCyberlaneLuxAim Aim;
  float Half;
  float Reach;
};

void DrawSector(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FCone& Cone, bool bRelease) {
  FCyberlaneFxMesh Ground;
  Ground.Pool = TEXT("lux:ground");
  Ground.Life = bRelease ? 0.6f : Beat.Windup + 0.06f;
  Ground.At = Beat.Origin + FVector::UpVector * (0.09f * Cm);
  Ground.Scale0 = FVector(Cone.Reach, Cone.Reach, 1.f) * Cm;
  Ground.Rot = CyberlaneFxRot(Cone.Aim.Yaw);
  Ground.P1 = 1.f;  // the sector look: lux:ground fades by ground, so its look travels in P1 (Shaders/Lux/Ground.ush)
  Ground.Intensity = bRelease ? 1.3f : 1.2f;
  // Release adds the sweep duration as a fraction of the sector's life and enables its lit fill.
  Ground.Extra = FVector4f(Cone.Half, bRelease ? 0.2167f : 0.f, bRelease ? 1.f : 0.f, 0.f);
  Ground.Team = Beat.Team;
  Ground.Accent = Beat.Accent;
  Fx.Emit(Ground);
}

// Both ultimate phases belong to LuxCrown. Resolve the kit-qualified beat at play time,
// after all ability files have registered.
void PlayCrown(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FName CrownBeat) {
  if (const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(CrownBeat)) {
    Entry->Play(Fx, Beat);
  }
}

void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    static const FName CrownBeat(TEXT("lux.") TEXT("castSelfAnticipation"));
    PlayCrown(Fx, Beat, CrownBeat);
    return;
  }

  const FCone Cone(Beat);
  DrawSector(Fx, Beat, Cone, false);

  FCyberlaneFxTrail Trail;
  Trail.Mode = 0.f;
  Trail.HalfWidth = 0.09f * Cm;
  Trail.Record = Beat.Windup + 0.16f;
  Trail.Fade = 0.26f;
  Trail.Window = 0.4f;
  Trail.Team = Beat.Team;
  Trail.Accent = Beat.Accent;
  Trail.Intensity = 1.25f;
  CyberlaneLuxStartTrail(Fx, Beat.Source, TEXT("applicator"), Trail);

  Fx.StarFlare(Beat.Origin + FVector::UpVector * (LampHeight * Cm), Pearl, 0.5f * Cm, Beat.Windup + 0.05f, 2.0f);
  CyberlaneLuxPipShutterAhead(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, Beat.Windup);

  FCyberlaneBodyPush Push;
  Push.Dir = Cone.Aim.U;
  Push.Slide = 0.14f * Cm;
  Push.Tilt = 0.1f;
  Push.Life = Beat.Windup + 0.25f;
  Push.Attack = 0.6f;
  Fx.Push(Beat.Source, Beat.Now, Push);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    static const FName CrownBeat(TEXT("lux.") TEXT("castSelfRelease"));
    PlayCrown(Fx, Beat, CrownBeat);
    return;
  }

  const FCone Cone(Beat);
  const FVector Forward(Cone.Aim.U, 0.f);
  const FVector Lamp = Beat.Origin - Forward * (0.2f * Cm);
  Fx.Kick(Beat.Source, Cone.Aim.U, 4.0f, 110.f);
  DrawSector(Fx, Beat, Cone, true);

  FCyberlaneFxMesh Blade;
  Blade.Pool = TEXT("lux:blades");
  Blade.Life = 0.34f;
  Blade.At = Lamp + FVector::UpVector * (0.02f * Cm);
  Blade.Scale0 = FVector(Cone.Reach * Cone.Half * 2.f / Blades * 1.5f, Cone.Reach * 0.98f, LampHeight) * Cm;
  Blade.Mode = 1.f;
  Blade.Intensity = 1.5f;
  Blade.Team = Beat.Team;
  Blade.Accent = Beat.Accent;
  for (int32 Index = 0; Index < Blades; ++Index) {
    const float T = static_cast<float>(Index) / (Blades - 1);
    const float Yaw = Cone.Aim.Yaw + (2.f * T - 1.f) * Cone.Half;
    Blade.Delay = T * Sweep;
    Blade.Rot = CyberlaneFxRot(Yaw);
    Fx.Emit(Blade);

    if (Index % 2 == 0) {
      const FVector Ray(FMath::Sin(Yaw), FMath::Cos(Yaw), 0.f);
      const FVector Rim = Beat.Origin + Ray * (Cone.Reach * 0.97f * Cm);
      Fx.Schedule(Beat.Now + Blade.Delay, [Rim](FCyberlaneFxRuntime& Runtime) {
        CyberlaneLuxSparkle(Runtime, Rim + FVector::UpVector * (0.25f * Cm), 0.55f, 0.12f);
        CyberlaneLuxGlitter(Runtime, Rim + FVector::UpVector * (0.3f * Cm), FVector::UpVector, 3, 3.5f, 0.8f);
      });
    }
  }

  CyberlaneLuxSparkle(Fx, Lamp + FVector::UpVector * (LampHeight * Cm), 1.0f, 0.16f);
  CyberlaneLuxPipFlash(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, true);
  const auto Light = [&](float Along, float Height, float RadiusShare, float Peak, float Life, int32 Priority) {
    const FVector At = Beat.Origin + (Forward * (Along * Cone.Reach) + FVector::UpVector * Height) * Cm;
    Fx.LightBurst(Beat.Now, At, Pearl, RadiusShare * Cone.Reach * Cm, Peak, Life, 0.03f, Priority);
  };
  Light(0.6f, 1.0f, 0.9f, 1.14f, 0.4f, 4);
  Light(0.3f, 0.6f, 0.6f, 0.66f, 0.5f, 3);
}
}  // namespace LuxCone
}  // namespace

CYBERLANE_REGISTER(Ability, LuxCone) {
  Registry.Add(TEXT("lux.castConeAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxCone::Anticipation});
  Registry.Add(TEXT("lux.castConeRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxCone::Release});
}
