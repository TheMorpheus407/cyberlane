// HUSH pooled shape helpers, from docs/unreal/modules/fx/hush.md, "HushShapes.cpp".
// Browser reference: packages/client/src/game/hushFx/shapes.ts.
#include "HushShapes.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"

namespace HushShapes {
namespace {
const FLinearColor Bone(FColor::FromHex(TEXT("ede6d8")));
const FLinearColor Candle(FColor::FromHex(TEXT("ffb85c")));
const FName SlabPool(TEXT("hush:slabs"));
const FName PanelPool(TEXT("hush:panels"));
const FName FlamePool(TEXT("hush:flames"));
const FName ChipPool(TEXT("hush:chips"));
constexpr float Monolith = 0.f;
constexpr float Frame = 1.f;
constexpr float FlamePhasePerMapX = 0.13f;  // Flicker phase per metre along map x.
constexpr float FlamePhaseStep = 0.37f;

// MeshPools interprets Rot.Pitch as sheet pitch rx (about local X) and Rot.Roll as sheet roll rz (about local Y).
// Keep angular rates in degrees per second even when they exceed a half turn.
FRotator FaceRotation(double Rx, double Rz) {
  return CyberlaneFxRot(0.0, Rx, Rz);
}

FCyberlaneFxMesh Shape(FName Pool, const FVector2D& At, float Base, float Life, const FLinearColor& Team, const FLinearColor& Accent,
                       float Intensity) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.At = CyberlaneCoords::MapToWorld(At.X, At.Y, Base);
  Mesh.Life = Life;
  Mesh.Team = Team;
  Mesh.Accent = Accent;
  Mesh.Intensity = Intensity;
  return Mesh;
}

void EmitWithOverrides(FCyberlaneFxRuntime& Fx, FCyberlaneFxMesh& Mesh, const TFunction<void(FCyberlaneFxMesh&)>& Overrides) {
  if (Overrides) {
    Overrides(Mesh);
  }
  Fx.Emit(Mesh);
}

FCyberlaneFxMesh Flame(const FVector2D& At, float Base, float Height, float Life, const FLinearColor& Team, bool bBoxed, float Intensity) {
  auto Mesh = Shape(FlamePool, At, Base, Life, Team, Candle, Intensity);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(0.72f * Height, Height, 1.f);
  // The top leans away from the camera so the flame is seen whole.
  Mesh.Rot = FaceRotation(-0.38f, 0.f);
  Mesh.P1 = bBoxed ? 1.f : 0.f;
  return Mesh;
}

void SizeChip(FCyberlaneFxMesh& Mesh, float Size, float EndWidth, float EndHeight, float Ease) {
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(Size, Size, 1.f);
  Mesh.Scale1 = CyberlaneCoords::ThreeToWorld(EndWidth, EndHeight, 1.f);
  Mesh.Ease = Ease;
}

void Tumble(FCyberlaneFxMesh& Mesh, float MaxSpin) {
  const float Angle = FMath::FRandRange(0.f, UE_PI);
  const float Spin = FMath::FRandRange(-MaxSpin, MaxSpin);
  // Rotate in the chip's upright face about map +Y.
  Mesh.Rot = FaceRotation(0.f, Angle);
  Mesh.Spin = FaceRotation(0.f, Spin);
}

FVector2D RadialDirection() {
  const float Angle = FMath::FRandRange(0.f, 2.f * UE_PI);
  return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
}
}  // namespace

// Extra.W stores the birth flash as a fraction of the mesh lifetime.
float FlashShare(float Life, float Strength) {
  return FMath::Min(0.6f, 0.07f * Strength / FMath::Max(Life, 0.04f));
}

void Slab(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float Base, float W, float Hgt, float Depth, float Yaw, const FLinearColor& Team,
          const TFunction<void(FCyberlaneFxMesh&)>& Overrides) {
  auto Mesh = Shape(SlabPool, At, Base, Life, Team, Bone, 1.1f);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(W, Hgt, Depth);
  Mesh.Rot = CyberlaneCoords::YawToRotator(Yaw);
  Mesh.P1 = Monolith;
  EmitWithOverrides(Fx, Mesh, Overrides);
}

void Standing(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float Base, float W, float Hgt, float Yaw, const FLinearColor& Team,
              float Grow, const TFunction<void(FCyberlaneFxMesh&)>& Overrides) {
  for (float Turn : {0.f, UE_PI / 2.f}) {
    auto Mesh = Shape(PanelPool, At, Base, Life, Team, Bone, 1.15f);
    Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(W, Hgt, 1.f);
    Mesh.Scale1 = CyberlaneCoords::ThreeToWorld(W * Grow, Hgt * Grow, 1.f);
    Mesh.Rot = CyberlaneCoords::YawToRotator(Yaw + Turn);
    Mesh.Ease = 2.2f;
    EmitWithOverrides(Fx, Mesh, Overrides);
  }
}

void Flames(FCyberlaneFxRuntime& Fx, TConstArrayView<FVector2D> Points, const FLinearColor& Team, const FFlameRowLook& Look) {
  for (int32 I = 0; I < Points.Num(); ++I) {
    const FVector2D& Point = Points[I];
    auto Mesh = Flame(Point, Look.Base, Look.Height, Look.Life, Team, Look.bBoxed, Look.Intensity);
    Mesh.Extra.X = FlamePhaseStep * I + FlamePhasePerMapX * Point.X;
    Mesh.Extra.Y = Look.LightOver * CyberlaneHushLayout::FlameTurn(I, Look.LightOrder);
    if (Look.OutFrom.IsSet()) {
      Mesh.Extra.Z = Look.OutFrom.GetValue() + Look.OutOver * CyberlaneHushLayout::FlameTurn(I, Look.OutOrder);
    }
    Fx.Emit(Mesh);
  }
}

void HeldFlame(FCyberlaneFxRuntime& Fx, int32 Tag, const FVector2D& At, float Base, float Height, bool bLit, const FLinearColor& Team, bool bBoxed) {
  auto Mesh = Flame(At, Base, Height, 0.09f, Team, bBoxed, 1.25f);
  Mesh.Mode = 1.f;  // Held under this tag.
  Mesh.Tag = Tag;
  Mesh.Extra.X = FlamePhaseStep * Tag;
  Mesh.Extra.Y = bLit ? 0.f : 2.f;  // An unlit flame stays an outline.
  Fx.Emit(Mesh);
}

void Chips(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector2D& Dir, int32 Count, const FLinearColor& Team, float Speed,
           float Spread) {
  const int32 Pieces = Fx.ScaledCount(Count);
  for (int32 I = 0; I < Pieces; ++I) {
    const float S = Speed * FMath::FRandRange(0.4f, 1.2f);
    const float Size = FMath::FRandRange(0.09f, 0.21f);
    const float Life = FMath::FRandRange(0.34f, 0.64f);
    const float X = FMath::FRandRange(-0.15f, 0.15f);
    const float Y = FMath::FRandRange(-0.15f, 0.15f);
    const float Lift = FMath::FRandRange(-0.2f, 0.2f);
    const float ScatterX = FMath::FRandRange(-0.5f, 0.5f);
    const float Up = FMath::FRandRange(0.4f, 2.6f);
    const float ScatterY = FMath::FRandRange(-0.5f, 0.5f);
    auto Mesh = Shape(ChipPool, At + FVector2D(X, Y), H + Lift, Life, Team, Bone, 1.2f);
    Mesh.Velocity = CyberlaneCoords::ThreeToWorld((Dir.X + ScatterX * Spread) * S, Up, (Dir.Y + ScatterY * Spread) * S);
    SizeChip(Mesh, Size, 0.25f * Size, 0.25f * Size, 1.4f);
    Tumble(Mesh, 4.f);
    Mesh.P1 = I % 3 == 0 ? Frame : Monolith;
    Mesh.Extra.W = FlashShare(Life);
    Fx.Emit(Mesh);
  }
}

void Dust(FCyberlaneFxRuntime& Fx, const FVector2D& At, float Radius, int32 Count) {
  const int32 Pieces = Fx.ScaledCount(Count);
  for (int32 I = 0; I < Pieces; ++I) {
    const FVector2D Dir = RadialDirection();
    const float R = Radius * FMath::FRandRange(0.3f, 1.0f);
    const float Size = FMath::FRandRange(0.10f, 0.22f);
    const float Life = FMath::FRandRange(0.45f, 0.80f);
    const float Height = FMath::FRandRange(0.1f, 0.3f);
    const float Up = FMath::FRandRange(0.15f, 0.45f);
    auto Mesh = Shape(ChipPool, At + Dir * (0.5f * R), Height, Life, Bone, Bone, 0.7f);
    Mesh.Velocity = CyberlaneCoords::ThreeToWorld(1.6f * Dir.X, Up, 1.6f * Dir.Y);
    SizeChip(Mesh, Size, 1.6f * Size, 0.3f * Size, 1.6f);
    Mesh.P1 = Frame;
    Fx.Emit(Mesh);
  }
}

void Embers(FCyberlaneFxRuntime& Fx, const FVector2D& At, float Radius, int32 Count, const FLinearColor& Team, float Life, float BaseY) {
  const int32 Pieces = Fx.ScaledCount(Count);
  for (int32 I = 0; I < Pieces; ++I) {
    const FVector2D Dir = RadialDirection();
    const float DiscSample = FMath::FRand();
    const float R = FMath::Sqrt(DiscSample) * Radius;
    const float Size = FMath::FRandRange(0.05f, 0.10f);
    const float EmberLife = Life * FMath::FRandRange(0.7f, 1.2f);
    const float Height = BaseY + FMath::FRandRange(0.f, 0.5f);
    const float DriftX = FMath::FRandRange(-0.15f, 0.15f);
    const float Up = FMath::FRandRange(0.45f, 1.15f);
    const float DriftY = FMath::FRandRange(-0.15f, 0.15f);
    auto Mesh = Shape(ChipPool, At + Dir * R, Height, EmberLife, Team, Candle, 1.5f);
    Mesh.Velocity = CyberlaneCoords::ThreeToWorld(DriftX, Up, DriftY);
    SizeChip(Mesh, Size, 0.4f * Size, 0.4f * Size, 1.2f);
    Tumble(Mesh, 1.f);
    Mesh.P1 = Monolith;
    Mesh.Extra.W = 0.9f;
    Fx.Emit(Mesh);
  }
}

void ImpactFlash(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Size) {
  auto Mesh = Shape(ChipPool, At, H, 0.07f, Candle, Candle, 2.2f);
  SizeChip(Mesh, 0.6f * Size, 1.5f * Size, 1.5f * Size, 2.f);
  Mesh.P1 = Monolith;
  Mesh.Extra.W = 0.6f;
  Fx.Emit(Mesh);
  CandleLight(Fx, At, H, 2.2f + Size, 2.4f, 0.12f, 0.008f, 5);
}

void CandleLight(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Radius, float Peak, float Life, float Attack, int32 Priority) {
  constexpr float CentimetresPerMetre = 100.f;
  Fx.LightBurst(Fx.Clock(), CyberlaneCoords::MapToWorld(At.X, At.Y, H), Candle, Radius * CentimetresPerMetre, Peak, Life, Attack, Priority);
}
}  // namespace HushShapes
