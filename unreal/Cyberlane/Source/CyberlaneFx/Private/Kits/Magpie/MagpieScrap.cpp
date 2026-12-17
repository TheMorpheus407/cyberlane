// MAGPIE's shared scrap effects and palette, from the MagpieScrap.cpp section of
// docs/unreal/modules/fx/magpie.md. Browser references in magpieFx are scrap.ts,
// castFx.ts (the plate) and palette.ts (the five paint and welding colours).
#include "MagpieScrap.h"

#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace CyberlaneMagpie {
namespace {
constexpr float Road = 0.095f;

constexpr float ToCentimetres(float Metres) {
  constexpr float CentimetresPerMetre = 100.f;
  return Metres * CentimetresPerMetre;
}

float PatchSeed() {
  const float Sample = FMath::FRand();
  return FMath::FloorToInt(97.f * Sample);
}

FCyberlaneFxMesh ScrapMesh(FName Pool, float Life, const FVector2D& At, float H, const FLinearColor& Team, float Yaw, float Pitch = 0.f,
                           float Roll = 0.f) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.At = CyberlaneCoords::MapToWorld(At.X, At.Y, H);
  Mesh.Team = Team;
  Mesh.Accent = Rust;
  Mesh.Rot = CyberlaneCoords::YawToRotator(Yaw);
  Mesh.Rot.Pitch = FMath::RadiansToDegrees(Pitch);
  Mesh.Rot.Roll = FMath::RadiansToDegrees(Roll);
  return Mesh;
}

void SetSizeAndLife(FCyberlaneSparkSpec& Piece, float MinSize, float SizeRange, float MinLife, float LifeRange) {
  const float SizeSample = FMath::FRand();
  const float LifeSample = FMath::FRand();
  Piece.Size = ToCentimetres(MinSize + SizeRange * SizeSample);
  Piece.Life = MinLife + LifeRange * LifeSample;
}

template <typename Configure>
void Spray(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector& Direction, int32 Count, float Speed, float Spread, float UpSpread,
           float UpBias, float MinSpeed, Configure ConfigurePiece) {
  const int32 Pieces = Fx.ScaledCount(Count);
  constexpr int32 InlineSprayCapacity = 32;  // Holds a kit spray without a heap allocation.
  TArray<FCyberlaneSparkSpec, TInlineAllocator<InlineSprayCapacity>> Batch;
  Batch.Reserve(Pieces);
  const FVector Origin = CyberlaneCoords::MapToWorld(At.X, At.Y, H);
  for (int32 Index = 0; Index < Pieces; ++Index) {
    const float Side = FMath::FRand();
    const float Up = FMath::FRand();
    const float Forward = FMath::FRand();
    const float SpeedSample = FMath::FRand();
    const FVector Heading = CyberlaneCoords::ThreeDir(Direction.X + 2.f * Spread * (Side - 0.5f), Direction.Y + UpSpread * Spread * (Up - UpBias),
                                                      Direction.Z + 2.f * Spread * (Forward - 0.5f));
    FCyberlaneSparkSpec& Piece = Batch.AddDefaulted_GetRef();
    Piece.Origin = Origin;
    Piece.Velocity = Heading.GetSafeNormal() * ToCentimetres(Speed * (MinSpeed + 0.8f * SpeedSample));
    ConfigurePiece(Index, Piece);
  }
  ACyberlaneFxSparks& Sparks = Fx.Sparks();
  Sparks.Emit(Batch);
}
}  // namespace

const FLinearColor Rust = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("f0692a")));
const FLinearColor Verdigris = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("4fb891")));
const FLinearColor WeldWhite = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("fff1cf")));
const FLinearColor SparkYellow = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffc23a")));
const FLinearColor Steel = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("cfd6dc")));

void Swing(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, const FLinearColor& Team, float Yaw, float Pitch, float Roll, int32 Dir,
           float Radius, float Carry, float Hdr) {
  static const FName Pool(TEXT("magpie:saw"));
  FCyberlaneFxMesh Mesh = ScrapMesh(Pool, Life, At, H, Team, Yaw, Pitch, Roll);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(0.94f * Radius * Dir, Radius, 0.94f * Radius);
  Mesh.Scale1 = CyberlaneCoords::ThreeToWorld(1.04f * Radius * Dir, Radius, 1.04f * Radius);
  const float Turn = Life > 0.f ? Dir * Carry / Life : 0.f;
  if (FMath::Abs(Roll) < 0.6f) {
    Mesh.Spin = CyberlaneCoords::YawToRotator(Turn);
  } else {
    Mesh.Spin.Pitch = FMath::RadiansToDegrees(-Turn);
  }
  Mesh.Mode = PatchSeed();
  Mesh.Intensity = Hdr;
  Mesh.P1 = 0.f;
  Mesh.Ease = 3.f;
  Fx.Emit(Mesh);
}

void GearFlash(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, const FLinearColor& Team, float R0, float R1, float Yaw,
               float Pitch, float Spin) {
  static const FName Pool(TEXT("magpie:gear"));
  FCyberlaneFxMesh Mesh = ScrapMesh(Pool, Life, At, H, Team, Yaw, Pitch);
  Mesh.Scale0 = FVector(ToCentimetres(R0));
  Mesh.Scale1 = FVector(ToCentimetres(R1));
  if (Pitch == 0.f) {
    Mesh.Spin = CyberlaneCoords::YawToRotator(Spin);
  }
  Mesh.Mode = PatchSeed();
  Mesh.Intensity = 1.35f;
  Mesh.P1 = 1.f;
  Mesh.Ease = 3.2f;
  Fx.Emit(Mesh);
}

void Mark(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, const FLinearColor& Team, int32 Kind, float HalfX, float HalfZ, float Yaw,
          float E0, float E1, float E2, int32 Tag) {
  static const FName Pool(TEXT("magpie:ground"));
  FCyberlaneFxMesh Mesh = ScrapMesh(Pool, Life, At, Road, Team, Yaw);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(HalfX, 1.f, HalfZ);
  Mesh.Mode = Kind;  // The caller selects crater, fissure, gouge, gear clock, nut, wreck or warn.
  Mesh.Intensity = 1.15f;
  Mesh.P1 = PatchSeed();
  Mesh.Extra = FVector4f(E0, E1, E2, FMath::Max(HalfX, HalfZ));
  Mesh.Tag = Tag;
  Fx.Emit(Mesh);
}

void Plate(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, const FLinearColor& Team, float Yaw, float Height, float Width, float Lean) {
  static const FName Pool(TEXT("magpie:shard"));
  FCyberlaneFxMesh Mesh = ScrapMesh(Pool, Life, At, 0.02f, Team, Yaw, -UE_PI / 2.f + Lean);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(Width, Width, 0.25f * Height);
  Mesh.Scale1 = CyberlaneCoords::ThreeToWorld(Width, Width, Height);
  Mesh.Mode = PatchSeed();
  Mesh.Intensity = 1.3f;
  Mesh.P1 = 2.f;
  Mesh.Ease = 5.f;
  Fx.Emit(Mesh);
}

void WeldSparks(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector& Direction, int32 Count, float Speed, float Spread) {
  Spray(Fx, At, H, Direction, Count, Speed, Spread, 1.4f, 0.2f, 0.45f, [](int32 Index, FCyberlaneSparkSpec& Piece) {
    Piece.Kind = ECyberlaneSpark::Streak;
    Piece.Colour = Index % 4 == 0 ? WeldWhite : (Index % 3 == 0 ? Rust : SparkYellow);
    SetSizeAndLife(Piece, 0.05f, 0.05f, 0.3f, 0.35f);
    Piece.Hdr = 2.3f;
    Piece.Gravity = ToCentimetres(15.f);
    Piece.Drag = 1.4f;
    const float StretchSample = FMath::FRand();
    Piece.Stretch = 4.f + 3.f * StretchSample;
  });
}

void Chips(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector& Direction, int32 Count, float Speed, const FLinearColor& Team,
           float Spread) {
  Spray(Fx, At, H, Direction, Count, Speed, Spread, 1.f, 0.f, 0.4f, [&Team](int32 Index, FCyberlaneSparkSpec& Piece) {
    Piece.Kind = ECyberlaneSpark::Diamond;
    const int32 Paint = Index % 3;
    Piece.Colour = Paint == 0 ? Team : (Paint == 1 ? Rust : Verdigris);
    SetSizeAndLife(Piece, 0.1f, 0.09f, 0.4f, 0.3f);
    Piece.Hdr = 1.5f;
    Piece.Gravity = ToCentimetres(11.f);
    Piece.Drag = 1.6f;
  });
}

void WeldGlare(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Size, float Life) {
  const FVector Point = CyberlaneCoords::MapToWorld(At.X, At.Y, H);
  Fx.StarFlare(Point, WeldWhite, ToCentimetres(Size), Life, 2.4f);
  Fx.LightBurst(Fx.Clock(), Point, Rust, ToCentimetres(2.2f + Size), 1.2f + 0.6f * Size, Life + 0.2f, 0.012f, 3);
}
}  // namespace CyberlaneMagpie
