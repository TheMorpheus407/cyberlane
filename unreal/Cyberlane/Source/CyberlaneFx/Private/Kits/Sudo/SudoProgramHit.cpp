// Contact of one of SUDO's Programs on one target: a star on the side the hit comes from, a small hot core,
// shards thrown past the target. The star stays small enough that the struck figure and its bar read through it;
// a line shot adds the lance that runs on past the target.
// docs/unreal/modules/fx/sudo.md, "SudoProgramHit.cpp". Browser reference: sudoFx/programHitFx.ts:1-78.
// Fixed: the look table, the 5.4 m lance of a line hit, pushes, hit-stop.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoProgramHit {
using namespace SudoDraw;

struct FLook {
  double Reach;  // the star's radius at full reach, metres
  float Life;
  int32 Shards;
  double Speed;  // metres per second
  float Light;
};
constexpr FLook UltimateLook{1.25, 0.3f, 8, 9.0, 1.1f};
constexpr FLook LineLook{2.1, 0.36f, 26, 13.5, 2.0f};
constexpr FLook ConeLook{1.55, 0.34f, 12, 10.0, 1.3f};
constexpr FLook CircleLook{1.4, 0.32f, 12, 9.5, 1.3f};
constexpr FLook TargetLook{1.5, 0.32f, 14, 10.0, 1.4f};
constexpr FLook OtherLook{1.4, 0.3f, 12, 10.0, 1.2f};

// How far the lance of a line hit runs on past the target, metres.
constexpr double LancePast = 5.4;

void Hit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Line(TEXT("line")), Cone(TEXT("cone")), Circle(TEXT("circle")), Target(TEXT("target"));
  const bool bLine = Beat.Shape == Line && !Beat.bUltimate;
  const FLook& Look = Beat.bUltimate ? UltimateLook
                      : Beat.Shape == Line ? LineLook
                      : Beat.Shape == Cone ? ConeLook
                      : Beat.Shape == Circle ? CircleLook
                      : Beat.Shape == Target ? TargetLook
                      : OtherLook;
  const FAim Aim = AimOf(Beat.Dir);
  const FVector Struck = Beat.At;
  const FVector Contact = Struck - Aim.U * Cm(0.32);

  FCyberlaneFxMesh Star = Piece(Pool::Starbursts, Beat, Look.Life, Contact, Size(0.45 * Look.Reach, 0.38 * Look.Reach, 0.45 * Look.Reach));
  Star.Scale1 = Size(Look.Reach, 0.68 * Look.Reach, Look.Reach);
  Star.Rot = CyberlaneFxRot(Aim.Yaw, 0.26 * UE_PI, 0.2);
  Star.Spin = CyberlaneFxRot(0.0, 0.0, 0.55);
  Star.Intensity = 1.0f;
  Star.Ease = 3.4f;
  Fx.Emit(Star);
  Fx.StarFlare(Contact, CoreWhite(), Cm(1.1 * Look.Reach), 0.14f, 2.5f);

  if (bLine) {
    FCyberlaneFxMesh Lance = Piece(Pool::Lances, Beat, 0.34f, Struck + Aim.U * Cm(0.2), Size(0.7, 0.55, LancePast));
    Lance.Rot = CyberlaneFxRot(Aim.Yaw);
    Lance.Mode = 1.f;
    Lance.Intensity = 1.15f;
    Fx.Emit(Lance);
    Fx.LightBurst(Beat.Now, AtHeight(Struck + Aim.U * Cm(1.6), 0.5), Apricot(), Cm(2.4), 1.4f, 0.4f, 0.015f, 3);
  }

  const FVector Spray = Aim.U + FVector(0.0, 0.0, 0.24);
  Fx.SparkBurst(Struck, Beat.Team, Apricot(), Fx.ScaledCount(Look.Shards), Cm(Look.Speed), &Spray, 0.82f, 1.3f, 1.7f);
  Fx.LightBurst(Beat.Now, Contact, Beat.bUltimate ? Apricot() : Beat.Team, Cm(2.6), Look.Light, Look.Life + 0.04f, 0.015f, 4);
  Shove(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = Beat.bUltimate ? 0.32 : 0.24, .Tilt = Beat.bUltimate ? 0.22f : 0.17f, .Life = 0.32f, .Attack = 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, Beat.bUltimate ? 0.055f : 0.044f);
}
}  // namespace SudoProgramHit

CYBERLANE_REGISTER(Ability, SudoProgramHit) {
  Registry.Add(TEXT("sudo.programHit"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoProgramHit::Hit});
}
