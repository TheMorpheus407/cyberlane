// AFK's cast telegraphs, releases and Program projectile. Sheet: docs/unreal/modules/fx/afk.md,
// "AfkCasts.cpp". Browser reference: packages/client/src/game/afkFx/casts.ts.
#include "AfkPalette.h"
#include "AfkSelfDash.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
using namespace CyberlaneAfk;
using FBeat = FCyberlaneFxBeat;
using FMesh = FCyberlaneFxMesh;
using FRuntime = FCyberlaneFxRuntime;

constexpr float Cm = 100.f;
constexpr float ArmSpread = 0.34f;
constexpr float ArmHeight = 1.8f;
constexpr float MortarFall = 26.f;
constexpr double QuarterTurn = UE_DOUBLE_PI / 2;
constexpr double Diagonal = UE_DOUBLE_PI / 4;
const FLinearColor CoreWhite = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#fff3e2")));
const FName Rails(TEXT("afk:rails")), Plates(TEXT("afk:plates")), Pixels(TEXT("afk:pixels")), Keycaps(TEXT("afk:keycaps"));

// Horizontal points stay in world centimetres. Recipe heights, offsets and sizes are metres.
FVector AtHeight(const FVector2D& Point, double Height) {
  return FVector(Point, Height * Cm);
}

struct FCastAxes {
  FVector2D Origin, Aim, Forward, Right;
  double Yaw;

  explicit FCastAxes(const FBeat& Beat)
      : Origin(Beat.Origin), Aim(Beat.Aim), Forward(Beat.Dir), Right(Forward.Y, -Forward.X), Yaw(FMath::Atan2(Forward.X, Forward.Y)) {}

  FVector AtOrigin(double Along, double Height, double Side = 0) const {
    return AtHeight(Origin + Cm * (Forward * Along + Right * (ArmSpread * Side)), Height);
  }

  float Reach(const FBeat& Beat) const { return Beat.Length > 0.2f * Cm ? Beat.Length / Cm : FMath::Max(3.0, (Aim - Origin).Size() / Cm); }
};

FRotator Rotation(double Yaw, double Pitch = 0) {
  // AFK meshes face local +Y. Sheet pitch tips that axis down about local X (Unreal roll).
  return FRotator(0, -FMath::RadiansToDegrees(Yaw), FMath::RadiansToDegrees(Pitch));
}

FMesh Piece(const FBeat& Beat, FName Pool, float Mode, const FVector& At, float Life, FVector Size, FRotator Rot, float Intensity, FVector4f Extra) {
  FMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Mode = Mode;
  Mesh.At = At;
  Mesh.Life = Life;
  Mesh.Scale0 = Size * Cm;
  Mesh.Rot = Rot;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Pool == Keycaps ? KeyWhite : Brick;
  Mesh.Intensity = Intensity;
  Mesh.Extra = Extra;
  return Mesh;
}

// E0 is the same rail length in metres that the shader uses for its dash and pulse spacing.
FMesh Rail(const FBeat& Beat, float Mode, FVector At, float Life, float Width, FRotator Rot, float Intensity, FVector4f Extra) {
  return Piece(Beat, Rails, Mode, At, Life, FVector(Width, Extra.X, Width), Rot, Intensity, Extra);
}

void EmitLine(FRuntime& Fx, const FBeat& Beat, float Mode, FVector Start, FVector End, float Life, float Width, float Intensity, float Spacing,
              float Scroll, float Growth) {
  const auto Line = LineBetween(Start, End);
  Fx.Emit(
      Rail(Beat, Mode, Start, Life, Width, Rotation(Line.Yaw, Line.Pitch), Intensity, FVector4f(float(Line.Length / Cm), Spacing, Scroll, Growth)));
}

FVector FlatSize(float HalfSize) {
  return FVector(HalfSize, HalfSize, 1);
}

void Ring(FRuntime& Fx, const FBeat& Beat, FVector At, float Life, float Start, float End, FRotator Rot, float Intensity, float Bands) {
  FMesh Mesh = Piece(Beat, Plates, PlateSquareRing, At, Life, FlatSize(Start), Rot, Intensity, FVector4f(Bands, 0, 0, 1));
  Mesh.Scale1 = FlatSize(End) * Cm;
  Mesh.Ease = 3;
  Fx.Emit(Mesh);
}

void Grid(FRuntime& Fx, const FBeat& Beat, FVector At, float Life, float Size, double Yaw, float Intensity, float Pattern, FVector4f Extra) {
  FMesh Mesh = Piece(Beat, Pixels, PixelGrid, At, Life, FlatSize(Size), Rotation(Yaw), Intensity, Extra);
  Mesh.P1 = Pattern;
  Fx.Emit(Mesh);
}

void Recoil(FRuntime& Fx, const FBeat& Beat, const FCastAxes& Axes, float Slide, float Tilt, float Life, FVector2D KickDir, float PixelsOfKick,
            float Milliseconds) {
  FCyberlaneBodyPush Push;
  Push.Dir = -Axes.Forward;
  Push.Slide = Slide * Cm;
  Push.Tilt = Tilt;
  Push.Life = Life;
  Fx.Push(Beat.Source, Beat.Now, Push);
  Fx.Kick(Beat.Source, KickDir, PixelsOfKick, Milliseconds);
}

void LineAnticipation(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfAnticipation(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const float Reach = Axes.Reach(Beat);
  for (int Side : {-1, 1}) {
    Fx.Emit(Rail(Beat, RailDotted, Axes.AtOrigin(0.6, 1.0, Side), Beat.Windup + 0.04f, 0.09f, Rotation(Axes.Yaw), 1.0f,
                 FVector4f(Reach - 0.6f, 0.42f, 9, 1.6f)));
  }
  const float HalfSize = FMath::Max(0.5f, 0.5f * Beat.Width / Cm + 0.2f);
  Fx.Emit(Piece(Beat, Plates, PlateBrackets, Axes.AtOrigin(Reach, 0.07), Beat.Windup + 0.12f, FlatSize(HalfSize), Rotation(Axes.Yaw), 1.3f,
                FVector4f(0.8f, 3.5f, 0.45f, 0)));
  Fx.LightHold(CastHoldTagBase + Beat.Source, Beat.At, Beat.Team, 2.2f * Cm, 0.7f, Beat.Windup, 2);
}

void LineRelease(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfRelease(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const float Reach = Axes.Reach(Beat);
  Recoil(Fx, Beat, Axes, 0.14f, 0.1f, 0.3f, -Axes.Forward, 7, 130);
  for (int Side : {-1, 1}) {
    const FVector Start = Axes.AtOrigin(0.7, ArmHeight, Side);
    EmitLine(Fx, Beat, RailSolid, Start, Axes.AtOrigin(Reach, 1.0), 0.3f, 0.3f, 2.0f, 0.7f, 46, 9);
    Ring(Fx, Beat, Start, 0.16f, 0.14f, 0.56f, Rotation(Axes.Yaw, QuarterTurn), 2.1f, 3);
    Fx.StarFlare(Start, CoreWhite, 0.6f * Cm, 0.1f, 2.1f);
  }
  for (float Along : {0.25f, 0.6f, 0.95f}) {
    Fx.LightBurst(Beat.Now, Axes.AtOrigin(Along * Reach, 0.9), Beat.Team, 3.0f * Cm, 1.5f, 0.3f, 0.012f, 3);
  }
}

void Projectile(FRuntime& Fx, const FBeat& Beat) {
  const FCastAxes Axes(Beat);
  const double Turn = FMath::FloorToDouble(9 * Beat.Now) * QuarterTurn;
  FMesh Cap = Piece(Beat, Keycaps, 0, Beat.At, 0.09f, FVector(0.62), Rotation(Axes.Yaw + Turn, -0.6), 1.5f, FVector4f(1, 0, 0, 0));
  Cap.Tag = ShotKeycapTagBase + Beat.Id;
  Fx.Emit(Cap);
  const float Back = FMath::Min(4.5, (Beat.At - Beat.Origin).Size2D() / Cm);
  const FVector Forward(Axes.Forward, 0);
  if (Back > 0.5f) {
    FMesh Wake =
        Rail(Beat, RailDotted, Beat.At - Forward * (Back * Cm), 0.09f, 0.14f, Rotation(Axes.Yaw), 1.5f, FVector4f(Back - 0.4f, 0.36f, -22, 0));
    Wake.Tag = ShotRailTagBase + Beat.Id;
    Fx.Emit(Wake);
  }
  Fx.LightHold(Cap.Tag, Beat.At, Beat.Team, 2.6f * Cm, 1.1f, 0.09f, 2);
  if (Beat.bShed) {
    FCyberlaneSparkSpec Spark;
    Spark.Kind = ECyberlaneSpark::Diamond;
    Spark.Origin = Beat.At - Forward * (0.3f * Cm);
    Spark.Velocity = FVector(-1.5 * Axes.Forward, 0.6) * Cm;
    const float ColourRoll = FMath::FRand();
    Spark.Colour = ColourRoll < 0.5f ? KeyWhite : Beat.Team;
    Spark.Size = 0.07f * Cm;
    Spark.Life = 0.3f;
    Spark.Hdr = 1.5f;
    Spark.Gravity = 5 * Cm;
    Spark.Spin = 10;
    Fx.Sparks().Emit(Spark);
  }
}

struct FCone {
  float Half, Range;
  FCone(const FBeat& Beat, const FCastAxes& Axes)
      : Half((Beat.AngleDegrees > 1 ? Beat.AngleDegrees : 70.f) * UE_PI / 360),
        Range(Beat.Radius > 0.2f * Cm ? Beat.Radius / Cm : Axes.Reach(Beat)) {}
};

void ConeAnticipation(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfAnticipation(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FCone Cone(Beat, Axes);
  for (int Side : {-1, 1}) {
    Fx.Emit(Rail(Beat, RailDotted, Axes.AtOrigin(0, 0.3), Beat.Windup + 0.04f, 0.08f, Rotation(Axes.Yaw + Side * Cone.Half), 1.0f,
                 FVector4f(Cone.Range, 0.4f, 8, 1.8f)));
  }
  Grid(Fx, Beat, Axes.AtOrigin(0, 0.05), Beat.Windup + 0.05f, Cone.Range, Axes.Yaw, 0.8f, 1, FVector4f(14, 1, 1, Cone.Half));
}

void ConeRelease(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfRelease(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FCone Cone(Beat, Axes);
  Recoil(Fx, Beat, Axes, 0.07f, 0.05f, 0.24f, Axes.Forward, 5, 110);
  constexpr float SweepLife = 0.22f;
  for (int Side : {-1, 1}) {
    FMesh Sweep = Rail(Beat, RailSolid, Axes.AtOrigin(0, 1.0), SweepLife, 0.24f, Rotation(Axes.Yaw + Side * Cone.Half), 1.9f,
                       FVector4f(Cone.Range, 0.6f, 30, 0));
    Sweep.Spin = Rotation(-2 * Cone.Half * Side / SweepLife);
    Fx.Emit(Sweep);
  }
  Grid(Fx, Beat, Axes.AtOrigin(0, 0.06), 0.34f, Cone.Range, Axes.Yaw, 1.5f, 2, FVector4f(14, 0, 1, Cone.Half));
  Fx.LightBurst(Beat.Now, Axes.AtOrigin(0.55 * Cone.Range, 0.9), Beat.Team, 0.8f * Cone.Range * Cm, 1.7f, 0.3f, 0.012f, 3);
}

struct FMortar {
  float Radius, Size;
  explicit FMortar(const FBeat& Beat) : Radius(FMath::Max(1.2f, Beat.Radius / Cm)), Size(0.8f * Radius) {}
};

void CircleAnticipation(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfAnticipation(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FMortar Mortar(Beat);
  Fx.Emit(Rail(Beat, RailDotted, Beat.At, FMath::Min(0.2f, Beat.Windup), 0.16f, Rotation(0, -QuarterTurn), 1.6f, FVector4f(7, 0.4f, 40, 2.5f)));
  Fx.Emit(Piece(Beat, Plates, PlateBrackets, AtHeight(Axes.Aim, 0.07), Beat.Windup + 0.1f, FlatSize(1.05f * Mortar.Radius), Rotation(Axes.Yaw), 1.4f,
                FVector4f(0.9f, 3.5f, 0.4f, 0)));
  Fx.Emit(Piece(Beat, Plates, PlateSquareRing, AtHeight(Axes.Aim, 0.06), Beat.Windup, FlatSize(Mortar.Radius), Rotation(Axes.Yaw), 0.8f,
                FVector4f(2, 14, 1.2f, 0)));
  const float Height = MortarFall * Beat.Windup + 0.3f * Mortar.Size;
  FMesh Cap = Piece(Beat, Keycaps, 0, AtHeight(Axes.Aim, Height), Beat.Windup, FVector(Mortar.Size), Rotation(Axes.Yaw + Diagonal), 1.5f,
                    FVector4f(1, 0, 0, 0));
  Cap.Velocity.Z = -MortarFall * Cm;
  Fx.Emit(Cap);
}

void CircleRelease(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfRelease(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FMortar Mortar(Beat);
  Fx.Kick(Beat.Source, FVector2D(0, 1), 6, 140);
  FMesh Cap = Piece(Beat, Keycaps, 0, AtHeight(Axes.Aim, 0.28f * Mortar.Size), 0.34f, FVector(Mortar.Size), Rotation(Axes.Yaw + Diagonal), 1.8f,
                    FVector4f(0, 0, 0, 0));
  Cap.Scale1 = FVector(1.12, 1.12, 0.3) * (Mortar.Size * Cm);
  Cap.Velocity.Z = -0.5f * Mortar.Size * Cm;
  Cap.Ease = 4;
  Fx.Emit(Cap);
  struct FShock {
    float Grow, Life;
    double Turn;
  };
  constexpr FShock Shocks[] = {{1.25f, 0.42f, 0}, {1.0f, 0.3f, Diagonal}};
  for (const FShock& Shock : Shocks) {
    Ring(Fx, Beat, AtHeight(Axes.Aim, 0.07), Shock.Life, 0.4f * Mortar.Radius, Mortar.Radius * Shock.Grow, Rotation(Axes.Yaw + Shock.Turn), 1.8f, 4);
  }
  Grid(Fx, Beat, AtHeight(Axes.Aim, 0.06), 0.4f, Mortar.Radius, Axes.Yaw, 1.3f, 4, FVector4f(12, 2, 1, 0));
  Fx.StarFlare(AtHeight(Axes.Aim, 0.5), CoreWhite, 1.3f * Cm, 0.12f, 2.3f);
  for (int32 Index = 0; Index < 4; ++Index) {
    const double Angle = Axes.Yaw + Index * QuarterTurn;
    const FVector2D Dir(FMath::Sin(Angle), FMath::Cos(Angle));
    KeyChips(Fx, Axes.Aim + Dir * (0.5f * Mortar.Size * Cm), 0.3f * Cm, Dir, 5, 5.5f * Cm, Beat.Team);
  }
  const int32 Count = Fx.ScaledCount(8);
  Fx.Embers(AtHeight(Axes.Aim, 0), 0.8f * Mortar.Radius * Cm, Beat.Team, Brick, Count, 0.9f, 0.2f * Cm);
  Fx.LightBurst(Beat.Now, AtHeight(Axes.Aim, 0.8), Beat.Team, 1.6f * Mortar.Radius * Cm, 2.2f, 0.4f, 0.012f, 4);
}

void TargetAnticipation(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfAnticipation(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FVector Target = AtHeight(Axes.Aim, 1.15);
  EmitLine(Fx, Beat, RailDotted, Axes.AtOrigin(0.6, ArmHeight, -1), Target, Beat.Windup + 0.06f, 0.09f, 1.3f, 0.3f, 14, 2.2f);
  // The bracket shader closes at this fraction of its lifetime.
  Fx.Emit(
      Piece(Beat, Plates, PlateBrackets, Target, Beat.Windup / 0.42f, FlatSize(1.5f), Rotation(0, CameraTilt), 1.6f, FVector4f(0.5f, 3.5f, 0.5f, 0)));
  Fx.LightHold(CastHoldTagBase + Beat.Source, AtHeight(Axes.Aim, 1.2), Beat.Team, 2.4f * Cm, 0.6f, Beat.Windup, 2);
}

void TargetRelease(FRuntime& Fx, const FBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfRelease(Fx, Beat);
    return;
  }
  const FCastAxes Axes(Beat);
  const FVector Start = Axes.AtOrigin(0.7, ArmHeight, 1);
  const FVector Target = AtHeight(Axes.Aim, 1.15);
  Recoil(Fx, Beat, Axes, 0.08f, 0.06f, 0.24f, -Axes.Forward, 5, 110);
  EmitLine(Fx, Beat, RailSolid, Start, Target, 0.28f, 0.26f, 2.0f, 0.6f, 44, 10);
  Ring(Fx, Beat, Target, 0.3f, 0.8f, 1.05f, Rotation(0, CameraTilt), 2.0f, 4);
  Fx.StarFlare(Start, CoreWhite, 0.55f * Cm, 0.1f, 2.1f);
  Fx.LightBurst(Beat.Now, AtHeight(Axes.Aim, 1.1), Beat.Team, 3.0f * Cm, 1.9f, 0.32f, 0.012f, 4);
}
}  // namespace

CYBERLANE_REGISTER(Ability, AfkCasts) {
  const FName Kit(TEXT("afk"));
  Registry.Add(TEXT("afk.castLineAnticipation"), {Kit, &LineAnticipation});
  Registry.Add(TEXT("afk.castLineRelease"), {Kit, &LineRelease});
  Registry.Add(TEXT("afk.projectile"), {Kit, &Projectile});
  Registry.Add(TEXT("afk.castConeAnticipation"), {Kit, &ConeAnticipation});
  Registry.Add(TEXT("afk.castConeRelease"), {Kit, &ConeRelease});
  Registry.Add(TEXT("afk.castCircleAnticipation"), {Kit, &CircleAnticipation});
  Registry.Add(TEXT("afk.castCircleRelease"), {Kit, &CircleRelease});
  Registry.Add(TEXT("afk.castTargetAnticipation"), {Kit, &TargetAnticipation});
  Registry.Add(TEXT("afk.castTargetRelease"), {Kit, &TargetRelease});
}
