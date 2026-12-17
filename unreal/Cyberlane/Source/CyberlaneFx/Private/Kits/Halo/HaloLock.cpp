// HALO's target lock, from docs/unreal/modules/fx/halo.md, section "HaloLock.cpp".
// The "Files" section sets the cast order: count in or move to the mic before branching to Encore.
// Browser reference: packages/client/src/game/haloFx/lockFx.ts:10-43.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HaloCountIn.h"
#include "HaloDraw.h"
#include "HaloEncore.h"

namespace {
constexpr double LockCm = 100.0;
constexpr float TargetHeight = 1.15f;
constexpr float LockTilt = 0.21f;

FVector2D GroundMetres(const FVector& World) {
  return FVector2D(World.X, World.Y) / LockCm;
}

void HaloLockAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  HaloCountIn(Fx, Beat, TEXT("target"), Beat.bUltimate);
  if (Beat.bUltimate) {
    CyberlaneHaloEncoreAnticipation(Fx, Beat);
    return;
  }

  const FVector2D Aim = GroundMetres(Beat.Aim);
  const float Life = Beat.Windup + 0.25f;
  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 0.8f;
  Spot.Hdr = 1.4f;
  HaloDraw::Spot(Fx, Life, Aim, 1.5f, 5.6f, Beat.Team, Spot);

  HaloDraw::FRingOpts Focus;
  Focus.Mode = 4;  // Closing.
  Focus.Count = 3;
  Focus.Weight = 0.8f;
  Focus.GapAt = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y).Yaw;
  HaloDraw::GroundRings(Fx, Beat.Windup + 0.08f, Aim, 1.5f, Beat.Team, Focus);

  FCyberlaneFxMesh Brackets;
  Brackets.Pool = TEXT("shared:cornerBrackets");
  Brackets.Life = Life;
  Brackets.At = FVector(Aim, TargetHeight) * LockCm;
  // Sheet axes are right/up/forward. Unreal uses right/forward/up here.
  Brackets.Scale0 = FVector(1.25, 1, 1.25) * LockCm;
  Brackets.Scale1 = FVector(0.82, 1, 0.82) * LockCm;
  Brackets.Ease = 3;
  constexpr float Rx = -0.5f;
  const FQuat Pitch(FVector::XAxisVector, -Rx);
  const FQuat Bank(FVector::YAxisVector, -LockTilt);
  Brackets.Rot = (Pitch * Bank).Rotator();
  Brackets.P1 = 0;
  Brackets.Intensity = 1.05f;
  Brackets.Team = Beat.Team;
  Brackets.Accent = Beat.Accent;  // HALO's kit cobalt.
  Fx.Emit(Brackets);

  Fx.LightBurst(Beat.Now, FVector(Aim, 1.0) * LockCm, Beat.Accent, 2.2f * LockCm, 1.0f, Life, 0.8f * Beat.Windup, 2);
}

void HaloLockRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneFxBeat Cast = HaloAtMic(Beat, Beat.Now);
  if (Cast.bUltimate) {
    CyberlaneHaloEncorePeak(Fx, Cast);
    return;
  }

  const FVector2D Aim = GroundMetres(Cast.Aim);
  const FVector2D Muzzle = GroundMetres(Cast.At);
  const FVector2D Delta = Aim - Muzzle;
  const double Distance = Delta.Size();
  const HaloDraw::FAim Line = HaloDraw::AimOf(Delta.X, Delta.Y);
  const FVector2D CastDir(Cast.Dir.X, Cast.Dir.Y);

  FCyberlaneBodyPush Push;
  Push.Dir = -CastDir;
  Push.Slide = 0.08f * LockCm;
  Push.Tilt = 0.06f;
  Push.Life = 0.26f;
  Push.Attack = 0.25f;
  Fx.Push(Cast.Source, Cast.Now, Push);
  Fx.Kick(Cast.Source, CastDir, 4.2f, 100);

  if (Distance > 1.2) {
    HaloDraw::FWaveOpts Wave;
    Wave.Mode = 1;  // Pluck.
    Wave.PerMetre = 0.8f;
    Wave.Hdr = 1.3f;
    HaloDraw::Wave(Fx, 0.34f, Muzzle, Cast.At.Z / LockCm, Line.Yaw, Distance - 0.4, 0.6f, Cast.Team, Wave);
  }

  HaloDraw::FRingOpts Standing;
  Standing.Count = 3;
  Standing.From = 0.2f;
  Standing.GapAt = 1.1f;
  HaloDraw::StandingRings(Fx, 0.34f, Aim - 0.3 * Line.U, TargetHeight, Line.Yaw, 1.1f, Cast.Team, Standing);

  HaloDraw::FRingOpts Ground;
  Ground.Count = 2;
  Ground.From = 0.5f;
  Ground.Pool = 0.8f;
  HaloDraw::GroundRings(Fx, 0.4f, Aim, 1.3f, Cast.Team, Ground);

  const FVector Target(Aim, TargetHeight);
  const FVector WorldTarget = Target * LockCm;
  static const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));
  Fx.StarFlare(WorldTarget, Silver, 1.2f * LockCm, 0.12f, 2.4f);
  const FVector Spray(Line.U, 0.3);
  HaloDraw::Glints(Fx, Aim, TargetHeight, Cast.Team, 14, 8, &Spray, 0.9f, 1);
  Fx.LightBurst(Cast.Now, WorldTarget, Cast.Accent, 2.8f * LockCm, 1.8f, 0.34f, 0.015f, 4);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloLock) {
  Registry.Add(TEXT("halo.castTargetAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloLockAnticipation});
  Registry.Add(TEXT("halo.castTargetRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloLockRelease});
}
