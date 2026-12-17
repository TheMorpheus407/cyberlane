// HALO's line cast and projectile, from docs/unreal/modules/fx/halo.md, "HaloLine.cpp".
// The cast order in "Files" puts the count-in or mic adjustment before the Encore branch.
// Browser reference: packages/client/src/game/haloFx/lineFx.ts:9-47.
#include "HaloCountIn.h"
#include "HaloDraw.h"
#include "HaloEncore.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr float Cm = 100.f;
constexpr float ShotHeight = 1.12f;
constexpr int32 WaveHeld = 2;
constexpr int32 WavePluck = 1;
constexpr int32 RingHeld = 1;
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

FVector2D Ground(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

float LaneLength(const FCyberlaneFxBeat& Beat) {
  const float Length = Beat.Length > 0.2f ? Beat.Length : static_cast<float>(FVector::Dist2D(Beat.Origin, Beat.Aim) / Cm);
  return FMath::Max(3.f, Length);
}

void PushCaster(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Dir, float Slide, float Tilt, float Life, float Attack) {
  FCyberlaneBodyPush Push;
  Push.Dir = Dir;
  Push.Slide = Slide * Cm;
  Push.Tilt = Tilt;
  Push.Life = Life;
  Push.Attack = Attack;
  Fx.Push(Beat.Source, Beat.Now, Push);
}

void CastLineAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  HaloCountIn(Fx, Beat, TEXT("line"), Beat.bUltimate);
  if (Beat.bUltimate) {
    CyberlaneHaloEncoreAnticipation(Fx, Beat);
    return;
  }

  const HaloDraw::FAim Aim = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const float Life = Beat.Windup + 0.14f;
  PushCaster(Fx, Beat, -Aim.U, 0.05f, 0.08f, Beat.Windup + 0.08f, 0.85f);

  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 0.85f;
  Spot.Hdr = 1.4f;
  HaloDraw::Spot(Fx, Life + 0.2f, Ground(Beat.Origin), 1.25f, 5.2f, Beat.Team, Spot);

  HaloDraw::FWaveOpts Wave;
  Wave.Mode = WaveHeld;
  Wave.PerMetre = 0.9f;
  Wave.Amp = 0.3f;
  Wave.Overtone = 0;
  Wave.Hdr = 0.75f;
  HaloDraw::Wave(Fx, Life, Ground(Beat.At), ShotHeight, Aim.Yaw, LaneLength(Beat) - 0.6f, FMath::Max(0.5f, 0.9f * Beat.Width), Beat.Team, Wave);
}

void CastLineRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Incoming) {
  const FCyberlaneFxBeat Beat = HaloAtMic(Incoming, Incoming.Now);
  if (Beat.bUltimate) {
    CyberlaneHaloEncorePeak(Fx, Beat);
    return;
  }

  const HaloDraw::FAim Aim = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const float Length = LaneLength(Beat);
  const FVector2D Origin = Ground(Beat.Origin);
  const FLinearColor Team = Beat.Team;
  PushCaster(Fx, Beat, Aim.U, 0.26f, 0.2f, 0.38f, 0.2f);
  Fx.Kick(Beat.Source, Aim.U, 5, 110);

  HaloDraw::FWaveOpts Wave;
  Wave.Mode = WavePluck;
  Wave.PerMetre = 0.55f;
  Wave.Hdr = 1.35f;
  HaloDraw::Wave(Fx, 0.42f, Ground(Beat.At), ShotHeight, Aim.Yaw, Length - 0.5f, FMath::Max(1.0f, 1.5f * Beat.Width), Team, Wave);

  struct FRingStep {
    float Share, Radius;
  };
  // Each successive pair opens farther down the lane with a smaller radius.
  constexpr FRingStep Steps[] = {{0.22f, 1.05f}, {0.50f, 0.91f}, {0.78f, 0.77f}};
  for (int32 Index = 0; Index < UE_ARRAY_COUNT(Steps); ++Index) {
    const FVector2D Centre = Origin + Aim.U * (Length * Steps[Index].Share);
    const float Radius = Steps[Index].Radius;
    Fx.Schedule(Beat.Now + 0.05 * Index, [Centre, Radius, Index, Yaw = Aim.Yaw, Team](FCyberlaneFxRuntime& Runtime) {
      HaloDraw::FRingOpts Rings;
      Rings.Count = 2;
      Rings.From = 0.3f;
      Rings.GapAt = Index == 1 ? 1.4f : -0.8f;
      HaloDraw::StandingRings(Runtime, 0.34f, Centre, ShotHeight, Yaw, Radius, Team, Rings);
    });
  }

  Fx.StarFlare(Beat.At, Silver, 1.1f * Cm, 0.12f, 2.4f);
  const FVector GlintDir(Aim.U, 0.2f);
  HaloDraw::Glints(Fx, Ground(Beat.At), Beat.At.Z / Cm, Team, 14, 9, &GlintDir, 0.45f, 1);

  const FVector CobaltAt = FVector(Origin + Aim.U * 1.4f, 1.1f) * Cm;
  Fx.LightBurst(Beat.Now, CobaltAt, Beat.Accent, 2.8f * Cm, 1.7f, 0.32f, 0.015f, 3);
  const FVector TeamAt = FVector(Origin + Aim.U * (0.6f * Length), 0.9f) * Cm;
  Fx.Schedule(Beat.Now + 0.06,
              [TeamAt, Team](FCyberlaneFxRuntime& Runtime) { Runtime.LightBurst(Runtime.Clock(), TeamAt, Team, 2.4f * Cm, 1.2f, 0.3f, 0.02f, 2); });
}

void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Head = Ground(Beat.At);
  const float Height = Beat.At.Z / Cm;
  const HaloDraw::FAim Aim = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const float Length = FMath::Clamp(FVector::Dist2D(Beat.Origin, Beat.At) / Cm + 0.3, 0.4, 4.5);

  HaloDraw::FWaveOpts Wave;
  Wave.Mode = WaveHeld;
  Wave.PerMetre = 1.0f;
  Wave.Amp = 0.7f;
  Wave.Hdr = 1.2f;
  Wave.Tag = 2000 + Beat.Id;
  HaloDraw::Wave(Fx, 0.1f, Head - Aim.U * Length, Height, Aim.Yaw, Length, 0.7f, Beat.Team, Wave);

  HaloDraw::FRingOpts Rings;
  Rings.Mode = RingHeld;
  Rings.Count = 2;
  Rings.Weight = 0.9f;
  Rings.Tag = 2200 + Beat.Id;
  HaloDraw::StandingRings(Fx, 0.1f, Head, Height, Aim.Yaw, 0.5f, Beat.Team, Rings);
  Fx.LightHold(Wave.Tag, Beat.At, Beat.Accent, 2.4f * Cm, 1.4f, 0.09f, 2);

  if (Beat.bShed) {
    const FVector GlintDir(-Aim.U, 0.3f);
    HaloDraw::Glints(Fx, Head - Aim.U * 0.4f, Height, Beat.Team, 1, 2.5f, &GlintDir, 0.9f, 0.7f);
  }
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloLine) {
  Registry.Add(TEXT("halo.castLineAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), &CastLineAnticipation});
  Registry.Add(TEXT("halo.castLineRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &CastLineRelease});
  Registry.Add(TEXT("halo.projectile"), FCyberlaneAbilityEntry{TEXT("halo"), &Projectile});
}
