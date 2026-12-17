// What happens to MVP and what she does to others, beyond the hit itself:
//   take hit  porcelain cracks and is mended with gold in the same instant, on the side the hit came from;
//   kill      "That feature is now live.": MAINSPRING's key is stamped where the rival fell and turns one notch;
//   death     "This is a known issue.": the mainspring runs down across the road, her cogs roll away from her.
// docs/unreal/modules/fx/mvp.md, "MvpReactions.cpp". Browser reference: mvpFx/reactionFx.ts:1-56.
// Fixed: the cracked plate beside her toward the attacker, the key stamped on the road, five cogs rolling away,
// the dim spring.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Mvp/MvpDraw.h"

namespace MvpReactions {
using namespace CyberlaneMvp;

// The plate stands beside her, toward the attacker, so that her body and bar stay clear. Its glow is the attacker's.
void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D U = AimOf(Beat.Dir).U;
  const FVector2D P = Road(Beat.At) - 0.55 * U;
  const double Sh = HeightOf(Beat.At);
  const bool bHeavy = Beat.bHeavy;
  Seal(Fx, bHeavy ? 0.42f : 0.32f, P, Sh + 0.1, Beat.Team,
       {.Style = EMvpSealStyle::Cracks,
        .Size = bHeavy ? 0.62f : 0.46f,
        .Tilt = HeldUp,
        .Hdr = bHeavy ? 1.6f : 1.35f,
        .Phase = static_cast<float>(FMath::Fmod(1.7 * Beat.Target + 3.0 * Beat.Now, 9.0))});
  CogChips(Fx, P, Sh, U, bHeavy ? 7 : 4, 4.5f, Kintsugi);
  if (bHeavy) Light(Fx, Beat.Now, Kintsugi, P, Sh, 2.0, 1.1f, 0.26f, 0.015f, 2);
}

// MAINSPRING's key is stamped on the road where the rival fell and turns, a rim around it, one chime rising.
void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D V = Road(Beat.At);
  Seal(Fx, 1.5f, V, 0.095, Beat.Team, {.Style = EMvpSealStyle::Key, .Size = 1.0f, .Size1 = 1.1f, .Speed = 3.f, .bGround = true, .Hdr = 1.2f, .Ease = 3.0f});
  Ring(Fx, 1.3f, V, 0.09, Beat.Team, {.Style = EMvpRingStyle::Rim, .Radius = 1.45f, .Radius1 = 1.6f, .Count = 24, .Spin = 0.7f, .Hdr = 1.0f});
  Ring(Fx, 0.5f, V, 0.3, Beat.Team, {.Style = EMvpRingStyle::Chime, .Radius = 1.2f, .Radius1 = 1.6f, .Count = 12, .Rise = 2.2f, .Hdr = 1.2f});
  Flare(Fx, V, 1.0, Ivory, 1.3f, 0.15f, 2.2f);
  Embers(Fx, V, 1.5, Brass, Beat.Team, Fx.ScaledCount(10), 1.2f, 0.2);
  Light(Fx, Beat.Now, Brass, V, 0.8, 3.4, 1.8f, 0.7f, 0.03f, 4);
}

// The spring starts outside her lying body and runs down slowly; it is dim, a loss and not a strike.
void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D S = Road(Beat.At);
  Seal(Fx, 2.0f, S, 0.09, Beat.Team,
       {.Style = EMvpSealStyle::Spring, .Size = 1.2f, .Size1 = 2.3f, .Count = 3.f, .Speed = 1.4f, .bGround = true, .Hdr = 0.8f, .Ease = 1.6f});
  Seal(Fx, 1.4f, S, 0.095, Beat.Team,
       {.Style = EMvpSealStyle::Cracks, .Size = 2.0f, .bGround = true, .Hdr = 1.2f, .Phase = static_cast<float>(FMath::Fmod(5.0 * Beat.Now, 7.0))});
  for (int32 I = 0; I < 5; ++I) {
    const double A = 2.0 * UE_PI * I / 5.0 + 0.4;
    const double V = 1.3 + 0.45 * (I % 3);
    const FVector2D Out(FMath::Sin(A), FMath::Cos(A));
    Gear(Fx, 1.1f + 0.3f * (I % 2), S + 0.5 * Out, 0.2, Beat.Team,
         {.Style = I % 2 == 0 ? EMvpGearStyle::Wheel : EMvpGearStyle::Ring,
          .Size = 0.2f + 0.06f * (I % 3),
          .Teeth = 8 + 2 * (I % 3),
          .Speed = 14.f - 2.f * I,
          .Tilt = Face,
          .Drift = V * Out,
          .Hdr = 0.95f,
          .Ease = 1.4f});
  }
  CogChips(Fx, S, 1.0, FVector2D(0.0, 1.0), 12, 3.2f, Beat.Team);
  Embers(Fx, S, 1.4, Brass, Beat.Team, Fx.ScaledCount(9), 1.5f, 0.2);
  Light(Fx, Beat.Now, Kintsugi, S, 0.8, 3.0, 1.2f, 0.8f, 0.04f, 3);
}
}  // namespace MvpReactions

CYBERLANE_REGISTER(Ability, MvpReactions) {
  static const FName Kit(TEXT("mvp"));
  Registry.Add(TEXT("mvp.takeHit"), FCyberlaneAbilityEntry{Kit, &MvpReactions::TakeHit});
  Registry.Add(TEXT("mvp.kill"), FCyberlaneAbilityEntry{Kit, &MvpReactions::Kill});
  Registry.Add(TEXT("mvp.death"), FCyberlaneAbilityEntry{Kit, &MvpReactions::Death});
}
