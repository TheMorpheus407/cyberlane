// SUDO's dash: a boost ring with her afterimage where she left, the wake's ribbons wiping along the path behind
// her, chevrons on the road ahead. Nothing is drawn on the figure itself: the lunge has to read as a clean
// silhouette.
// docs/unreal/modules/fx/sudo.md, "SudoDash.cpp". Browser reference: sudoFx/dashFx.ts:1-114.
// Fixed: the chevron strip's place and size, the boost ring, the afterimage's life, the wake at 0.92 of the dash.
// The wake and the apricot light start with the dash at any wind-up (Fx.md 9: the browser dropped them).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoDash {
using namespace SudoDraw;

// How long the launch picture stands after the wind-up; the dash itself takes about a tenth of a second.
constexpr float LaunchHold = 0.5f;
constexpr int32 LightPiece = 4;

// The key press: everything of the launch, the wake timed to the moment she leaves.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const FAim Aim = AimOf(Beat.Dir);
  const float Windup = Beat.Windup;
  const double Length = Beat.DashLength / Metre;
  const float Life = Windup + LaunchHold;

  // She leans into the dash and straightens as she lands.
  Shove(Fx, Beat.Source, Beat.Now + Windup, Aim.U, {.Tilt = 0.3f, .Life = 0.36f, .Attack = 0.2f});
  Fx.Kick(Beat.Source, FVector2D(Aim.U), 3.5f, 100.f);

  // Chevrons on the road ahead of the landing point: a strip, not a disc.
  FCyberlaneFxMesh Chevrons = Piece(Pool::Seals, Beat, Life, AtHeight(Beat.Origin + Aim.U * Cm(Length * 1.06), 0.092), Size(0.8, 1.0, 0.6 * Length));
  Chevrons.Scale1 = Size(0.84, 1.0, 0.66 * Length);
  Chevrons.Rot = CyberlaneFxRot(Aim.Yaw);
  Chevrons.P1 = Seal::Chevrons;
  Chevrons.Intensity = 1.3f;
  Fx.Emit(Chevrons);

  FCyberlaneFxMesh Boost = Ring(Beat, Life, AtHeight(Beat.Origin, 1.04), 0.8, 1.2);
  Boost.Rot = CyberlaneFxRot(Aim.U.X >= 0.0 ? -0.22 : 0.22, 0.36 * UE_PI);
  Boost.P1 = static_cast<float>(Beat.Now * 2.4);
  Boost.Intensity = 1.2f;
  Fx.Emit(Boost);

  Fx.Ghost(Beat.Source, Beat.Team, Apricot(), Life, 1.5f);

  FCyberlaneFxMesh Wake = Piece(Pool::DashRibbons, Beat, LaunchHold, AtHeight(Beat.Origin, 0.06), Size(1.0, 1.0, 0.92 * Length));
  Wake.Delay = Windup;
  Wake.Scale1 = Size(1.15, 1.1, 0.92 * Length);
  Wake.Rot = CyberlaneFxRot(Aim.Yaw);
  Wake.P1 = 5.2f;
  Wake.Intensity = 1.15f;
  Wake.Ease = 3.f;
  Wake.Mode = Stroke::Slash;
  Fx.Emit(Wake);

  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 1.1), Beat.Team, Cm(2.4), 1.6f, Life, 0.015f, 4);
  Fx.LightBurst(Beat.Now + Windup, AtHeight(Beat.Origin + Aim.U * Cm(0.6 * Length), 0.9), Apricot(), Cm(2.0), 1.2f, LaunchHold, 0.03f, 3);
}

// At the release: thin speed lines across the launch point, behind her.
void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FAim Aim = AimOf(Beat.Dir);
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<10>> Lines;
  const int32 Count = Fx.ScaledCount(10);
  for (int32 I = 0; I < Count; ++I) {
    const double Side = R.FRandRange(-1.1f, 1.1f);
    const double Back = R.FRandRange(-1.4f, 0.2f);
    FCyberlaneSparkSpec Line = Spark(ECyberlaneSpark::Streak, AtHeight(Beat.Origin + Aim.U * Cm(Back) - Aim.N * Cm(Side), R.FRandRange(0.4f, 1.5f)),
                                     Velocity(-Aim.U * R.FRandRange(2.5f, 5.5f), 0.0), I % 4 == 0 ? Apricot() : Beat.Team, R.FRandRange(0.07f, 0.12f),
                                     R.FRandRange(0.32f, 0.52f), 1.5f);
    Line.Gravity = 0.f;
    Line.Stretch = 7.f;
    Lines.Add(Line);
  }
  Fx.Sparks().Emit(Lines);
  Fx.Embers(AtHeight(Beat.Origin + Aim.U * Cm(1.2), 0.0), Cm(1.4), Beat.Team, Apricot(), Fx.ScaledCount(6), 0.9f, Cm(0.22));
}

// While she is moving: a light under her and a few streaks left behind, none ahead of or on her.
void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  Fx.LightHold(Tag(LightPiece, Beat.Source), AtHeight(Beat.At, 0.88), Beat.Team, Cm(2.4), 1.5f, 0.09f, 3);
  if (!Beat.bEmit) return;
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<4>> Trail;
  const int32 Count = Fx.ScaledCount(3);
  for (int32 I = 0; I < Count; ++I) {
    const double Side = R.FRandRange(-0.55f, 0.55f);
    Trail.Add(Spark(I == 0 ? ECyberlaneSpark::Diamond : ECyberlaneSpark::Streak, AtHeight(Beat.At - Aim.U * Cm(0.7) - Aim.N * Cm(Side), R.FRandRange(0.5f, 1.4f)),
                    Velocity(-Aim.U * R.FRandRange(5.f, 9.f), R.FRandRange(0.2f, 1.0f)), I == 1 ? Apricot() : Beat.Team, R.FRandRange(0.09f, 0.15f),
                    R.FRandRange(0.26f, 0.40f), 1.6f));
  }
  Fx.Sparks().Emit(Trail);
}
}  // namespace SudoDash

CYBERLANE_REGISTER(Ability, SudoDash) {
  Registry.Add(TEXT("sudo.castMoveAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoDash::Anticipation});
  Registry.Add(TEXT("sudo.castMoveRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoDash::Release});
  Registry.Add(TEXT("sudo.dash"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoDash::Dash});
}
