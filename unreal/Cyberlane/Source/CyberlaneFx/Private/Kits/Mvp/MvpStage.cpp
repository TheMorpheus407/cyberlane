// MVP's self cast and ultimate, and her dash.
//   self / ultimate  a high fifth position with a full double turn of the key: the mainspring under her winds
//                    tight, the key beside her ratchets, and on the release the spring lets go across the area;
//   dash             a grand jete: plates mark the arc of the leap in the air, the landing strikes a chime.
// docs/unreal/modules/fx/mvp.md, "MvpStage.cpp". Browser reference: mvpFx/stageFx.ts:1-105.
// Fixed: the spring winding in and letting go to the area's radius, the key beside her at 1.7 m, chime counts, the
// leap's arc heights and plate tilts, the landing 0.12 s after the release, kicks.
#include "Kits/Mvp/MvpStage.h"

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Mvp/MvpDraw.h"

namespace MvpStage {
using namespace CyberlaneMvp;

// Height of the leap's arc at share K of its length.
double LeapHeight(double K) {
  return 0.25 + 3.8 * K * (1.0 - K);
}

// The leap itself: a ghost stays where she left, five plates mark the arc, the escapement's ticks lie on the road.
void MoveAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfAnticipation(Fx, Beat);
    return;
  }
  const FMvpAim Aim = AimOf(Beat.Dir);
  const FVector2D O = Road(Beat.Origin);
  const float W = Beat.Windup;
  const double D = Metres(Beat.DashLength);

  Push(Fx, Beat.Source, Beat.Now + W, Aim.U, {.Lift = 0.42, .Tilt = 0.16f, .Life = 0.34f, .Attack = 0.4f});
  Fx.Kick(Beat.Source, Aim.U, 3.2f, 100.f);
  Fx.Ghost(Beat.Source, Beat.Team, Brass, W + 0.36f, 1.3f);

  Ring(Fx, W + 0.3f, O, 0.1, Beat.Team, {.Style = EMvpRingStyle::Chime, .Radius = 0.8f, .Radius1 = 1.3f, .Count = 12, .Hdr = 1.1f});
  constexpr int32 Steps = 5;
  for (int32 I = 0; I < Steps; ++I) {
    const double K = (I + 0.5) / Steps;
    Rack(Fx, static_cast<float>(0.4 - 0.1 * K), O + D * (K - 0.11) * Aim.U, LeapHeight(K), Beat.Team,
         {.Style = EMvpRackStyle::Plate,
          .Length = static_cast<float>(0.22 * D),
          .Width = 0.5f,
          .bNavy = I % 2 == 1,
          .Tilt = static_cast<float>(-0.7 * (1.0 - 2.0 * K)),
          .Yaw = Aim.Yaw,
          .Hdr = 1.25f,
          .Delay = W + 0.1 * K});
  }
  Rack(Fx, 0.5f, O, 0.09, Beat.Team,
       {.Style = EMvpRackStyle::Ticks, .Length = static_cast<float>(D), .Width = 0.16f, .Count = FMath::RoundToInt32(2.4 * D), .Yaw = Aim.Yaw, .Hdr = 1.0f, .Delay = W});
  Light(Fx, Beat.Now, Brass, O, 1.0, 2.2, 1.3f, W + 0.3f, 0.02f, 3);
}

// On the release: the landing rings, where the leap comes down.
void MoveRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneMvpSelfRelease(Fx, Beat);
    return;
  }
  const FVector2D Q = Road(Beat.Origin) + Metres(Beat.DashLength) * AimOf(Beat.Dir).U;
  const FLinearColor Team = Beat.Team;
  Fx.Schedule(Beat.Now + 0.12, [Q, Team](FCyberlaneFxRuntime& Then) {
    Ring(Then, 0.42f, Q, 0.1, Team, {.Style = EMvpRingStyle::Rim, .Radius = 0.5f, .Radius1 = 1.2f, .Count = 16, .Spin = 2.6f, .Hdr = 1.0f, .Ease = 3.2f});
    Embers(Then, Q, 0.8, Brass, Team, Then.ScaledCount(5), 0.7f, 0.15);
    Light(Then, Then.Clock(), Brass, Q, 0.6, 2.4, 1.5f, 0.34f, 0.015f, 3);
  });
}

// Every frame of the leap: brass chips shed from the tutu and a light that travels with her.
void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D X = Road(Beat.At), U = AimOf(Beat.Dir).U;
  HeldLight(Fx, Tag(EMvpHeld::Dash, Beat.Source), Brass, X, 1.0, 2.2, 1.0f, 0.1f, 2);
  if (!Beat.bEmit) return;
  FRandomStream& R = Fx.Random();
  const double H = 0.9 + 0.5 * R.FRand();
  const FVector2D Shed = -2.0 * U + 2.0 * FVector2D(R.FRand() - 0.5, R.FRand() - 0.5);
  Spark(Fx, ECyberlaneSpark::Diamond, X - 0.3 * U, H, Shed, 0.6, R.FRand() < 0.3f ? Beat.Team : Brass, 0.1f, 0.32f, 1.5f);
}
}  // namespace MvpStage

void CyberlaneMvpSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace CyberlaneMvp;
  const FVector2D O = Road(Beat.Origin);
  const FVector2D K = O + FVector2D(KeySide, 0.0);
  const bool bUltimate = Beat.bUltimate;
  const float W = Beat.Windup;
  const float Hold = W + 0.1f;
  // She rises onto full pointe and hangs there through the release.
  Push(Fx, Beat.Source, Beat.Now, FVector2D(0.0, 1.0), {.Lift = bUltimate ? 0.2 : 0.12, .Life = W + (bUltimate ? 0.75f : 0.45f), .Attack = W / (W + 0.6f)});
  // The mainspring winds tight.
  Seal(Fx, Hold, O, 0.09, Beat.Team,
       {.Style = EMvpSealStyle::Spring,
        .Size = bUltimate ? 2.2f : 1.6f,
        .Size1 = bUltimate ? 1.0f : 0.8f,
        .Count = 5.f,
        .Speed = -14.f,
        .bGround = true,
        .Hdr = 1.2f,
        .Ease = 2.0f});
  Seal(Fx, Hold, K, KeyHeight, Beat.Team, {.Style = EMvpSealStyle::Key, .Size = bUltimate ? 0.6f : 0.45f, .Speed = 22.f, .Tilt = HeldUp, .Hdr = 1.25f});
  Light(Fx, Beat.Now, Beat.Team, O, 1.2, 2.6, 1.3f, Hold, 0.05f, 3);
}

void CyberlaneMvpSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace CyberlaneMvp;
  const FVector2D O = Road(Beat.Origin);
  const FVector2D K = O + FVector2D(KeySide, 0.0);
  const bool bUltimate = Beat.bUltimate;
  const FLinearColor Team = Beat.Team;
  const float R = static_cast<float>(FMath::Max(2.6, Beat.Radius > 0.f ? Metres(Beat.Radius) : 3.0));
  const float Hold = bUltimate ? 0.95f : 0.6f;

  // The spring lets go across the area, a large gear's rim runs out with it.
  Seal(Fx, Hold, O, 0.09, Team,
       {.Style = EMvpSealStyle::Spring, .Size = 1.0f, .Size1 = 1.02f * R, .Count = bUltimate ? 5.f : 4.f, .Speed = 9.f, .bGround = true, .Hdr = 1.0f, .Ease = 3.4f});
  Ring(Fx, 0.8f * Hold, O, 0.12, Team, {.Style = EMvpRingStyle::Rim, .Radius = 0.4f * R, .Radius1 = 1.04f * R, .Count = 30, .Spin = 2.4f, .Hdr = 1.1f, .Ease = 3.4f});
  // The pirouette's plates at hip height, well inside the area so that the fight in it stays open.
  Ring(Fx, 0.4f, O, 1.0, Team, {.Style = EMvpRingStyle::Plates, .Radius = 1.0f, .Radius1 = 1.7f, .Count = 16, .Spin = 8.f, .Hdr = 1.05f, .Ease = 3.0f});
  Seal(Fx, Hold, K, KeyHeight, Team,
       {.Style = EMvpSealStyle::Key, .Size = bUltimate ? 0.66f : 0.5f, .Size1 = bUltimate ? 0.8f : 0.58f, .Speed = 30.f, .Tilt = HeldUp, .Hdr = 1.35f, .Ease = 3.0f});

  const int32 Chimes = bUltimate ? 3 : 1;
  for (int32 I = 0; I < Chimes; ++I) {
    Ring(Fx, 0.55f, O, 0.25, Team,
         {.Style = EMvpRingStyle::Chime, .Radius = R * (0.5f + 0.16f * I), .Radius1 = R * (0.62f + 0.16f * I), .Count = 12, .Rise = 2.6f - 0.5f * I, .Hdr = 1.15f, .Delay = 0.1 * I});
  }
  if (bUltimate) {
    Ring(Fx, 0.6f, O, 0.12, Team,
         {.Style = EMvpRingStyle::Rim, .Radius = 0.5f * R, .Radius1 = 1.08f * R, .Count = 42, .Spin = -1.8f, .Hdr = 1.0f, .Ease = 3.0f, .Delay = 0.16});
  }

  // The music box plays: twelve pins leap from the rim, as on a dial.
  FRandomStream& Random = Fx.Random();
  const int32 Pins = Fx.ScaledCount(12);
  for (int32 I = 0; I < Pins; ++I) {
    const double A = 2.0 * UE_PI * I / Pins;
    const FLinearColor& Tint = I % 4 == 0 ? Team : I % 3 == 0 ? Ivory : Brass;
    Spark(Fx, I % 2 == 0 ? ECyberlaneSpark::Diamond : ECyberlaneSpark::Streak, Around(O, A, 0.92 * R), 0.15, 1.2 * FVector2D(FMath::Sin(A), FMath::Cos(A)),
          4.0 + 3.0 * Random.FRand(), Tint, 0.12f, 0.5f, 1.8f);
  }
  Flare(Fx, K, KeyHeight, Ivory, bUltimate ? 1.2f : 0.8f, 0.16f, 2.2f);
  Embers(Fx, O, 0.9 * R, Brass, Team, Fx.ScaledCount(8), 1.1f, 0.2);
  Light(Fx, Beat.Now, Brass, O, 1.2, 1.3 * R, bUltimate ? 1.5f : 1.2f, 0.7f * Hold, 0.02f, 5);
  Light(Fx, Beat.Now, Team, O, 0.3, 1.1 * R, 0.9f, 0.6f * Hold, 0.02f, 4);
  Fx.Kick(Beat.Source, FVector2D(0.0, 1.0), bUltimate ? 5.5f : 3.6f, bUltimate ? 150.f : 110.f);
}

CYBERLANE_REGISTER(Ability, MvpStage) {
  static const FName Kit(TEXT("mvp"));
  Registry.Add(TEXT("mvp.castSelfAnticipation"), FCyberlaneAbilityEntry{Kit, &CyberlaneMvpSelfAnticipation});
  Registry.Add(TEXT("mvp.castSelfRelease"), FCyberlaneAbilityEntry{Kit, &CyberlaneMvpSelfRelease});
  Registry.Add(TEXT("mvp.castMoveAnticipation"), FCyberlaneAbilityEntry{Kit, &MvpStage::MoveAnticipation});
  Registry.Add(TEXT("mvp.castMoveRelease"), FCyberlaneAbilityEntry{Kit, &MvpStage::MoveRelease});
  Registry.Add(TEXT("mvp.dash"), FCyberlaneAbilityEntry{Kit, &MvpStage::Dash});
}
