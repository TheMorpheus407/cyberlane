// HALO's cone wind-up and release, from docs/unreal/modules/fx/halo.md, section "HaloCone.cpp".
// The sheet's "Files" section sets the cast order: count-in or mic placement precedes the Encore branch.
// Browser reference: packages/client/src/game/haloFx/coneFx.ts:8-35.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HaloCountIn.h"
#include "HaloDraw.h"
#include "HaloEncore.h"

namespace {
constexpr float Cm = 100.f;
constexpr int32 Fronts = 2;

struct FCone {
  explicit FCone(const FCyberlaneFxBeat& Beat)
      : Origin(FVector2D(Beat.Origin) / Cm),
        Aim(HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y)),
        Radius(FMath::Max(1.5f, Beat.Radius)),
        Span(FMath::DegreesToRadians(FMath::Clamp(Beat.AngleDegrees, 20.f, 170.f))) {}

  FVector2D Origin;
  HaloDraw::FAim Aim;
  float Radius;
  float Span;

  HaloDraw::FRingOpts WaveFronts(int32 Count, float From, float SpanScale = 1.f) const {
    HaloDraw::FRingOpts Rings;
    Rings.Mode = Fronts;
    Rings.Count = Count;
    Rings.From = From;
    Rings.Span = SpanScale * Span;
    Rings.Yaw = Aim.Yaw;
    return Rings;
  }
};

void Push(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Dir, float Slide, float Tilt, float Life, float Attack) {
  FCyberlaneBodyPush Motion;
  Motion.Dir = Dir;
  Motion.Slide = Slide * Cm;
  Motion.Tilt = Tilt;
  Motion.Life = Life;
  Motion.Attack = Attack;
  Fx.Push(Beat.Source, Beat.Now, Motion);
}

void ConeAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  HaloCountIn(Fx, Beat, TEXT("cone"), Beat.bUltimate);
  if (Beat.bUltimate) {
    CyberlaneHaloEncoreAnticipation(Fx, Beat);
    return;
  }

  const FCone Cone(Beat);
  Push(Fx, Beat, -Cone.Aim.U, 0.05f, 0.06f, Beat.Windup + 0.08f, 0.85f);

  auto Rim = Cone.WaveFronts(1, 0.96f);
  Rim.Weight = 0.7f;
  Rim.Hdr = 0.8f;
  HaloDraw::GroundRings(Fx, Beat.Windup + 0.12f, Cone.Origin, Cone.Radius, Beat.Team, Rim);
  Fx.LightBurst(Beat.Now, Beat.At, Beat.Accent, 2.2f * Cm, 0.9f, Beat.Windup + 0.1f, 0.8f * Beat.Windup, 2);
}

void ConeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Cast) {
  const FCyberlaneFxBeat Beat = HaloAtMic(Cast, Cast.Now);
  if (Beat.bUltimate) {
    CyberlaneHaloEncorePeak(Fx, Beat);
    return;
  }

  const FCone Cone(Beat);
  Push(Fx, Beat, Cone.Aim.U, 0.12f, 0.12f, 0.34f, 0.25f);
  Fx.Kick(Beat.Source, Cone.Aim.U, 4.5f, 110.f);

  auto Ground = Cone.WaveFronts(4, 0.5f);
  Ground.GapAt = 0.3f;
  Ground.Pool = 0.5f;
  Ground.Hdr = 1.25f;
  Ground.H = 0.12f;
  HaloDraw::GroundRings(Fx, 0.62f, Cone.Origin, Cone.Radius, Beat.Team, Ground);

  auto Chest = Cone.WaveFronts(2, 0.5f, 0.9f);
  Chest.Weight = 0.7f;
  Chest.Hdr = 0.9f;
  Chest.H = 1.1f;
  Fx.Schedule(Beat.Now + 0.03, [Origin = Cone.Origin, Radius = 0.94f * Cone.Radius, Team = Beat.Team, Chest](FCyberlaneFxRuntime& Runtime) {
    HaloDraw::GroundRings(Runtime, 0.5f, Origin, Radius, Team, Chest);
  });

  static const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));
  Fx.StarFlare(Beat.At, Silver, 0.9f * Cm, 0.12f, 2.2f);
  for (int32 Index = 0; Index < 5; ++Index) {
    const float Angle = Cone.Aim.Yaw + (Index / 4.f - 0.5f) * 0.9f * Cone.Span;
    const FVector2D Ray(FMath::Sin(Angle), FMath::Cos(Angle));
    const FVector Direction(Ray, 0.2f);
    HaloDraw::Glints(Fx, Cone.Origin + Ray * 1.2f, 1.1f, Beat.Team, 4, 8.f, &Direction, 0.4f, 0.9f);
  }

  const FVector LightAt(Cone.Origin + Cone.Aim.U * (0.45f * Cone.Radius), 1.0f);
  Fx.LightBurst(Beat.Now, LightAt * Cm, Beat.Accent, FMath::Max(2.6f, 0.7f * Cone.Radius) * Cm, 1.6f, 0.4f, 0.02f, 3);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloCone) {
  Registry.Add(TEXT("halo.castConeAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), &ConeAnticipation});
  Registry.Add(TEXT("halo.castConeRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &ConeRelease});
}
