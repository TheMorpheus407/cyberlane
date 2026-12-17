// HALO drawing helpers from docs/unreal/modules/fx/halo.md, section "HaloDraw.cpp".
// Browser reference: packages/client/src/game/haloFx/draw.ts, lines 9-27 and 41-299.
#include "HaloDraw.h"

#include "CyberlaneFxRuntime.h"

namespace HaloDraw {
namespace {
constexpr double Cm = 100.0;
const FLinearColor Cobalt = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("2f5bff")));
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

FVector WorldPoint(const FVector2D& At, double H) {
  return FVector(At.X, At.Y, H) * Cm;
}

// MeshPools composes sheet Euler angles directly via CyberlaneFxRot: Yaw = -ry, Pitch = rx, Roll = rz.
FRotator Orientation(float Yaw, float Rx = 0, float Rz = 0) {
  return CyberlaneFxRot(Yaw, Rx, Rz);
}

FCyberlaneFxMesh Piece(FName Pool, float Life, FVector At, const FLinearColor& Team, float Hdr, float Mode, int32 Tag = 0) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.At = At;
  Mesh.Team = Team;
  Mesh.Accent = Cobalt;
  Mesh.Intensity = Hdr;
  Mesh.Mode = Mode;
  Mesh.Tag = Tag;
  return Mesh;
}

void Rings(FCyberlaneFxRuntime& Runtime, float Life, FVector At, FRotator Rot, float Radius, const FLinearColor& Team, const FRingOpts& Opts) {
  static const FName Pool(TEXT("halo:rings"));
  auto Mesh = Piece(Pool, Life, At, Team, Opts.Hdr, Opts.Mode, Opts.Tag);
  const float Start = Opts.From * Radius;
  Mesh.Scale0 = FVector(Start, Start, 1) * Cm;
  Mesh.Scale1 = FVector(Radius, Radius, 1) * Cm;
  Mesh.Ease = Opts.EasePower;
  Mesh.Rot = Rot;
  Mesh.P1 = Opts.Count;
  Mesh.Extra = FVector4f(Opts.Span, Opts.GapAt, Opts.Weight, Opts.Pool);
  Runtime.Emit(Mesh);
}

void Bars(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Extent, float Height, const FLinearColor& Team, const FBarOpts& Opts,
          bool bRow) {
  static const FName RingPool(TEXT("halo:bars"));
  static const FName RowPool(TEXT("halo:barRow"));
  const int32 Mode = Opts.Mode.Get(bRow ? 2 : 0);
  auto Mesh = Piece(bRow ? RowPool : RingPool, Life, WorldPoint(At, 0.03), Team, Opts.Hdr, Mode, Opts.Tag);
  Mesh.Scale0 = FVector(Extent, bRow ? 1 : Extent, Height) * Cm;
  Mesh.Rot = Orientation(Opts.Yaw);
  Mesh.P1 = bRow ? ROW_BARS : RING_BARS;
  Mesh.Extra = FVector4f(Opts.Level, bRow ? 1 : 0, 0, 0);
  Runtime.Emit(Mesh);
}
}  // namespace

FAim AimOf(float Dx, float Dy) {
  const FVector2D Delta(Dx, Dy);
  const double Length = Delta.Size();
  const FVector2D U = Delta / (Length > 0 ? Length : 1);
  return {U, FVector2D(U.Y, -U.X), static_cast<float>(FMath::Atan2(U.X, U.Y))};
}

void Wave(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Length, float Width, const FLinearColor& Team,
          const FWaveOpts& Opts) {
  static const FName Pool(TEXT("halo:wave"));
  auto Mesh = Piece(Pool, Life, WorldPoint(At, H), Team, Opts.Hdr, Opts.Mode, Opts.Tag);
  Mesh.Scale0 = FVector(Width, FMath::Max(0.05f, Length), 1) * Cm;
  Mesh.Rot = Orientation(Yaw, -Opts.Pitch, Opts.Roll);
  Mesh.P1 = FMath::Max(1.f, Length * Opts.PerMetre);
  Mesh.Extra = FVector4f(Opts.Amp, Opts.Overtone, Opts.Packet, 0);
  Runtime.Emit(Mesh);
}

void GroundRings(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, const FLinearColor& Team, const FRingOpts& Opts) {
  Rings(Runtime, Life, WorldPoint(At, Opts.H), Orientation(Opts.Yaw), Radius, Team, Opts);
}

void StandingRings(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Radius, const FLinearColor& Team,
                   const FRingOpts& Opts) {
  const FRotator Rot = Orientation(FMath::Sin(Yaw) * RING_TURN, RING_FACE_CAMERA);
  Rings(Runtime, Life, WorldPoint(At, H), Rot, Radius, Team, Opts);
}

void Spot(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, float Height, const FLinearColor& Team,
          const FSpotOpts& Opts) {
  static const FName Pool(TEXT("halo:spot"));
  auto Mesh = Piece(Pool, Life, WorldPoint(At, 0.02), Team, Opts.Hdr, Opts.Shafts, Opts.Tag);
  const float End = Opts.RadiusEnd.Get(Radius);
  Mesh.Scale0 = FVector(Radius, Radius, Height) * Cm;
  Mesh.Scale1 = FVector(End, End, Height) * Cm;
  Mesh.Ease = 2.0f;
  Mesh.Rot = Orientation(0, Opts.LeanX, Opts.LeanZ);
  Mesh.P1 = Opts.bHeld ? 1 : 0;
  Mesh.Extra.X = Opts.Dim;
  Runtime.Emit(Mesh);
}

void BarRing(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float Radius, float Height, const FLinearColor& Team,
             const FBarOpts& Opts) {
  Bars(Runtime, Life, At, Radius, Height, Team, Opts, false);
}

void BarRow(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float HalfWidth, float Height, const FLinearColor& Team,
            const FBarOpts& Opts) {
  Bars(Runtime, Life, At, HalfWidth, Height, Team, Opts, true);
}

void Arc(FCyberlaneFxRuntime& Runtime, float Life, const FVector2D& At, float H, float Yaw, float Radius, const FLinearColor& Team,
         const FArcOpts& Opts) {
  static const FName Pool(TEXT("halo:arc"));
  auto Mesh = Piece(Pool, Life, WorldPoint(At, H), Team, Opts.Hdr, Opts.Mode);
  const float Side = Opts.Side < 0 ? -1.f : 1.f;
  const float Start = 0.9f * Radius;
  Mesh.Scale0 = FVector(Side * Start, Start, 1) * Cm;
  Mesh.Scale1 = FVector(Side * Radius, Radius, 1) * Cm;
  Mesh.Ease = 3.0f;
  Mesh.Rot = Orientation(Yaw, 0, Opts.Bank * Side);
  Mesh.Spin.Yaw = -FMath::RadiansToDegrees(Opts.Swing * Side / FMath::Max(0.05f, Life));
  Mesh.P1 = Opts.Turns;
  Runtime.Emit(Mesh);
}

void Glints(FCyberlaneFxRuntime& Runtime, const FVector2D& At, float H, const FLinearColor& Team, int32 Count, float Speed, const FVector* Dir,
            float ConeSpread, float Size) {
  constexpr float GlintHdr = 1.9f;
  const int32 ScaledCount = Runtime.ScaledCount(Count);
  // SparkBurst owns the every-third diamond and every-ninth white core.
  Runtime.SparkBurst(WorldPoint(At, H), Silver, Team, ScaledCount, Speed * Cm, Dir, ConeSpread, Size * GLINT_SIZE, GlintHdr);
}

FSpan SpanOf(const FVector& A, const FVector& B) {
  const FVector Delta = B - A;
  return {static_cast<float>(FMath::Atan2(Delta.X, Delta.Y)), static_cast<float>(FMath::Atan2(Delta.Z, Delta.Size2D())),
          static_cast<float>(Delta.Size())};
}

void WaveBetween(FCyberlaneFxRuntime& Runtime, float Life, const FVector& A, const FVector& B, float Width, const FLinearColor& Team,
                 const FWaveOpts& Opts) {
  const FSpan Span = SpanOf(A, B);
  FWaveOpts AlongSpan = Opts;
  AlongSpan.Pitch = Span.Pitch;
  Wave(Runtime, Life, FVector2D(A), A.Z, Span.Yaw, Span.Length, Width, Team, AlongSpan);
}

void CablePiece(FCyberlaneFxRuntime& Runtime, const FVector& A, const FVector& B, const FLinearColor& Team, int32 Tag, float Thick, float Hdr) {
  const FSpan Span = SpanOf(A, B);
  if (Span.Length < 0.02f) {
    return;
  }
  static const FName Pool(TEXT("halo:cable"));
  auto Mesh = Piece(Pool, CABLE_HOLD, A * Cm, Team, Hdr, 0, Tag);
  Mesh.Scale0 = FVector(CABLE_WIDTH, Span.Length, 1) * Cm;
  Mesh.Rot = Orientation(Span.Yaw, -Span.Pitch);
  constexpr float WindingsPerMetre = 26;
  Mesh.P1 = Span.Length * WindingsPerMetre;
  Mesh.Extra = FVector4f(1, 0.3f + 0.6f * FMath::Clamp(Thick, 0.f, 1.f), 0, 0);
  Runtime.Emit(Mesh);
}
}  // namespace HaloDraw
