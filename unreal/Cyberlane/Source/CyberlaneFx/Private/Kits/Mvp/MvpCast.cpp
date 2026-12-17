// MVP's Programs by delivery shape, each a piece of stage choreography:
//   line    a lance lunge: a toothed rack shoots out along the needle, pinions spin on it;
//   cone    a grand port-de-bras: the tutu's feather-plates fan open from the middle to both sides;
//   circle  a stage bow: a clock face lies on the road, its hand runs round, the hour strikes;
//   target  a curtsy that presents the emitter: a thread to the target, a wind-up key that locks beyond it.
// A cast with bUltimate plays the self cast's recipe (MvpStage.h) and nothing of its shape.
// docs/unreal/modules/fx/mvp.md, "MvpCast.cpp". Browser reference: mvpFx/castFx.ts:1-152, mvpKit.ts:34-51.
// Fixed: the rack's length and width from the cast, the pinions' places, the fan opening from the middle with
// 0.022 s per plate, the clock hand finishing its round on the release, the key's place beyond the target, the
// ultimate's reduced hit.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Mvp/MvpDraw.h"
#include "Kits/Mvp/MvpStage.h"

namespace MvpCast {
using namespace CyberlaneMvp;

// What every cast recipe reads of its beat, in the sheet's units.
struct FCast {
  FMvpAim Aim;
  FVector2D O, M, A;  // caster on the ground, muzzle, aim point
  double Mh = 0;      // the muzzle's height
  float W = 0;        // wind-up
  explicit FCast(const FCyberlaneFxBeat& Beat)
      : Aim(AimOf(Beat.Dir)), O(Road(Beat.Origin)), M(Road(Beat.At)), A(Road(Beat.Aim)), Mh(HeightOf(Beat.At)), W(Beat.Windup) {}
};

float ConeAngle(const FCyberlaneFxBeat& Beat) {
  return Beat.AngleDegrees > 0.f ? Beat.AngleDegrees : 60.f;
}

// The lunge: she is deepest on the release; a beaded thread shows the needle's way, a ring ratchets shut on the emitter.
void LineAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfAnticipation(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float W = C.W;
  Push(Fx, Beat.Source, Beat.Now, C.Aim.U, {.Slide = 0.34, .Tilt = 0.2f, .Life = W + 0.3f, .Attack = W / (W + 0.3f)});
  Rack(Fx, W + 0.1f, C.O + 0.6 * C.Aim.U, 0.1, Beat.Team,
       {.Style = EMvpRackStyle::Thread, .Length = static_cast<float>(FMath::Max(2.0, Metres(Beat.Length) - 0.6)), .Width = 0.07f, .Count = 14, .Yaw = C.Aim.Yaw, .Hdr = 0.9f});
  Gear(Fx, W + 0.06f, C.M, C.Mh, Beat.Team,
       {.Style = EMvpGearStyle::Ring, .Size = 0.36f, .Size1 = 0.26f, .Teeth = 12, .Speed = 30.f, .bRatchet = true, .Tilt = Face, .Hdr = 1.3f});
  Light(Fx, Beat.Now, Brass, C.M, C.Mh, 2.0, 1.0f, W + 0.1f, 0.03f, 2);
}

// The rack shoots out along the needle and lets go from its tail; two pinions spin on it, one after the other.
void LineRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfRelease(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const double Len = FMath::Max(3.0, Metres(Beat.Length));
  Rack(Fx, 0.46f, C.O + 0.7 * C.Aim.U, 1.08, Beat.Team,
       {.Style = EMvpRackStyle::Rack,
        .Length = static_cast<float>(Len - 0.7),
        .Width = static_cast<float>(FMath::Max(0.5, 0.95 * Metres(Beat.Width))),
        .Count = FMath::RoundToInt32(2.4 * Len),
        .Yaw = C.Aim.Yaw,
        .Hdr = 1.4f});
  struct FPinion {
    double Along;
    float Size, Turn;
  };
  for (const FPinion& Pinion : {FPinion{0.3, 0.46f, 1.f}, FPinion{0.62, 0.36f, -1.f}}) {
    Gear(Fx, 0.34f, C.O + Pinion.Along * Len * C.Aim.U, 1.3, Beat.Team,
         {.Style = EMvpGearStyle::Wheel, .Size = Pinion.Size, .Teeth = 10, .Speed = 60.f * Pinion.Turn, .Tilt = Face, .Hdr = 1.3f, .Delay = 0.14 * Pinion.Along});
  }
  Gear(Fx, 0.26f, C.M, C.Mh, Beat.Team, {.Style = EMvpGearStyle::Pins, .Size = 0.3f, .Size1 = 1.0f, .Teeth = 14, .Tilt = Face, .Hdr = 1.3f, .Ease = 3.2f});
  Flare(Fx, C.M, C.Mh, Ivory, 0.8f, 0.12f, 2.1f);
  CogChips(Fx, C.M, C.Mh, C.Aim.U, 12, 9.f, Beat.Team);
  Light(Fx, Beat.Now, Brass, C.O + 0.35 * Len * C.Aim.U, 1.1, 3.2, 1.8f, 0.4f, 0.015f, 4);
  Fx.Kick(Beat.Source, C.Aim.U, 3.6f, 100.f);
}

// Every frame a shot of hers is in flight: the gear itself, flat and spinning, and one tick shed behind it.
void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FMvpAim Aim = AimOf(Beat.Dir);
  const FVector2D Head = Road(Beat.At);
  const double H = HeightOf(Beat.At);
  const int32 Held = Tag(EMvpHeld::Shot, Beat.Id);
  Gear(Fx, 0.07f, Head, H, Beat.Team,
       {.Style = EMvpGearStyle::Wheel, .Size = 0.42f, .Teeth = 10, .Speed = 50.f, .Tilt = 0.34f, .Yaw = Aim.Yaw, .Hdr = 1.35f, .Tag = Held});
  if (Beat.bShed) {
    Rack(Fx, 0.3f, Head - 0.55 * Aim.U, H, Beat.Team, {.Style = EMvpRackStyle::Ticks, .Length = 0.34f, .Width = 0.15f, .Count = 1, .Yaw = Aim.Yaw, .Hdr = 1.1f});
  }
  HeldLight(Fx, Held, Brass, Head, H, 1.9, 0.8f, 0.08f, 2);
}

// The fan's plate angles about the aim: an odd number of at least five, evenly from -half to +half.
TArray<double, TInlineAllocator<16>> FanAngles(float AngleDegrees) {
  const double Half = AngleDegrees * UE_PI / 360.0;
  const int32 Count = FMath::Max(5, FMath::RoundToInt32(13.0 * Half) | 1);
  TArray<double, TInlineAllocator<16>> Angles;
  for (int32 I = 0; I < Count; ++I) Angles.Add(-Half + 2.0 * Half * I / (Count - 1));
  return Angles;
}

// Port-de-bras: a chime line opens from the middle along the arc the fan will reach.
void ConeAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfAnticipation(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float W = C.W;
  const float R = static_cast<float>(FMath::Max(2.5, Metres(Beat.Radius)));
  Ring(Fx, W + 0.12f, C.O, 0.1, Beat.Team,
       {.Style = EMvpRingStyle::Chime, .Radius = R, .Count = 60, .Share = ConeAngle(Beat) / 360.f, .Wipe = EMvpRingWipe::Open, .Yaw = C.Aim.Yaw, .Hdr = 0.95f});
  Push(Fx, Beat.Source, Beat.Now, C.Aim.U, {.Lift = 0.06, .Tilt = -0.06f, .Life = W + 0.25f, .Attack = W / (W + 0.25f)});
}

// The tutu's feather-plates fan open: the middle plate first, the outermost last, brass and navy in turn.
void ConeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfRelease(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float R = static_cast<float>(FMath::Max(2.5, Metres(Beat.Radius)));
  const auto Angles = FanAngles(ConeAngle(Beat));
  const double Mid = (Angles.Num() - 1) / 2.0;
  for (int32 I = 0; I < Angles.Num(); ++I) {
    const float Order = static_cast<float>(FMath::Abs(I - Mid));
    Rack(Fx, 0.44f - 0.015f * Order, C.O + 0.35 * C.Aim.U, 1.0 - 0.03 * Order, Beat.Team,
         {.Style = EMvpRackStyle::Plate,
          .Length = R * (0.96f - 0.025f * Order),
          .Width = 0.13f * R,
          .bNavy = I % 2 == 1,
          .Tilt = -0.05f,
          .Yaw = C.Aim.Yaw + static_cast<float>(Angles[I]),
          .Hdr = 1.1f,
          .Delay = 0.022 * Order});
  }
  Ring(Fx, 0.44f, C.O, 0.95, Beat.Team,
       {.Style = EMvpRingStyle::Plates, .Radius = 0.9f * R, .Radius1 = 1.04f * R, .Count = 28, .Share = ConeAngle(Beat) / 360.f, .Wipe = EMvpRingWipe::Open, .Yaw = C.Aim.Yaw, .Hdr = 1.2f});
  FRandomStream& Random = Fx.Random();
  const int32 Sparks = Fx.ScaledCount(12);
  for (int32 I = 0; I < Sparks; ++I) {
    const double A = C.Aim.Yaw + Angles[I % Angles.Num()] + (Random.FRand() - 0.5) * 0.1;
    Spark(Fx, ECyberlaneSpark::Diamond, Around(C.O, A, 0.9 * R), 1.0, 3.5 * FVector2D(FMath::Sin(A), FMath::Cos(A)), 1.0 + Random.FRand(),
          I % 4 == 0 ? Beat.Team : Brass, 0.11f, 0.34f, 1.6f);
  }
  Light(Fx, Beat.Now, Brass, C.O + 0.55 * R * C.Aim.U, 1.0, 0.9 * R, 1.7f, 0.4f, 0.02f, 4);
  Fx.Kick(Beat.Source, C.Aim.U, 3.0f, 90.f);
}

// The bow: her top tips toward the place; a clock face lies on the road there and its hand runs once round, to
// arrive on the release.
void CircleAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfAnticipation(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float W = C.W;
  const float R = static_cast<float>(FMath::Max(1.2, Metres(Beat.Radius)));
  Push(Fx, Beat.Source, Beat.Now, C.Aim.U, {.Lift = -0.02, .Tilt = 0.24f, .Life = W + 0.34f, .Attack = W / (W + 0.34f)});
  Seal(Fx, W + 0.5f, C.A, 0.09, Beat.Team,
       {.Style = EMvpSealStyle::Dial, .Size = R, .Count = W / (W + 0.5f), .Speed = 2.f * UE_PI, .bGround = true, .Hdr = 1.1f, .Phase = C.Aim.Yaw});
}

// The hour strikes: a gear's rim runs out to the area's edge, two chimes rise, twelve sparks leap from the dial.
void CircleRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfRelease(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float R = static_cast<float>(FMath::Max(1.2, Metres(Beat.Radius)));
  Ring(Fx, 0.46f, C.A, 0.11, Beat.Team, {.Style = EMvpRingStyle::Rim, .Radius = 0.55f * R, .Radius1 = 1.06f * R, .Count = 24, .Spin = 1.6f, .Hdr = 1.05f, .Ease = 3.2f});
  struct FChime {
    double Delay;
    float Rise;
  };
  for (const FChime& Chime : {FChime{0.0, 2.4f}, FChime{0.09, 1.7f}}) {
    Ring(Fx, 0.5f, C.A, 0.2, Beat.Team,
         {.Style = EMvpRingStyle::Chime, .Radius = 0.8f * R, .Radius1 = 0.95f * R, .Count = 12, .Rise = Chime.Rise, .Hdr = 1.15f, .Delay = Chime.Delay});
  }
  FRandomStream& Random = Fx.Random();
  for (int32 I = 0; I < 12; ++I) {
    const double A = 2.0 * UE_PI * I / 12.0;
    Spark(Fx, I % 3 == 0 ? ECyberlaneSpark::Diamond : ECyberlaneSpark::Streak, Around(C.A, A, 0.8 * R), 0.15, 0.8 * FVector2D(FMath::Sin(A), FMath::Cos(A)),
          4.5 + 2.5 * Random.FRand(), I % 4 == 0 ? Beat.Team : Brass, 0.11f, 0.42f, 1.7f);
  }
  Flare(Fx, C.A, 0.5, Ivory, 1.2f, 0.14f, 2.2f);
  Embers(Fx, C.A, 0.8 * R, Brass, Beat.Team, Fx.ScaledCount(8), 0.9f, 0.2);
  Light(Fx, Beat.Now, Brass, C.A, 0.7, 1.9 * R, 2.0f, 0.45f, 0.015f, 4);
  Fx.Kick(Beat.Source, FVector2D(0.0, 1.0), 3.4f, 110.f);
}

// The curtsy: a dip, no step. A thread runs from the emitter to the target, a rim closes on it, the key ratchets
// beyond it.
void TargetAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfAnticipation(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  const float W = C.W;
  const double Dist = FVector2D::Distance(C.A, C.M);
  Push(Fx, Beat.Source, Beat.Now, C.Aim.U, {.Lift = -0.08, .Tilt = 0.1f, .Life = W + 0.3f, .Attack = W / (W + 0.3f)});
  Rack(Fx, W + 0.2f, C.M, C.Mh, Beat.Team,
       {.Style = EMvpRackStyle::Thread,
        .Length = static_cast<float>(FMath::Max(0.5, Dist)),
        .Width = 0.08f,
        .Count = FMath::Max(4, FMath::RoundToInt32(2.0 * Dist)),
        .Yaw = YawOf(C.A - C.M),
        .Hdr = 1.1f});
  Ring(Fx, W + 0.2f, C.A, 0.1, Beat.Team, {.Style = EMvpRingStyle::Rim, .Radius = 1.5f, .Radius1 = 1.0f, .Count = 16, .Spin = -3.0f, .Hdr = 1.1f});
  Seal(Fx, W + 0.2f, C.A + 1.0 * C.Aim.U, 1.45, Beat.Team, {.Style = EMvpSealStyle::Key, .Size = 0.5f, .Speed = 14.f, .Tilt = HeldUp, .Hdr = 1.2f});
}

// The key locks: it stands an eighth turned and settles, the rim snaps shut.
void TargetRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfRelease(Fx, Beat);
    return;
  }
  const FCast C(Beat);
  Seal(Fx, 0.42f, C.A + 1.0 * C.Aim.U, 1.45, Beat.Team,
       {.Style = EMvpSealStyle::Key, .Size = 0.62f, .Size1 = 0.5f, .Tilt = HeldUp, .Hdr = 1.4f, .Ease = 3.0f, .Phase = UE_PI / 4.f});
  Ring(Fx, 0.36f, C.A, 0.1, Beat.Team, {.Style = EMvpRingStyle::Rim, .Radius = 1.0f, .Radius1 = 0.82f, .Count = 16, .Hdr = 1.5f, .Ease = 4.0f});
  Flare(Fx, C.A, 1.2, Ivory, 1.0f, 0.12f, 2.2f);
  Light(Fx, Beat.Now, Brass, C.A, 1.2, 2.8, 1.8f, 0.36f, 0.015f, 4);
  Fx.Kick(Beat.Source, C.Aim.U, 3.2f, 100.f);
}

// Per-target contact of any Program: a wheel opens on the target and ratchets on. The ultimate strikes everyone
// around her at once, so there each target gets the wheel alone: no pins, few chips, a small light.
void ProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D U = AimOf(Beat.Dir).U, T = Road(Beat.At);
  const double Th = HeightOf(Beat.At);
  const bool bUltimate = Beat.bUltimate;
  const float K = bUltimate ? 1.3f : 1.05f;
  Gear(Fx, 0.38f, T - 0.25 * U, Th, Beat.Team,
       {.Style = EMvpGearStyle::Wheel, .Size = 0.28f * K, .Size1 = 0.58f * K, .Teeth = bUltimate ? 16 : 12, .Speed = 10.f, .bRatchet = true, .Tilt = Face, .Hdr = 1.3f, .Ease = 3.4f});
  if (!bUltimate) {
    Gear(Fx, 0.32f, T, Th, Beat.Team, {.Style = EMvpGearStyle::Pins, .Size = 0.42f, .Size1 = 0.95f, .Teeth = 14, .Tilt = Face, .Hdr = 1.05f, .Ease = 3.0f});
  }
  Flare(Fx, T - 0.25 * U, Th, Ivory, bUltimate ? 0.7f : 1.2f, 0.13f, 2.1f);
  CogChips(Fx, T, Th, U, bUltimate ? 5 : 12, 8.5f, Beat.Team);
  Light(Fx, Beat.Now, Brass, T, Th, bUltimate ? 1.8 : 3.0, bUltimate ? 0.9f : 1.8f, 0.3f, 0.015f, bUltimate ? 2 : 4);
  Push(Fx, Beat.Target, Beat.Now, U, {.Slide = bUltimate ? 0.3 : 0.2, .Tilt = 0.16f, .Life = 0.3f, .Attack = 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, bUltimate ? 0.055f : 0.044f);
}
}  // namespace MvpCast

CYBERLANE_REGISTER(Ability, MvpCast) {
  static const FName Kit(TEXT("mvp"));
  Registry.Add(TEXT("mvp.castLineAnticipation"), FCyberlaneAbilityEntry{Kit, &MvpCast::LineAnticipation});
  Registry.Add(TEXT("mvp.castLineRelease"), FCyberlaneAbilityEntry{Kit, &MvpCast::LineRelease});
  Registry.Add(TEXT("mvp.castConeAnticipation"), FCyberlaneAbilityEntry{Kit, &MvpCast::ConeAnticipation});
  Registry.Add(TEXT("mvp.castConeRelease"), FCyberlaneAbilityEntry{Kit, &MvpCast::ConeRelease});
  Registry.Add(TEXT("mvp.castCircleAnticipation"), FCyberlaneAbilityEntry{Kit, &MvpCast::CircleAnticipation});
  Registry.Add(TEXT("mvp.castCircleRelease"), FCyberlaneAbilityEntry{Kit, &MvpCast::CircleRelease});
  Registry.Add(TEXT("mvp.castTargetAnticipation"), FCyberlaneAbilityEntry{Kit, &MvpCast::TargetAnticipation});
  Registry.Add(TEXT("mvp.castTargetRelease"), FCyberlaneAbilityEntry{Kit, &MvpCast::TargetRelease});
  Registry.Add(TEXT("mvp.projectile"), FCyberlaneAbilityEntry{Kit, &MvpCast::Projectile});
  Registry.Add(TEXT("mvp.programHit"), FCyberlaneAbilityEntry{Kit, &MvpCast::ProgramHit});
}
