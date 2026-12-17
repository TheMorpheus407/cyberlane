// HALO's circle cast (mic drop), from docs/unreal/modules/fx/halo.md, section HaloDrop.cpp.
// The "Files" section fixes the cast order: count in or locate the mic before choosing the Encore.
// Browser reference: packages/client/src/game/haloFx/dropFx.ts:10-39.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HaloCountIn.h"
#include "HaloDraw.h"
#include "HaloEncore.h"

namespace {
namespace HaloDrop {
constexpr float Cm = 100.f;
constexpr float MinimumRadius = 0.8f;
constexpr float LandingReach = 1.3f;
constexpr int32 Closing = 4;
constexpr int32 BarBeat = 0;
const FLinearColor Cobalt = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("2f5bff")));
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

FVector2D GroundMetres(const FVector& Point) {
  return FVector2D(Point.X, Point.Y) / Cm;
}

FVector WorldPoint(const FVector2D& Ground, float Height) {
  return FVector(Ground, Height) * Cm;
}

void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  HaloCountIn(Fx, Beat, TEXT("circle"), Beat.bUltimate);
  if (Beat.bUltimate) {
    CyberlaneHaloEncoreAnticipation(Fx, Beat);
    return;
  }

  const FVector2D Aim = GroundMetres(Beat.Aim);
  const float Radius = FMath::Max(MinimumRadius, Beat.Radius);
  const float Windup = Beat.Windup;

  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 0.5f * Radius;
  Spot.Hdr = 1.4f;
  HaloDraw::Spot(Fx, Windup + 0.3f, Aim, 1.15f * Radius, 6.f, Beat.Team, Spot);

  HaloDraw::FRingOpts Rings;
  Rings.Mode = Closing;
  Rings.Count = 2;
  Rings.Weight = 0.7f;
  Rings.Hdr = 0.85f;
  HaloDraw::GroundRings(Fx, Windup + 0.1f, Aim, Radius, Beat.Team, Rings);
  Fx.LightBurst(Beat.Now, WorldPoint(Aim, 0.8f), Cobalt, 2.4f * Cm, 0.9f, Windup + 0.12f, 0.8f * Windup, 2);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneFxBeat Cast = HaloAtMic(Beat, Beat.Now);
  if (Cast.bUltimate) {
    CyberlaneHaloEncorePeak(Fx, Cast);
    return;
  }

  const FVector2D Aim = GroundMetres(Cast.Aim);
  const float Radius = FMath::Max(MinimumRadius, Cast.Radius);
  const FLinearColor Team = Cast.Team;
  const HaloDraw::FAim Heading = HaloDraw::AimOf(Cast.Dir.X, Cast.Dir.Y);

  FCyberlaneBodyPush Push;
  Push.Dir = Heading.U;
  Push.Lift = 0.22f * Cm;
  Push.Tilt = 0.12f;
  Push.Slide = 0.06f * Cm;
  Push.Life = 0.38f;
  Push.Attack = 0.3f;
  Fx.Push(Cast.Source, Cast.Now, Push);
  Fx.Kick(Cast.Source, FVector2D(0, 1), 5.5f, 120.f);

  HaloDraw::FRingOpts Rim;
  Rim.Count = 4;
  Rim.From = 0.3f;
  Rim.GapAt = Heading.Yaw + 0.8f;
  Rim.Pool = 1.f;
  Rim.Hdr = 1.3f;
  Rim.H = 0.1f;
  HaloDraw::GroundRings(Fx, 0.6f, Aim, Radius, Team, Rim);

  Fx.Schedule(Cast.Now + 0.04, [Aim, Radius, Team, Yaw = Heading.Yaw](FCyberlaneFxRuntime& Runtime) {
    HaloDraw::FBarOpts Bars;
    Bars.Mode = BarBeat;
    Bars.Hdr = 1.2f;
    Bars.Yaw = Yaw;
    const float Height = FMath::Min(2.2f, 0.9f + 0.35f * Radius);
    HaloDraw::BarRing(Runtime, 0.95f, Aim, 0.97f * Radius, Height, Team, Bars);
  });

  const FVector2D Mic = GroundMetres(Cast.At);
  const bool bMicLanded = Cast.At.Z < 0.6f * Cm && FVector2D::Distance(Mic, Aim) < LandingReach;
  const FVector2D Strike = bMicLanded ? Mic : Aim;
  HaloDraw::FRingOpts Impact;
  Impact.Count = 2;
  Impact.From = 0.15f;
  Impact.Weight = 1.2f;
  Impact.Hdr = 1.4f;
  Impact.H = 0.11f;
  HaloDraw::GroundRings(Fx, 0.3f, Strike, 0.9f, Team, Impact);
  Fx.StarFlare(WorldPoint(Strike, 0.3f), Silver, 1.5f * Cm, 0.14f, 2.6f);
  HaloDraw::Glints(Fx, Strike, 0.2f, Team, 22, 8.5f, &FVector::UpVector, 1.3f, 1.2f);
  const int32 EmberCount = Fx.ScaledCount(8);
  Fx.Embers(WorldPoint(Aim, 0.f), 0.8f * Radius * Cm, Team, Silver, EmberCount, 0.9f, 0.3f * Cm);

  Fx.LightBurst(Cast.Now, WorldPoint(Aim, 0.7f), Cobalt, FMath::Max(3.f, 1.3f * Radius) * Cm, 2.2f, 0.5f, 0.015f, 4);
  Fx.Schedule(Cast.Now + 0.1, [Aim, Radius, Team](FCyberlaneFxRuntime& Runtime) {
    Runtime.LightBurst(Runtime.Clock(), WorldPoint(Aim, 0.4f), Team, FMath::Max(2.4f, Radius) * Cm, 1.0f, 0.7f, 0.05f, 2);
  });
}
}  // namespace HaloDrop
}  // namespace

CYBERLANE_REGISTER(Ability, HaloDrop) {
  Registry.Add(TEXT("halo.castCircleAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloDrop::Anticipation});
  Registry.Add(TEXT("halo.castCircleRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloDrop::Release});
}
