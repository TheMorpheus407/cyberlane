// MVP's basic attack: from an arabesque she fires a spinning toothed brass gear out of the music-box emitter on her
// right forearm; it leaves a dotted escapement trail and lands in a burst of clockwork. Up close she whips through
// a pirouette and the feather-plates of her tutu are the blade.
// docs/unreal/modules/fx/mvp.md, "MvpBasicAttack.cpp". Browser reference: mvpFx/basicAttackFx.ts:36-157.
// Fixed: the ratchet's speed rising with the wind-up, the combo's variants (every third shot the finisher), the
// pirouette's direction by combo step, plate counts and radii, the standing trail of a shot, hit-stop and pushes.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Mvp/MvpDraw.h"

namespace MvpBasicAttack {
using namespace CyberlaneMvp;

// Wind-up, every frame: a small gear ratchets tooth by tooth on the emitter, faster as the shot comes due.
void Prep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const float P = FMath::Clamp(Beat.Progress, 0.f, 1.f);
  const FVector2D M = Road(Beat.At);
  const double Mh = HeightOf(Beat.At);
  const int32 Held = Tag(EMvpHeld::Prep, Beat.Source);
  Gear(Fx, 0.09f, M, Mh, Beat.Team,
       {.Style = EMvpGearStyle::Ring, .Size = 0.3f - 0.06f * P, .Teeth = 10, .Speed = 10.f + 16.f * P, .bRatchet = true, .Tilt = Face, .Hdr = 1.f + 0.4f * P, .Tag = Held});
  HeldLight(Fx, Held, Brass, M, Mh, 1.8, 0.6f * P, 0.08f, 1);
}

// The pirouette's wind-up: she steps in so that she is furthest forward on the hit (pushPeakingIn(lead, 0.22)).
void Windup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (!Beat.bMelee) return;
  const float Rise = FMath::Max(0.02f, static_cast<float>(Beat.Until - Beat.Now));
  Push(Fx, Beat.Source, Beat.Now, AimOf(Beat.Dir).U, {.Slide = 0.24, .Lift = 0.05, .Tilt = 0.08f, .Life = Rise + 0.22f, .Attack = Rise / (Rise + 0.22f)});
}

// A shot leaves: the escapement lets go. Pins jump off the emitter, a wheel leaves along the aim on its dotted
// trail; the third shot of a row throws a larger wheel and rings a chime around her.
void RangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FMvpAim Aim = AimOf(Beat.Dir);
  const FVector2D O = Road(Beat.Origin), M = Road(Beat.At);
  const double Mh = HeightOf(Beat.At);
  const bool bFinisher = Beat.Combo % 3 == 2;
  const float Turn = Beat.Combo % 2 == 0 ? 1.f : -1.f;
  Push(Fx, Beat.Source, Beat.Now, -Aim.U, {.Slide = bFinisher ? 0.09 : 0.05, .Tilt = bFinisher ? 0.07f : 0.04f, .Life = 0.2f, .Attack = 0.25f});

  Gear(Fx, 0.24f, M, Mh, Beat.Team,
       {.Style = EMvpGearStyle::Pins, .Size = 0.26f, .Size1 = bFinisher ? 0.95f : 0.7f, .Teeth = 12, .Tilt = Face, .Hdr = 1.3f, .Ease = 3.2f});
  Gear(Fx, bFinisher ? 0.26f : 0.2f, M + 0.2 * Aim.U, Mh, Beat.Team,
       {.Style = EMvpGearStyle::Wheel,
        .Size = bFinisher ? 0.5f : 0.38f,
        .Teeth = bFinisher ? 14 : 10,
        .Speed = 46.f * Turn,
        .Tilt = 0.3f,
        .Yaw = Aim.Yaw,
        .Drift = 14.0 * Aim.U,
        .Hdr = 1.35f});
  Rack(Fx, 0.3f, M, Mh, Beat.Team,
       {.Style = EMvpRackStyle::Ticks, .Length = bFinisher ? 3.4f : 2.6f, .Width = 0.16f, .Count = bFinisher ? 9 : 7, .Yaw = Aim.Yaw, .Hdr = 1.2f});
  if (bFinisher) {
    Ring(Fx, 0.42f, O, 0.12, Beat.Team, {.Style = EMvpRingStyle::Chime, .Radius = 0.7f, .Radius1 = 1.9f, .Count = 24, .Hdr = 1.1f, .Ease = 3.0f});
  }

  Flare(Fx, M, Mh, Ivory, bFinisher ? 0.62f : 0.44f, 0.1f, 1.9f);
  CogChips(Fx, M, Mh, Aim.U, bFinisher ? 9 : 5, 4.2f, Beat.Team);
  Light(Fx, Beat.Now, Brass, M, Mh, 2.2, bFinisher ? 1.5f : 1.1f, 0.26f, 0.015f, 3);
}

// The pirouette: her tutu's plates sweep once around her at hip height in the direction she turns (the second hit
// of a row turns the other way), with a thin chime line outside them.
void MeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FMvpAim Aim = AimOf(Beat.Dir);
  const FVector2D O = Road(Beat.Origin);
  const float Turn = Beat.Combo % 2 == 1 ? -1.f : 1.f;
  if (!Beat.bStepped) Push(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.1, .Tilt = 0.06f, .Life = 0.24f, .Attack = 0.2f});
  const FVector2D C = O + 0.25 * Aim.U;

  Ring(Fx, 0.36f, C, 1.02, Beat.Team,
       {.Style = EMvpRingStyle::Plates,
        .Radius = 1.35f,
        .Radius1 = 1.95f,
        .Count = 16,
        .Share = 0.86f,
        .Wipe = EMvpRingWipe::Around,
        .Spin = 7.5f * Turn,
        .Tilt = 0.1f * Turn,
        .Yaw = Aim.Yaw + UE_PI + (Turn > 0.f ? 0.f : 0.3f * UE_PI),
        .Hdr = 1.25f,
        .Ease = 3.0f});
  Ring(Fx, 0.28f, C, 0.98, Beat.Team,
       {.Style = EMvpRingStyle::Chime, .Radius = 1.7f, .Radius1 = 2.3f, .Count = 32, .Share = 0.6f, .Wipe = EMvpRingWipe::Around, .Spin = 9.f * Turn, .Yaw = Aim.Yaw + UE_PI, .Hdr = 1.0f});

  const int32 Streaks = Fx.ScaledCount(8);
  for (int32 I = 0; I < Streaks; ++I) {
    const double A = Aim.Yaw + Turn * (I / 8.0) * 1.6 * UE_PI - 0.8 * UE_PI * Turn;
    Spark(Fx, ECyberlaneSpark::Streak, Around(C, A, 1.7), 1.0, FVector2D(5.0 * Turn * FMath::Cos(A), -5.0 * Turn * FMath::Sin(A)), 0.6, I % 3 == 0 ? Beat.Team : Brass,
          0.1f, 0.28f, 1.6f);
  }
  Light(Fx, Beat.Now, Brass, O + 0.7 * Aim.U, 1.05, 2.5, 1.4f, 0.36f, 0.015f, 3);
}

// Contact, on the server's hit: a wheel bursts open on the near side of the target and ratchets on, pins fly
// outward, and for a shot the escapement trail stands for a moment between her and the target.
void Hit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FMvpAim Aim = AimOf(Beat.Dir);
  // Her kit weighs a hit by combo step and reach, not by the contact's own rule (Fx.md 4).
  const bool bHeavy = Beat.bMelee || Beat.Combo % 3 == 2;
  const float K = bHeavy ? 1.2f : 1.0f;
  const FVector2D T = Road(Beat.At), S = Road(Beat.Origin);
  const double Th = HeightOf(Beat.At);
  const FVector2D P = T - 0.3 * Aim.U;

  if (!Beat.bMelee) {
    const double Dist = FVector2D::Distance(P, S);
    if (Dist > 1.6) {
      const FVector2D L = (P - S) / Dist;
      Rack(Fx, 0.34f, S + 0.8 * L, Th, Beat.Team,
           {.Style = EMvpRackStyle::Ticks,
            .Length = static_cast<float>(Dist - 0.9),
            .Width = 0.15f,
            .Count = FMath::RoundToInt32(2.6 * (Dist - 0.9)),
            .Yaw = YawOf(L),
            .Hdr = 1.15f});
    }
  }

  Gear(Fx, bHeavy ? 0.4f : 0.32f, P, Th, Beat.Team,
       {.Style = EMvpGearStyle::Wheel, .Size = 0.26f * K, .Size1 = 0.56f * K, .Teeth = bHeavy ? 14 : 10, .Speed = 9.f, .bRatchet = true, .Tilt = Face, .Hdr = 1.3f, .Ease = 3.4f});
  Gear(Fx, bHeavy ? 0.34f : 0.28f, P, Th, Beat.Team,
       {.Style = EMvpGearStyle::Pins, .Size = 0.4f * K, .Size1 = 0.95f * K, .Teeth = bHeavy ? 16 : 12, .Tilt = Face, .Hdr = 1.1f, .Ease = 3.0f});
  if (bHeavy) {
    Ring(Fx, 0.4f, T, 0.1, Beat.Team, {.Style = EMvpRingStyle::Rim, .Radius = 0.6f, .Radius1 = 1.25f, .Count = 18, .Spin = 2.2f, .Hdr = 1.0f, .Ease = 3.0f});
  }
  Flare(Fx, P, Th, Ivory, (Beat.bMelee ? 0.9f : 1.1f) * K, bHeavy ? 0.13f : 0.11f, 2.2f);
  CogChips(Fx, T, Th, Aim.U, bHeavy ? 16 : 10, bHeavy ? 8.5f : 7.f, Beat.Team);
  Embers(Fx, T, 1.0, Brass, Beat.Team, Fx.ScaledCount(bHeavy ? 5 : 3), 0.7f, 0.4);

  Light(Fx, Beat.Now, Brass, P, Th, bHeavy ? 3.0 : 2.6, bHeavy ? 1.9f : 1.6f, 0.34f, 0.015f, 4);
  Light(Fx, Beat.Now, Beat.Team, T + 0.5 * Aim.U, 0.4, 1.7, 0.9f, 0.26f, 0.015f, 3);

  Push(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = bHeavy ? 0.24 : 0.12, .Tilt = bHeavy ? 0.18f : 0.09f, .Life = bHeavy ? 0.3f : 0.22f, .Attack = 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, bHeavy ? 0.05f : 0.028f);
}
}  // namespace MvpBasicAttack

CYBERLANE_REGISTER(Ability, MvpBasicAttack) {
  static const FName Kit(TEXT("mvp"));
  Registry.Add(TEXT("mvp.basicPrep"), FCyberlaneAbilityEntry{Kit, &MvpBasicAttack::Prep});
  Registry.Add(TEXT("mvp.basicWindup"), FCyberlaneAbilityEntry{Kit, &MvpBasicAttack::Windup});
  Registry.Add(TEXT("mvp.basicRangedRelease"), FCyberlaneAbilityEntry{Kit, &MvpBasicAttack::RangedRelease});
  Registry.Add(TEXT("mvp.basicMeleeRelease"), FCyberlaneAbilityEntry{Kit, &MvpBasicAttack::MeleeRelease});
  Registry.Add(TEXT("mvp.basicHit"), FCyberlaneAbilityEntry{Kit, &MvpBasicAttack::Hit});
}
