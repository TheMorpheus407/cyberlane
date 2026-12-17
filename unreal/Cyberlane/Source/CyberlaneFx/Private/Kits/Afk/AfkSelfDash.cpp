// AFK self casts, ultimate and dash, from docs/unreal/modules/fx/afk.md, "AfkSelfDash.cpp".
// Browser reference: packages/client/src/game/afkFx/selfDash.ts, lines 1–79.
#include "AfkSelfDash.h"
#include "AfkPalette.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
using namespace CyberlaneAfk;
constexpr double Cm = 100.0;
const FName Pixels(TEXT("afk:pixels"));
const FName Plates(TEXT("afk:plates"));
const FName Keycaps(TEXT("afk:keycaps"));
const FName Rails(TEXT("afk:rails"));
const FLinearColor CoreWhite = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#fff3e2")));

FVector AtHeight(const FVector2D& Ground, double Metres) {
  return FVector(Ground, Metres * Cm);
}

FVector FlatScale(double HalfSize) {
  return FVector(HalfSize, HalfSize, 1.0) * Cm;
}

double SelfRadius(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(Beat.bUltimate ? 3.2 : 2.2, Beat.Radius / Cm);
}

// The pool's forward axis is local +Y. A downward pitch turns about local X (Unreal roll).
FRotator Orientation(double Yaw, double DownPitch = 0.0) {
  return FRotator(0, -FMath::RadiansToDegrees(Yaw), FMath::RadiansToDegrees(DownPitch));
}

FCyberlaneFxMesh Mesh(FName Pool, float Mode, const FVector& At, const FVector& Scale, float Life, float Intensity, const FLinearColor& Team) {
  FCyberlaneFxMesh Piece;
  Piece.Pool = Pool;
  Piece.Mode = Mode;
  Piece.At = At;
  Piece.Scale0 = Scale;
  Piece.Life = Life;
  Piece.Intensity = Intensity;
  Piece.Team = Team;
  Piece.Accent = Brick;
  return Piece;
}

void Grid(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, double Radius, double Height, float Life, float Intensity, float Pattern,
          float Scroll) {
  auto Floor = Mesh(Pixels, PixelGrid, AtHeight(FVector2D(Beat.Origin), Height), FlatScale(Radius), Life, Intensity, Beat.Team);
  Floor.P1 = Pattern;
  Floor.Extra = FVector4f(Beat.bUltimate ? 18.f : 12.f, Scroll, 1, 0);
  Fx.Emit(Floor);
}

void SquareFront(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, double Start, double End, float Life, double Turn, float Intensity,
                 FVector4f Extra, float Ease) {
  auto Front = Mesh(Plates, PlateSquareRing, AtHeight(FVector2D(Beat.Origin), 0.07), FlatScale(Start), Life, Intensity, Beat.Team);
  Front.Scale1 = FlatScale(End);
  Front.Rot = Orientation(Turn);
  Front.Extra = Extra;
  Front.Ease = Ease;
  Fx.Emit(Front);
}
}  // namespace

void CyberlaneAfkSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace CyberlaneAfk;
  const FVector2D Origin(Beat.Origin);
  const double Radius = SelfRadius(Beat);
  Grid(Fx, Beat, Radius, 0.05, Beat.Windup + 0.05f, 0.9f, 5, 1);

  auto Brackets = Mesh(Plates, PlateBrackets, AtHeight(Origin, 0.07), FlatScale(Radius), Beat.Windup / 0.42f, 1.5f, Beat.Team);
  Brackets.Extra = FVector4f(0.42f, 3.5f, 0.4f, 0);
  Fx.Emit(Brackets);

  if (Beat.bUltimate) {
    auto Display = Mesh(Pixels, PixelEmote, AtHeight(Origin, 3.75), FlatScale(0.3), Beat.Windup + 0.7f, 2.0f, Beat.Team);
    Display.Accent = KeyWhite;
    Display.Scale1 = FlatScale(0.62);
    Display.Rot = Orientation(0, CameraTilt);
    Display.Extra.X = GlyphPlay;
    Display.Ease = 5;
    Fx.Emit(Display);
  }
  Fx.LightHold(CastHoldTagBase + Beat.Source, AtHeight(Origin, 1.2), Beat.Team, Radius * Cm, 0.8f, Beat.Windup, 3);
}

void CyberlaneAfkSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  using namespace CyberlaneAfk;
  const FVector2D Origin(Beat.Origin);
  const double Radius = SelfRadius(Beat);
  const bool bUltimate = Beat.bUltimate;
  Fx.Kick(Beat.Source, FVector2D(0, 1), bUltimate ? 10 : 6, bUltimate ? 200 : 140);

  struct FFront {
    double Grow;
    float Life;
    double Turn;
  };
  constexpr FFront SelfFronts[] = {{1.0, 0.4f, 0}, {1.15, 0.52f, UE_DOUBLE_PI / 4}};
  constexpr FFront UltimateFronts[] = {{1.0, 0.46f, 0}, {1.18, 0.6f, UE_DOUBLE_PI / 4}, {1.34, 0.76f, 0}};
  const TConstArrayView<FFront> Fronts = bUltimate ? MakeArrayView(UltimateFronts) : MakeArrayView(SelfFronts);
  for (const FFront& Front : Fronts) {
    SquareFront(Fx, Beat, 0.5, Radius * Front.Grow, Front.Life, Front.Turn, 2.0f, FVector4f(4, Front.Turn > 0 ? 10 : 0, 1.5f, 1), 2.6f);
  }
  Grid(Fx, Beat, Radius, 0.06, 0.5f, 1.3f, 6, 2);

  const int32 Keys = bUltimate ? 8 : 4;
  for (int32 Index = 0; Index < Keys; ++Index) {
    const double Angle = 2 * UE_DOUBLE_PI * Index / Keys + UE_DOUBLE_PI / Keys;
    const FVector2D Dir(FMath::Sin(Angle), FMath::Cos(Angle));
    const FVector2D KeyAt = Origin + Dir * (0.62 * Radius * Cm);
    auto Key = Mesh(Keycaps, 0, AtHeight(KeyAt, 0.1), FVector(0.2 * Cm), 0.75f, 1.5f, Beat.Team);
    Key.Accent = KeyWhite;
    Key.Scale1 = FVector(0.5 * Cm);
    Key.Velocity.Z = 2.0 * Cm;
    Key.Rot = Orientation(Angle);
    Key.Spin = Orientation(UE_DOUBLE_PI);
    Key.Ease = 4;
    Fx.Emit(Key);
    KeyChips(Fx, KeyAt, 0.2 * Cm, Dir, bUltimate ? 4 : 3, 4.5 * Cm, Beat.Team);
  }
  Fx.StarFlare(AtHeight(Origin, 2.4), CoreWhite, (bUltimate ? 1.6 : 1.0) * Cm, 0.14f, 2.4f);
  const int32 EmberCount = Fx.ScaledCount(bUltimate ? 16 : 8);
  Fx.Embers(AtHeight(Origin, 0), 0.9 * Radius * Cm, Beat.Team, Brick, EmberCount, 1.1f, 0.2 * Cm);
  Fx.LightBurst(Beat.Now, AtHeight(Origin, 1.4), Beat.Team, 1.8 * Radius * Cm, bUltimate ? 2.8f : 2.0f, 0.5f, 0.012f, 5);
  Fx.LightBurst(Beat.Now, AtHeight(Origin, 0.4), Brick, Radius * Cm, 1.2f, 0.7f, 0.02f, 3);
}

namespace {
void MoveAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfAnticipation(Fx, Beat);
    return;
  }
  const FVector2D Origin(Beat.Origin);
  const FVector2D U(Beat.Dir);
  const FVector2D Right(U.Y, -U.X);
  const double Yaw = FMath::Atan2(U.X, U.Y);
  FCyberlaneBodyPush Push;
  Push.Dir = U;
  Push.Tilt = 0.16f;
  Push.Life = 0.3f;
  Push.Attack = 0.3f;
  Fx.Push(Beat.Source, Beat.Now, Push);

  for (int32 Side : {-1, 1}) {
    const FVector2D Arm = Origin + (Right * (0.34 * Side) - U * 0.35) * Cm;
    auto Thruster = Mesh(Rails, RailSolid, AtHeight(Arm, 1.75), FVector(0.26, 1.9, 0.26) * Cm, 0.24f, 1.9f, Beat.Team);
    Thruster.Rot = Orientation(Yaw + UE_DOUBLE_PI, 0.3);
    Thruster.Extra = FVector4f(1.9f, 0.3f, 26, 6);
    Fx.Emit(Thruster);
  }
  SquareFront(Fx, Beat, 0.4, 1.1, 0.3f, Yaw, 1.6f, FVector4f(4, 8, 0, 1), 3);
  Fx.Ghost(Beat.Source, Beat.Team, KeyWhite, 0.42f, 1.3f);
  Fx.LightBurst(Beat.Now, AtHeight(Origin - U * (0.8 * Cm), 1.2), Beat.Team, 2.6 * Cm, 1.6f, 0.26f, 0.012f, 3);
}

void MoveRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAfkSelfRelease(Fx, Beat);
  }
}

void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At(Beat.At);
  const FVector2D U(Beat.Dir);
  Fx.LightHold(DashTagBase + Beat.Source, AtHeight(At - U * (0.6 * Cm), 1.3), Beat.Team, 2.4 * Cm, 1.0f, 0.1f, 2);
  // Dispatch owns the dash emission cadence. The held light follows even between emissions.
  if (!Beat.bEmit) {
    return;
  }
  auto Track = Mesh(Rails, RailDotted, AtHeight(At - U * (1.0 * Cm), 0.1), FVector(0.2, 1.0, 0.05) * Cm, 0.34f, 1.3f, Beat.Team);
  Track.Rot = Orientation(FMath::Atan2(U.X, U.Y));
  Track.Extra = FVector4f(1.0f, 0.4f, 0, 0);
  Fx.Emit(Track);

  const FVector2D Right(U.Y, -U.X);
  FCyberlaneSparkSpec Exhaust[2];
  for (int32 Side : {-1, 1}) {
    FCyberlaneSparkSpec& Spark = Exhaust[Side > 0 ? 1 : 0];
    Spark.Kind = ECyberlaneSpark::Diamond;
    Spark.Origin = AtHeight(At + (Right * (0.34 * Side) - U * 0.5) * Cm, 1.7);
    Spark.Velocity = FVector(U * -3.5, -0.4) * Cm;
    Spark.Colour = Side > 0 ? KeyWhite : Beat.Team;
    Spark.Size = 0.09 * Cm;
    Spark.Life = 0.3f;
    Spark.Hdr = 1.7f;
    Spark.Gravity = 2 * Cm;
    Spark.Drag = 2;
    Spark.Spin = 8;
  }
  Fx.Sparks().Emit(Exhaust);
}
}  // namespace

CYBERLANE_REGISTER(Ability, AfkSelfDash) {
  Registry.Add(TEXT("afk.castSelfAnticipation"), {TEXT("afk"), &CyberlaneAfkSelfAnticipation});
  Registry.Add(TEXT("afk.castSelfRelease"), {TEXT("afk"), &CyberlaneAfkSelfRelease});
  Registry.Add(TEXT("afk.castMoveAnticipation"), {TEXT("afk"), &MoveAnticipation});
  Registry.Add(TEXT("afk.castMoveRelease"), {TEXT("afk"), &MoveRelease});
  Registry.Add(TEXT("afk.dash"), {TEXT("afk"), &Dash});
}
