// SUDO's target Program: slim corner brackets close around the target, a coiled tether snaps from her tail to it
// and a cross-cut marks the hit. The target stays visible inside the lock: brackets are outlines, and the
// cross-cut thins where it crosses the body.
// docs/unreal/modules/fx/sudo.md, "SudoTarget.cpp". Browser reference: sudoFx/fLockFx.ts:1-89.
// Fixed: bracket sizes, height and lean, tether and lance from muzzle to aim, the cross-cut's size and angle, timings.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoTarget {
using namespace SudoDraw;

// The brackets stand upright and lean back toward the match camera.
constexpr double BracketLean = -0.5;
constexpr double BracketHeight = 1.05;
// Half the length of one stroke of the cross-cut, metres.
constexpr double CutReach = 1.25;

FCyberlaneFxMesh Brackets(const FCyberlaneFxBeat& Beat, float Life, double Size0, double Size1) {
  FCyberlaneFxMesh Lock = Piece(Pool::CornerBrackets, Beat, Life, AtHeight(Beat.Aim, BracketHeight), Size(Size0, Size0, 1.0));
  Lock.Team = Apricot();
  Lock.Accent = Beat.Team;
  Lock.Scale1 = Size(Size1, Size1, 1.0);
  Lock.Rot = CyberlaneFxRot(0.0, BracketLean);
  return Lock;
}

// Key press to release: the brackets close in from outside the target's ring.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  FCyberlaneFxMesh Closing = Brackets(Beat, Beat.Windup + 0.04f, 1.7, 1.0);
  Closing.Mode = 0.f;
  Closing.Intensity = 1.1f;
  Closing.Ease = 2.4f;
  Fx.Emit(Closing);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Aim, 1.0), Beat.Team, Cm(2.2), 0.9f, Beat.Windup + 0.1f, Beat.Windup * 0.8f, 2);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FAim Aim = AimOf(Beat.Dir);
  Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.1, .Tilt = 0.12f, .Life = 0.3f, .Attack = 0.25f});
  Fx.Kick(Beat.Source, FVector2D(Aim.U), 3.5f, 100.f);

  // Tether and lance run level at the muzzle's height, from the muzzle to over the aim point.
  const FVector Muzzle = Beat.At;
  const FVector ToAim(Beat.Aim.X - Muzzle.X, Beat.Aim.Y - Muzzle.Y, 0.0);
  const double Distance = FMath::Max(0.6, ToAim.Size() / Metre);
  const double Yaw = FMath::Atan2(ToAim.X, ToAim.Y);

  FCyberlaneFxMesh Snapped = Brackets(Beat, 0.5f, 1.0, 1.12);
  Snapped.Mode = 1.f;
  Snapped.Intensity = 1.15f;
  Fx.Emit(Snapped);

  struct FStrand {
    double Twist;
    float Life;
    bool bWarm;
  };
  for (const FStrand& Strand : {FStrand{0.0, 0.34f, false}, FStrand{0.5 * UE_PI, 0.3f, true}}) {
    FCyberlaneFxMesh Tether = Piece(Pool::Helices, Beat, Strand.Life, Muzzle, Size(0.7, 0.7, Distance));
    if (Strand.bWarm) Tether.Team = Apricot();
    Tether.Rot = CyberlaneFxRot(Yaw, 0.0, Strand.Twist);
    Tether.Spin = CyberlaneFxRot(0.0, 0.0, 6.0);
    Tether.P1 = 6.f;
    Tether.Intensity = 1.1f;
    Tether.Mode = Stroke::Sweep;
    Fx.Emit(Tether);
  }
  FCyberlaneFxMesh Lance = Piece(Pool::Lances, Beat, 0.26f, Muzzle, Size(0.5, 0.4, Distance));
  Lance.Rot = CyberlaneFxRot(Yaw);
  Lance.Mode = 1.f;
  Lance.Intensity = 1.15f;
  Fx.Emit(Lance);

  // The cross-cut: two strokes along map x through the point at bracket height, rising at 45 degrees, in the
  // plane that faces the camera.
  const double Diagonal = UE_INV_SQRT_2 * CutReach;
  for (const double Side : {1.0, -1.0}) {
    FCyberlaneFxMesh Cut = Piece(Pool::Lances, Beat, 0.3f, AtHeight(Beat.Aim - FVector(Cm(Side * Diagonal), 0.0, 0.0), BracketHeight - Diagonal),
                                 Size(0.5, 0.5, 2.0 * CutReach));
    Cut.Delay = 0.05;
    Cut.Rot = CyberlaneFxRot(Side * 0.5 * UE_PI, -0.25 * UE_PI);
    Cut.Mode = 1.f;
    Cut.Intensity = 1.15f;
    Fx.Emit(Cut);
  }

  Fx.StarFlare(Muzzle, CoreWhite(), Cm(0.8), 0.12f, 2.2f);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Aim, 1.0), Beat.Team, Cm(2.4), 1.6f, 0.36f, 0.015f, 4);
}
}  // namespace SudoTarget

CYBERLANE_REGISTER(Ability, SudoTarget) {
  Registry.Add(TEXT("sudo.castTargetAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoTarget::Anticipation});
  Registry.Add(TEXT("sudo.castTargetRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoTarget::Release});
}
