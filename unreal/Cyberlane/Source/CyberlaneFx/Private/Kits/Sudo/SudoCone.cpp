// SUDO's cone Program: two blades swing across the cone from her to its arc, one in the team colour and one warm,
// over a thin etched sector that marks the exact area. Each struck target gets its own contact (SudoProgramHit.cpp);
// the sector's floor stays dark.
// docs/unreal/modules/fx/sudo.md, "SudoCone.cpp". Browser reference: sudoFx/wConeFx.ts:1-96.
// Fixed: the seal at the exact reach and half angle, two blades (team first, apricot 0.05 s later at 0.9 of the
// size), three rays, ten shards past the arc.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoCone {
using namespace SudoDraw;

// The blade's shape is drawn for a cone of this half angle (sudo:fanBlades).
constexpr double BladeHalfAngle = UE_PI / 6.0;

// Key press to release: the tail tip lights up; the Program's telegraph shows the area.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const FAim Aim = AimOf(Beat.Dir);
  Fx.StarFlare(Beat.At, CoreWhite(), Cm(0.8), Beat.Windup + 0.05f, 2.2f);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + Aim.U * Cm(1.2), 1.0), Beat.Team, Cm(2.4), 0.9f, Beat.Windup + 0.1f, Beat.Windup * 0.8f, 2);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FAim Aim = AimOf(Beat.Dir);
  const double Degrees = Beat.AngleDegrees > 0.f ? Beat.AngleDegrees : 60.0;
  const double Half = FMath::Max(0.2, FMath::DegreesToRadians(Degrees) * 0.5);
  const double Given = Beat.Radius > 0.f ? Beat.Radius : Beat.Length;
  const double Reach = FMath::Max(2.5, Given > 0.0 ? Given / Metre : 5.0);
  const double Spread = FMath::Tan(Half) / FMath::Tan(BladeHalfAngle);

  // She throws herself into the sweep.
  Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.24, .Tilt = 0.18f, .Life = 0.38f, .Attack = 0.25f});
  Fx.Kick(Beat.Source, FVector2D(Aim.U), 5.f, 110.f);

  FCyberlaneFxMesh Sector = SealOn(Beat, Seal::Sector, 0.62f, Beat.Origin, 0.09, Reach, Reach);
  Sector.Rot = CyberlaneFxRot(Aim.Yaw);
  Sector.Intensity = 0.95f;
  Sector.Extra.X = static_cast<float>(Half);
  Fx.Emit(Sector);

  struct FBlade {
    double Side, Scale, Delay;
    float Life;
    bool bWarm;
  };
  for (const FBlade& Blade : {FBlade{1.0, 1.0, 0.0, 0.44f, false}, FBlade{-1.0, 0.9, 0.05, 0.4f, true}}) {
    FCyberlaneFxMesh Fan = Piece(Pool::FanBlades, Beat, Blade.Life, AtHeight(Beat.Origin + Aim.U * Cm(0.3), 1.0),
                                 Size(Blade.Side * Reach * Spread * Blade.Scale, Reach * 0.5, Reach * Blade.Scale * 0.94));
    Fan.Delay = Blade.Delay;
    if (Blade.bWarm) {
      Fan.Team = Apricot();
      Fan.Accent = Beat.Team;
    }
    Fan.Rot = CyberlaneFxRot(Aim.Yaw);
    Fan.P1 = 5.f;
    Fan.Intensity = 1.15f;
    Fan.Mode = Stroke::Slash;
    Fx.Emit(Fan);
  }

  // Three thin rays from her open the fan the blades close.
  struct FRay {
    double Turn, Length;
  };
  for (const FRay& Ray : {FRay{-0.62, 0.8}, FRay{0.0, 0.9}, FRay{0.62, 0.8}}) {
    FCyberlaneFxMesh Lance = Piece(Pool::Lances, Beat, 0.2f, AtHeight(Beat.Origin + Aim.U * Cm(0.4), 1.05), Size(0.45, 0.3, Reach * Ray.Length));
    Lance.Rot = CyberlaneFxRot(Aim.Yaw + Ray.Turn * Half);
    Lance.Mode = 1.f;
    Lance.Intensity = 1.1f;
    Fx.Emit(Lance);
  }

  // A few shards leave past the arc, in the direction of the sweep.
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec> Shards;
  const int32 Count = Fx.ScaledCount(10);
  Shards.Reserve(Count);
  for (int32 I = 0; I < Count; ++I) {
    const FVector Out = Dir(Aim.Yaw + R.FRandRange(-0.9f, 0.9f) * Half);
    const double Speed = R.FRandRange(5.f, 10.f);
    Shards.Add(Spark(I % 3 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond, AtHeight(Beat.Origin + Out * Cm(Reach * 0.98), R.FRandRange(0.7f, 1.5f)),
                     Velocity(Out * Speed, R.FRandRange(0.6f, 2.0f)), I % 3 == 1 ? Apricot() : Beat.Team, R.FRandRange(0.1f, 0.17f), R.FRandRange(0.34f, 0.52f),
                     1.6f));
  }
  EmitSparks(Fx, Beat.Now, 0.08, MoveTemp(Shards));

  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + Aim.U * Cm(Reach * 0.55), 1.0), Beat.Team, Cm(2.6), 1.7f, 0.4f, 0.02f, 3);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + Aim.U * Cm(Reach * 0.9), 0.6), Apricot(), Cm(2.0), 1.1f, 0.36f, 0.04f, 2);
}
}  // namespace SudoCone

CYBERLANE_REGISTER(Ability, SudoCone) {
  Registry.Add(TEXT("sudo.castConeAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoCone::Anticipation});
  Registry.Add(TEXT("sudo.castConeRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoCone::Release});
}
