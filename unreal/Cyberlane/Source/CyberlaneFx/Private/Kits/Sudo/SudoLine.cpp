// SUDO's line Program: thin trails gather at her tail during the wind-up, the shot leaves through two gate hoops,
// and a lance grows from where the shot was first seen to wherever it is, so that it reaches the target when the
// server's shot does. The contact is SudoProgramHit.cpp.
// docs/unreal/modules/fx/sudo.md, "SudoLine.cpp". Browser reference: sudoFx/qLanceFx.ts:1-120.
// Fixed: five wisps with their radii, heights and delays, two hoops at 0.9 and 1.9 m, the lance from the first-seen
// point to the shot's head, the coil capped at 3.4 m, kick and pushes.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoLine {
using namespace SudoDraw;

// Tags of the held pieces of a shot in flight.
constexpr int32 LancePiece = 2, CoilPiece = 3;
// Half the angle a wisp's shape spans (sudo:wisps is built with an arc of 0.62 pi).
constexpr double WispHalfSpan = 0.31 * UE_PI;

struct FWisp {
  double Delay;
  double Side;  // +1 on her right, -1 on her left
  double Radius, Lift, Tilt;
  bool bWarm;
};

// One gathering trail: an arc beside her that ends at her (qLanceFx.ts:14-31).
void Wisp(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FAim& Aim, float Life, const FWisp& W) {
  const FVector Beside = Aim.N * W.Side;
  FCyberlaneFxMesh Trail = Piece(Pool::Wisps, Beat, Life, AtHeight(Beat.Origin + Beside * Cm(W.Radius) - Aim.U * Cm(0.15), W.Lift),
                                 Size(W.Side * W.Radius, 1.0, W.Radius));
  Trail.Delay = W.Delay;
  if (W.bWarm) Trail.Team = Apricot();
  Trail.Scale1 = Size(W.Side * W.Radius * 1.08, 1.0, W.Radius * 1.08);
  Trail.Rot = CyberlaneFxRot(FMath::Atan2(-Beside.X, -Beside.Y) - W.Side * WispHalfSpan, W.Tilt);
  Trail.P1 = 5.f;
  Trail.Intensity = 1.1f;
  Trail.Mode = Stroke::Slash;
  Trail.Ease = 2.4f;
  Fx.Emit(Trail);
}

// Key press to release: the charge at the tail tip closes while the trails sweep in from behind.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const FAim Aim = AimOf(Beat.Dir);
  const float Windup = Beat.Windup;
  // She draws back into the shot; the release throws her back.
  Shove(Fx, Beat.Source, Beat.Now, -Aim.U, {.Slide = 0.06, .Tilt = 0.1f, .Life = Windup + 0.08f, .Attack = 0.85f});

  FCyberlaneFxMesh Charge = Ring(Beat, Windup + 0.05f, Beat.At, 0.7, 0.3);
  Charge.Rot = CyberlaneFxRot(Aim.Yaw, 0.5 * UE_PI);
  Charge.Spin = CyberlaneFxRot(0.0, 0.0, 9.0);
  Charge.P1 = static_cast<float>(Beat.Now * 3.0);
  Charge.Intensity = 1.3f;
  Charge.Extra.X = 0.4f;
  Fx.Emit(Charge);

  for (const FWisp& W : {FWisp{0.0, 1.0, 2.3, 1.25, 0.2, false}, FWisp{0.0, -1.0, 2.1, 0.8, -0.16, false}, FWisp{0.03, 1.0, 1.5, 1.0, 0.34, true},
                         FWisp{0.05, -1.0, 1.35, 1.1, -0.3, false}, FWisp{0.07, 1.0, 3.0, 1.5, 0.1, false}}) {
    Wisp(Fx, Beat, Aim, Windup + 0.16f, W);
  }
  Fx.LightBurst(Beat.Now, Beat.At, Beat.Team, Cm(2.4), 1.1f, Windup + 0.1f, Windup * 0.8f, 2);
}

// The release: a flash at the muzzle and two hoops the shot passes through.
void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FAim Aim = AimOf(Beat.Dir);
  Fx.StarFlare(Beat.At, CoreWhite(), Cm(1.2), 0.12f, 2.4f);
  Shove(Fx, Beat.Source, Beat.Now, -Aim.U, {.Slide = 0.2, .Tilt = 0.13f, .Life = 0.34f, .Attack = 0.18f});
  Fx.Kick(Beat.Source, FVector2D(-Aim.U), 5.f, 110.f);

  struct FHoop {
    double Along, Size, Delay;
  };
  for (const FHoop& Hoop : {FHoop{0.9, 0.85, 0.0}, FHoop{1.9, 0.62, 0.04}}) {
    FCyberlaneFxMesh Gate = Ring(Beat, 0.36f, AtHeight(Beat.Origin + Aim.U * Cm(Hoop.Along), 1.12), 0.5 * Hoop.Size, 1.25 * Hoop.Size);
    Gate.Delay = Hoop.Delay;
    Gate.Rot = CyberlaneFxRot(Aim.Yaw, 0.5 * UE_PI);
    Gate.Spin = CyberlaneFxRot(0.0, 0.0, 7.0);
    Gate.P1 = static_cast<float>(Beat.Now * 3.0);
    Gate.Intensity = 1.3f;
    Gate.Ease = 3.f;
    Fx.Emit(Gate);
  }
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + Aim.U * Cm(1.2), 1.1), Beat.Team, Cm(2.6), 1.6f, 0.3f, 0.015f, 3);
}

// A shot in flight, every frame it is seen: the lance behind its head, the coil around the lance's last metres.
void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const FVector Head = Beat.At;
  const double Length = FMath::Max(0.4, FVector::Dist2D(Head, Beat.Origin) / Metre + 0.35);

  FCyberlaneFxMesh Lance = Piece(Pool::Lances, Beat, 0.1f, Head + Aim.U * Cm(0.35 - Length), Size(1.0, 0.8, Length));
  Lance.Rot = CyberlaneFxRot(Aim.Yaw);
  Lance.Mode = 0.f;
  Lance.Intensity = 1.15f;
  Lance.Tag = Tag(LancePiece, Beat.Id);
  Fx.Emit(Lance);

  const double Coil = FMath::Min(Length, 3.4);
  FCyberlaneFxMesh Helix = Piece(Pool::Helices, Beat, 0.1f, Head - Aim.U * Cm(Coil), Size(0.95, 0.95, Coil));
  Helix.Rot = CyberlaneFxRot(Aim.Yaw, 0.0, Beat.Now * 9.0);
  Helix.P1 = 6.2f;
  Helix.Intensity = 1.1f;
  Helix.Mode = Stroke::Ribbon;
  Helix.Tag = Tag(CoilPiece, Beat.Id);
  Fx.Emit(Helix);

  Fx.LightHold(Tag(LancePiece, Beat.Id), Head, Beat.Team, Cm(2.4), 1.5f, 0.09f, 2);
  if (!Beat.bShed) return;
  FRandomStream& R = Fx.Random();
  const FVector Scatter(R.FRandRange(-0.15f, 0.15f), R.FRandRange(-0.15f, 0.15f), R.FRandRange(-0.15f, 0.15f));
  const FVector Drift(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f), 0.0);
  Fx.Sparks().Emit(Spark(ECyberlaneSpark::Streak, Head - Aim.U * Cm(0.5) + Scatter * Metre, Velocity(-Aim.U * 3.0 + Drift, R.FRandRange(0.4f, 1.2f)),
                         R.FRand() < 0.4f ? Apricot() : Beat.Team, 0.08, 0.26f, 1.6f));
}
}  // namespace SudoLine

CYBERLANE_REGISTER(Ability, SudoLine) {
  Registry.Add(TEXT("sudo.castLineAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoLine::Anticipation});
  Registry.Add(TEXT("sudo.castLineRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoLine::Release});
  Registry.Add(TEXT("sudo.projectile"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoLine::Projectile});
}
