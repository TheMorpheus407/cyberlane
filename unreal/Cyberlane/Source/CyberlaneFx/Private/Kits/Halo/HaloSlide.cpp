// HALO's move anticipation, release and dash, from docs/unreal/modules/fx/halo.md, "HaloSlide.cpp".
// Cast routing follows "Files" in the same sheet: count-in before anticipation, mic placement before release.
// Browser reference: packages/client/src/game/haloFx/slideFx.ts:10-37.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HaloCountIn.h"
#include "HaloDraw.h"
#include "HaloEncore.h"

namespace {
constexpr double Cm = 100.0;
constexpr float LaunchHold = 0.5f;
constexpr float FloorHeight = 0.1f;
constexpr int32 PulseMode = 0;

FVector2D GroundMetres(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

FVector WorldAt(const FVector2D& Ground, float Height) {
  return FVector(Ground, Height) * Cm;
}

void CastMoveAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  HaloCountIn(Fx, Beat, TEXT("move"), Beat.bUltimate);
  if (Beat.bUltimate) {
    CyberlaneHaloEncoreAnticipation(Fx, Beat);
    return;
  }

  const float Life = Beat.Windup + LaunchHold;
  const FVector2D Origin = GroundMetres(Beat.Origin);
  const FVector2D U(Beat.Dir.X, Beat.Dir.Y);
  FCyberlaneBodyPush Push;
  Push.Dir = -U;
  Push.Tilt = 0.24f;
  Push.Life = 0.36f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Source, Beat.Now + Beat.Windup, Push);
  Fx.Kick(Beat.Source, U, 3.5f, 100.f);
  Fx.Ghost(Beat.Source, Beat.Team, Beat.Accent, Life, 1.4f);

  HaloDraw::FRingOpts Rings;
  Rings.Count = 2;
  Rings.From = 0.4f;
  Rings.Weight = 0.8f;
  HaloDraw::GroundRings(Fx, 0.7f * Life, Origin, 1.3f, Beat.Team, Rings);
  Fx.LightBurst(Beat.Now, WorldAt(Origin, 0.8f), Beat.Accent, 2.4f * Cm, 1.5f, Life, 0.015f, 4);
}

void CastMoveRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneFxBeat Cast = HaloAtMic(Beat, Beat.Now);
  if (Cast.bUltimate) {
    CyberlaneHaloEncorePeak(Fx, Cast);
    return;
  }

  const FVector2D Origin = GroundMetres(Cast.Origin);
  const HaloDraw::FAim Aim = HaloDraw::AimOf(Cast.Dir.X, Cast.Dir.Y);
  const float DashLength = Cast.DashLength / Cm;
  const FVector2D End = Origin + Aim.U * DashLength;
  Fx.Ghost(Cast.Source, Cast.Accent, Cast.Team, 0.34f, 1.2f);

  HaloDraw::FWaveOpts Wave;
  Wave.Mode = PulseMode;
  Wave.PerMetre = 0.7f;
  Wave.Amp = 0.7f;
  Wave.Packet = 0.9f;
  Wave.Hdr = 1.2f;
  HaloDraw::Wave(Fx, LaunchHold, Origin, FloorHeight, Aim.Yaw, DashLength, 1.1f, Cast.Team, Wave);

  const double Arrival = Cast.Now + 0.08;
  Fx.Schedule(Arrival, [End, Yaw = Aim.Yaw, Team = Cast.Team, Arrival](FCyberlaneFxRuntime& Runtime) {
    HaloDraw::FRingOpts Rings;
    Rings.Count = 3;
    Rings.From = 0.3f;
    Rings.GapAt = Yaw + UE_PI;
    HaloDraw::GroundRings(Runtime, 0.46f, End, 1.5f, Team, Rings);
    Runtime.LightBurst(Arrival, WorldAt(End, 0.7f), Team, 2.2f * Cm, 1.2f, 0.4f, 0.03f, 3);
  });
}

void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Ground = GroundMetres(Beat.At);
  Fx.LightHold(3000 + Beat.Source, WorldAt(Ground, 0.4f), Beat.Accent, 2.2f * Cm, 1.3f, 0.09f, 2);
  if (Beat.bEmit) {
    const FVector2D Back(-Beat.Dir.X, -Beat.Dir.Y);
    const FVector Direction(Back, 0.5f);
    HaloDraw::Glints(Fx, Ground + Back * 0.3f, 0.12f, Beat.Team, 2, 3.5f, &Direction, 0.7f, 0.7f);
  }
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloSlide) {
  Registry.Add(TEXT("halo.castMoveAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), &CastMoveAnticipation});
  Registry.Add(TEXT("halo.castMoveRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &CastMoveRelease});
  Registry.Add(TEXT("halo.dash"), FCyberlaneAbilityEntry{TEXT("halo"), &Dash});
}
