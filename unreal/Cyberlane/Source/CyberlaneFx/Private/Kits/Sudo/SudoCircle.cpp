// SUDO's circle Program: her tail arches over her head and comes down on the aim point; a cracked seal marks the
// exact radius, a tall open dome stands over it and spikes rise along its rim. The middle of the seal stays dark:
// targets stand there.
// docs/unreal/modules/fx/sudo.md, "SudoCircle.cpp". Browser reference: sudoFx/eSlamFx.ts:1-111.
// Fixed: the seal at the exact radius, dome sizes and growth, nine spikes with the tall ones at the back, the
// whip's length to the aim point, the hop. The team light of the release is drawn (Fx.md 9: the browser dropped it).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoCircle {
using namespace SudoDraw;

constexpr int32 RimSpikes = 9;
// The slam lands this long after the release: seal, dome, spikes and the team light start then.
constexpr double Landing = 0.06;

double RadiusOf(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(0.8, Beat.Radius / Metre);
}

// Key press to release: light gathers at her tail tip, and a ring closes on the aim point.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const double Radius = RadiusOf(Beat);
  Fx.StarFlare(Beat.At, CoreWhite(), Cm(0.8), Beat.Windup + 0.05f, 2.2f);

  // Lying flat on the road: the ring's thickness is fixed, its diameter closes onto the area.
  FCyberlaneFxMesh Closing = Piece(Pool::Spinners, Beat, Beat.Windup + 0.06f, AtHeight(Beat.Aim, 0.14), Size(1.25 * Radius, 0.5, 1.25 * Radius));
  Closing.Scale1 = Size(0.98 * Radius, 0.5, 0.98 * Radius);
  Closing.Spin = CyberlaneFxRot(5.0);
  Closing.P1 = static_cast<float>(Beat.Now * 2.5);
  Closing.Intensity = 1.1f;
  Closing.Ease = 2.f;
  Fx.Emit(Closing);

  Fx.LightBurst(Beat.Now, AtHeight(Beat.Aim, 0.8), Beat.Team, Cm(2.4), 0.9f, Beat.Windup + 0.12f, Beat.Windup * 0.8f, 2);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FAim Aim = AimOf(Beat.Dir);
  const double Radius = RadiusOf(Beat);
  const double Distance = FMath::Max(0.6, FVector::Dist2D(Beat.Aim, Beat.Origin) / Metre);

  // A short hop while the tail comes over, landing with the slam.
  Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.08, .Lift = 0.34, .Tilt = 0.14f, .Life = 0.4f, .Attack = 0.35f});
  Fx.Kick(Beat.Source, FVector2D(0.0, 1.0), 5.5f, 120.f);

  FCyberlaneFxMesh Whip = Piece(Pool::Whips, Beat, 0.5f, AtHeight(Beat.Origin, 0.0), Size(1.3, 1.05, Distance));
  Whip.Scale1 = Size(1.45, 1.15, Distance);
  Whip.Rot = CyberlaneFxRot(Aim.Yaw);
  Whip.P1 = 5.f;
  Whip.Intensity = 1.15f;
  Whip.Mode = Stroke::Slash;
  Whip.Ease = 3.f;
  Fx.Emit(Whip);

  FCyberlaneFxMesh Crater = SealOn(Beat, Seal::Crater, 1.3f, Beat.Aim, 0.095, 0.98 * Radius, 1.02 * Radius);
  Crater.Delay = Landing;
  Crater.Intensity = 1.05f;
  Fx.Emit(Crater);

  FCyberlaneFxMesh Dome = Piece(Pool::Domes, Beat, 0.6f, AtHeight(Beat.Aim, 0.04), Size(Radius, 1.2 * Radius, Radius));
  Dome.Delay = Landing;
  Dome.Scale1 = Size(1.5 * Radius, 2.4 * Radius, 1.5 * Radius);
  Dome.Spin = CyberlaneFxRot(-1.6);
  Dome.Mode = 0.f;
  Dome.Intensity = 1.35f;
  Dome.Ease = 3.f;
  Fx.Emit(Dome);

  // Spikes stand up along the rim, the tall ones at the back (map -y) where they cover nobody.
  FRandomStream& R = Fx.Random();
  for (int32 I = 0; I < RimSpikes; ++I) {
    const double A = static_cast<double>(I) / RimSpikes * UE_TWO_PI + 0.3;
    const double Back = 0.5 - 0.5 * FMath::Sin(A);
    const double Height = (1.4 + 2.6 * Back) * R.FRandRange(0.8f, 1.2f);
    FCyberlaneFxMesh Spike = Piece(Pool::Lances, Beat, 0.42f, AtHeight(Beat.Aim + Circ(A) * Cm(Radius * 1.02), 0.05), Size(0.42, 0.42, 0.5 * Height));
    Spike.Delay = Landing + I * 0.008;
    if (I % 3 == 0) Spike.Team = Apricot();
    Spike.Scale1 = Size(0.42, 0.42, Height);
    Spike.Rot = CyberlaneFxRot(A, -0.5 * UE_PI);
    Spike.Mode = 1.f;
    Spike.Intensity = 1.1f;
    Spike.Ease = 4.f;
    Fx.Emit(Spike);
  }

  TArray<FCyberlaneSparkSpec> Chips;
  const int32 Count = Fx.ScaledCount(10);
  Chips.Reserve(Count);
  for (int32 I = 0; I < Count; ++I) {
    const FVector Out = Circ(R.FRandRange(0.f, UE_TWO_PI));
    FCyberlaneSparkSpec Chip = Spark(ECyberlaneSpark::Diamond, AtHeight(Beat.Aim + Out * Cm(Radius), R.FRandRange(0.4f, 1.0f)), Velocity(Out * 1.5, R.FRandRange(3.f, 7.f)),
                                     I % 3 == 0 ? Apricot() : Beat.Team, R.FRandRange(0.1f, 0.18f), R.FRandRange(0.5f, 0.75f), 1.6f);
    Chip.Gravity = static_cast<float>(Cm(2.5));
    Chips.Add(Chip);
  }
  EmitSparks(Fx, Beat.Now, 0.08, MoveTemp(Chips));

  const FVector Centre = AtHeight(Beat.Aim, 0.0);
  const FLinearColor Team = Beat.Team;
  const int32 Embers = Fx.ScaledCount(8);
  Fx.Schedule(Beat.Now + 0.1, [Centre, Radius, Team, Embers](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(Centre, static_cast<float>(Cm(Radius)), Team, Apricot(), Embers, 1.0f, static_cast<float>(Cm(0.3)));
  });

  Fx.LightBurst(Beat.Now + Landing, AtHeight(Beat.Aim, 1.1), Beat.Team, Cm(2.6), 1.8f, 0.5f, 0.015f, 4);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 1.3), Apricot(), Cm(2.0), 1.0f, 0.4f, 0.015f, 2);
}
}  // namespace SudoCircle

CYBERLANE_REGISTER(Ability, SudoCircle) {
  Registry.Add(TEXT("sudo.castCircleAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoCircle::Anticipation});
  Registry.Add(TEXT("sudo.castCircleRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoCircle::Release});
}
