// The helpers of SUDO's beat files (SudoDraw.h). docs/unreal/modules/fx/sudo.md, "Palette" and "Writing conventions
// of the recipes". Browser reference: sudoFx/fxKit.ts, sudoFx/sparks.ts:212-249.
#include "Kits/Sudo/SudoDraw.h"
#include "CyberlaneAbilityRegistry.h"

namespace SudoDraw {

const FLinearColor& Apricot() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffb482")));
  return Colour;
}
const FLinearColor& CoreWhite() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("fff3e2")));
  return Colour;
}
const FLinearColor& WarmWhite() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffe4c4")));
  return Colour;
}
const FLinearColor& KillGold() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffcf5c")));
  return Colour;
}
const FLinearColor& BreakRed() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff3b5c")));
  return Colour;
}
const FLinearColor& GlitchViolet() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("9e1eff")));
  return Colour;
}

FAim AimOf(const FVector& Along) {
  FAim Aim;
  const FVector Ground(Along.X, Along.Y, 0.0);
  if (Ground.SizeSquared() > UE_SMALL_NUMBER) Aim.U = Ground.GetUnsafeNormal();
  Aim.N = FVector(Aim.U.Y, -Aim.U.X, 0.0);
  Aim.Yaw = FMath::Atan2(Aim.U.X, Aim.U.Y);
  return Aim;
}

FCyberlaneFxMesh Piece(FName Pool, const FCyberlaneFxBeat& Beat, float Life, const FVector& At, const FVector& Scale) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.At = At;
  Mesh.Scale0 = Scale;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Apricot();
  return Mesh;
}

FCyberlaneFxMesh Ring(const FCyberlaneFxBeat& Beat, float Life, const FVector& At, double Size0, double Size1) {
  FCyberlaneFxMesh Mesh = Piece(Pool::Spinners, Beat, Life, At, Size(Size0, Size0, Size0));
  Mesh.Scale1 = Size(Size1, Size0, Size1);
  return Mesh;
}

FCyberlaneFxMesh SealOn(const FCyberlaneFxBeat& Beat, float Look, float Life, const FVector& Ground, double HeightMetres, double Radius0, double Radius1) {
  FCyberlaneFxMesh Mesh = Piece(Pool::Seals, Beat, Life, AtHeight(Ground, HeightMetres), Size(Radius0, 1.0, Radius0));
  Mesh.Scale1 = Size(Radius1, 1.0, Radius1);
  Mesh.P1 = Look;
  return Mesh;
}

void Shove(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double StartsAt, const FVector& Along, const FShove& Motion) {
  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(Along.X, Along.Y);
  Push.Slide = static_cast<float>(Cm(Motion.Slide));
  Push.Lift = static_cast<float>(Cm(Motion.Lift));
  Push.Tilt = Motion.Tilt;
  Push.Life = Motion.Life;
  Push.Attack = Motion.Attack;
  Fx.Push(Unit, StartsAt, Push);
}

bool PlayedAsUltimate(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, bool bRelease) {
  if (!Beat.bUltimate) return false;
  static const FName Anticipation(TEXT("sudo.castSelfAnticipation")), Release(TEXT("sudo.castSelfRelease"));
  const FCyberlaneAbilityEntry* Ultimate = CyberlaneAbilityRegistry().Find(bRelease ? Release : Anticipation);
  if (Ultimate && Ultimate->Play) Ultimate->Play(Fx, Beat);
  return true;
}

FCyberlaneSparkSpec Spark(ECyberlaneSpark Kind, const FVector& At, const FVector& VelocityCm, const FLinearColor& Colour, double SizeMetres, float Life, float Hdr) {
  FCyberlaneSparkSpec Spec;
  Spec.Kind = Kind;
  Spec.Origin = At;
  Spec.Velocity = VelocityCm;
  Spec.Colour = Colour;
  Spec.Size = static_cast<float>(Cm(SizeMetres));
  Spec.Life = Life;
  Spec.Hdr = Hdr;
  Spec.Gravity = static_cast<float>(Cm(7.5));
  Spec.Drag = 2.6f;
  Spec.Stretch = Kind == ECyberlaneSpark::Streak ? 3.8f : 1.f;
  return Spec;
}

void EmitSparks(FCyberlaneFxRuntime& Fx, double Now, double Delay, TArray<FCyberlaneSparkSpec>&& Sparks) {
  if (Sparks.IsEmpty()) return;
  if (Delay <= 0.0) {
    Fx.Sparks().Emit(Sparks);
    return;
  }
  Fx.Schedule(Now + Delay, [Held = MoveTemp(Sparks)](FCyberlaneFxRuntime& Runtime) { Runtime.Sparks().Emit(Held); });
}

}  // namespace SudoDraw
