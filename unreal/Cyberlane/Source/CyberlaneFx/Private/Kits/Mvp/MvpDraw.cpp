// MVP's clockwork shapes as pooled instances, her palette, her cog chips, and the small helpers of her beat files.
// docs/unreal/modules/fx/mvp.md, "MvpDraw.cpp"; browser: mvpFx/draw.ts and mvpFx/basicAttackFx.ts:11-34.
// Fixed: the mapping of each call onto its pool's instance (scale, rotation, Mode = phase, Extra), the chips'
// colours in turn, sizes and lives.
#include "MvpDraw.h"

#include "CyberlaneFxSparks.h"

namespace CyberlaneMvp {

const FLinearColor Brass(FColor::FromHex(TEXT("#ebc76a")));
const FLinearColor Ivory(FColor::FromHex(TEXT("#fff1d6")));
const FLinearColor Kintsugi(FColor::FromHex(TEXT("#ffd27a")));

namespace MvpDraw {
static const FName GearPool(TEXT("mvp:gears"));
static const FName SealPool(TEXT("mvp:seals"));
static const FName RackPool(TEXT("mvp:racks"));
static const FName RingPool(TEXT("mvp:rings"));

// What all four calls share. A sheet's scale (x, y, z) in metres is (x, z, y) x 100 here.
template <typename CallType>
static FCyberlaneFxMesh MakeMesh(FName Pool, float Life, const FVector2D& At, double H, const FLinearColor& Team, const CallType& Call) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.Delay = Call.Delay;
  Mesh.At = Point(At, H);
  Mesh.Rot = CyberlaneFxRot(Call.Yaw, Call.Tilt);
  Mesh.Ease = Call.Ease;
  Mesh.Tag = Call.Tag;
  Mesh.Accent = Brass;
  Mesh.Team = Team;
  Mesh.Intensity = Call.Hdr;
  return Mesh;
}
}  // namespace MvpDraw

void Gear(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpGearCall& Call) {
  FCyberlaneFxMesh Mesh = MvpDraw::MakeMesh(MvpDraw::GearPool, Life, At, H, Team, Call);
  const float End = Call.Size1.Get(Call.Size);
  Mesh.Scale0 = FVector(Call.Size, Call.Size, Call.Size) * Cm;
  Mesh.Scale1 = FVector(End, End, Call.Size) * Cm;
  Mesh.Velocity = FVector(Call.Drift.X, Call.Drift.Y, 0.0) * Cm;
  Mesh.Mode = Call.Phase;
  Mesh.Extra = FVector4f(static_cast<float>(Call.Teeth), static_cast<float>(Call.Style), Call.Speed, Call.bRatchet ? 1.f : 0.f);
  Fx.Emit(Mesh);
}

void Seal(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpSealCall& Call) {
  FCyberlaneFxMesh Mesh = MvpDraw::MakeMesh(MvpDraw::SealPool, Life, At, H, Team, Call);
  const float End = Call.Size1.Get(Call.Size);
  Mesh.Scale0 = FVector(Call.Size, Call.Size, Call.Size) * Cm;
  Mesh.Scale1 = FVector(End, End, Call.Size) * Cm;
  Mesh.Mode = Call.Phase;
  Mesh.Extra = FVector4f(Call.Count, static_cast<float>(Call.Style), Call.Speed, Call.bGround ? 1.f : 0.f);
  Fx.Emit(Mesh);
}

void Rack(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpRackCall& Call) {
  FCyberlaneFxMesh Mesh = MvpDraw::MakeMesh(MvpDraw::RackPool, Life, At, H, Team, Call);
  Mesh.Scale0 = FVector(Call.Width, Call.Length, 1) * Cm;
  Mesh.Scale1 = FVector(Call.Width, Call.Length1.Get(Call.Length), 1) * Cm;
  Mesh.Spin = CyberlaneFxRot(Call.Swing);
  Mesh.Extra = FVector4f(static_cast<float>(Call.Count), static_cast<float>(Call.Style), Call.bNavy ? 1.f : 0.f, 0.f);
  Fx.Emit(Mesh);
}

void Ring(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpRingCall& Call) {
  FCyberlaneFxMesh Mesh = MvpDraw::MakeMesh(MvpDraw::RingPool, Life, At, H, Team, Call);
  const float End = Call.Radius1.Get(Call.Radius);
  Mesh.Scale0 = FVector(Call.Radius, Call.Radius, 1) * Cm;
  Mesh.Scale1 = FVector(End, End, 1) * Cm;
  Mesh.Spin = CyberlaneFxRot(Call.Spin);
  Mesh.Velocity = FVector(0.0, 0.0, Call.Rise * Cm);
  Mesh.Mode = Call.Phase;
  Mesh.Extra = FVector4f(Call.Share, static_cast<float>(Call.Style), static_cast<float>(Call.Count), static_cast<float>(Call.Wipe));
  Fx.Emit(Mesh);
}

FMvpAim AimOf(const FVector& Dir) {
  FMvpAim Aim;
  const FVector2D Flat(Dir.X, Dir.Y);
  const double Length = Flat.Size();
  // A beat without a direction aims down the screen, as the browser's aimOf(0, 0) falls to its yaw 0.
  if (Length > UE_SMALL_NUMBER) Aim.U = Flat / Length;
  Aim.N = FVector2D(Aim.U.Y, -Aim.U.X);
  Aim.Yaw = YawOf(Aim.U);
  return Aim;
}

void Spark(FCyberlaneFxRuntime& Fx, ECyberlaneSpark Kind, const FVector2D& At, double H, const FVector2D& Ground, double Rise, const FLinearColor& Colour,
           float Size, float Life, float Hdr) {
  FCyberlaneSparkSpec Spec;
  Spec.Kind = Kind;
  Spec.Origin = Point(At, H);
  Spec.Velocity = FVector(Ground.X, Ground.Y, Rise) * Cm;
  Spec.Colour = Colour;
  Spec.Size = Size * Cm;
  Spec.Life = Life;
  Spec.Hdr = Hdr;
  // Fx.md 5.5: a streak stretches 3.8 along its flight; an ember rises against a weak pull.
  if (Kind == ECyberlaneSpark::Streak) Spec.Stretch = 3.8f;
  if (Kind == ECyberlaneSpark::Ember) {
    Spec.Gravity = -1.4f * Cm;
    Spec.Drag = 1.8f;
  }
  Fx.Sparks().Emit(Spec);
}

void CogChips(FCyberlaneFxRuntime& Fx, const FVector2D& At, double H, const FVector2D& U, int32 Count, float Speed, const FLinearColor& Colour) {
  FRandomStream& R = Fx.Random();
  const double Yaw = YawOf(U);
  const int32 Chips = Fx.ScaledCount(Count);
  for (int32 I = 0; I < Chips; ++I) {
    const double A = Yaw + (R.FRand() - 0.5) * 1.9;
    const double V = Speed * (0.45 + 0.75 * R.FRand());
    const double Height = H + (R.FRand() - 0.5) * 0.2;
    const double Rise = 1.2 + 2.4 * R.FRand();
    const FLinearColor& Tint = I % 5 == 0 ? Colour : I % 4 == 0 ? Ivory : Brass;
    const float Size = 0.09f + 0.08f * R.FRand();
    const float Life = 0.3f + 0.25f * R.FRand();
    Spark(Fx, I % 3 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond, At, Height, V * FVector2D(FMath::Sin(A), FMath::Cos(A)), Rise, Tint, Size, Life,
          1.6f);
  }
}

void Flare(FCyberlaneFxRuntime& Fx, const FVector2D& At, double H, const FLinearColor& Colour, float Size, float Life, float Hdr) {
  Fx.StarFlare(Point(At, H), Colour, Size * Cm, Life, Hdr);
}

void Embers(FCyberlaneFxRuntime& Fx, const FVector2D& At, double Radius, const FLinearColor& Team, const FLinearColor& Accent, int32 Count, float Life,
            double BaseHeight) {
  Fx.Embers(Point(At, 0.0), static_cast<float>(Radius * Cm), Team, Accent, Count, Life, static_cast<float>(BaseHeight * Cm));
}

void Light(FCyberlaneFxRuntime& Fx, double Now, const FLinearColor& Colour, const FVector2D& At, double H, double Radius, float Peak, float Life, float Attack,
           int32 Priority) {
  Fx.LightBurst(Now, Point(At, H), Colour, static_cast<float>(Radius * Cm), Peak, Life, Attack, Priority);
}

void HeldLight(FCyberlaneFxRuntime& Fx, int32 HeldTag, const FLinearColor& Colour, const FVector2D& At, double H, double Radius, float Intensity, float Ttl,
               int32 Priority) {
  Fx.LightHold(HeldTag, Point(At, H), Colour, static_cast<float>(Radius * Cm), Intensity, Ttl, Priority);
}

void Push(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double StartsAt, const FVector2D& U, const FMvpPush& Motion) {
  FCyberlaneBodyPush Body;
  Body.Dir = U;
  Body.Slide = static_cast<float>(Motion.Slide * Cm);
  Body.Lift = static_cast<float>(Motion.Lift * Cm);
  Body.Tilt = Motion.Tilt;
  Body.Life = Motion.Life;
  Body.Attack = Motion.Attack;
  Fx.Push(Unit, StartsAt, Body);
}

}  // namespace CyberlaneMvp
