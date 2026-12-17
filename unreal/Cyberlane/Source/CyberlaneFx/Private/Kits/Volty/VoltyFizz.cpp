// The helpers of VOLTY's beat files (VoltyFizz.h). docs/unreal/modules/fx/volty.md, "VoltyFizz.cpp".
// Browser reference: voltyFx/fizz.ts:9-18, 45-175.
#include "Kits/Volty/VoltyFizz.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxSparks.h"

namespace VoltyFizz {
namespace {
constexpr double CmPerMetre = 100.0;
/** Height of ground sheets over the road, above the Programs' own telegraphs. */
constexpr double SheetHeight = 0.096;
/** The tilt that turns a flat sign towards the match camera (the sheet's pitch about the sign's side axis). */
constexpr double FaceCamera = 0.3 * UE_DOUBLE_PI;
constexpr float HeldMarkLife = 0.09f;
constexpr float StandingBoltIntensity = 1.3f;

const FName SheetPool(TEXT("volty:sheets"));
const FName BoltPool(TEXT("volty:bolts"));
const FName MarkPool(TEXT("volty:marks"));

FVector World(FVector2D Ground, double Height) {
  return CyberlaneCoords::MapToWorld(Ground.X, Ground.Y, Height);
}

// One instance of a flat unit shape: Across metres on its side axis, Along metres on its forward axis.
FCyberlaneFxMesh Piece(FName Pool, const FLinearColor& Team, float Life, FVector2D At, double Height, double Across, double Along, float Mode,
                       float Intensity) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.At = World(At, Height);
  Mesh.Scale0 = FVector(Across, Along, 1.0) * CmPerMetre;
  Mesh.Team = Team;
  Mesh.Accent = Spark();
  Mesh.Mode = Mode;
  Mesh.Intensity = Intensity;
  return Mesh;
}

FCyberlaneFxMesh BoltPiece(const FLinearColor& Team, float Life, FVector2D At, double Height, double Width, double Length, float Mode, bool bTravels,
                           float Intensity) {
  FCyberlaneFxMesh Mesh = Piece(BoltPool, Team, Life, At, Height, Width, Length, Mode, Intensity);
  Mesh.P1 = bTravels ? 1.f : 0.f;
  Mesh.Extra = FVector4f(static_cast<float>(Width), static_cast<float>(Length), 0.f, 0.f);
  return Mesh;
}

FCyberlaneFxMesh MarkPiece(const FLinearColor& Team, float Life, FVector2D At, double Height, double Size, float Mode, float Intensity) {
  FCyberlaneFxMesh Mesh = Piece(MarkPool, Team, Life, At, Height, Size, Size, Mode, Intensity);
  Mesh.Rot = CyberlaneFxRot(0.0, FaceCamera);
  return Mesh;
}

void EmitFizz(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, double Spread, int32 Count, const FLinearColor& Colour, float Rise) {
  const FLinearColor Colours[] = {Colour, Spark(), White()};
  FRandomStream& Random = Fx.Random();
  const int32 Sparks = Fx.ScaledCount(Count);
  TArray<FCyberlaneSparkSpec, TInlineAllocator<32>> Specs;
  Specs.Reserve(Sparks);
  for (int32 Index = 0; Index < Sparks; ++Index) {
    const double Angle = Random.FRandRange(0.f, 2.f * UE_PI);
    const FVector2D Outward(FMath::Cos(Angle), FMath::Sin(Angle));
    const double Distance = Spread * FMath::Sqrt(Random.FRand());
    FCyberlaneSparkSpec& Bubble = Specs.AddDefaulted_GetRef();
    Bubble.Kind = ECyberlaneSpark::Ember;
    Bubble.Origin = World(At + Outward * Distance, Height + (Random.FRand() - 0.3) * 0.3);
    Bubble.Velocity = FVector(0.5 * Outward.X, 0.5 * Outward.Y, Rise * (0.5 + Random.FRand())) * CmPerMetre;
    Bubble.Colour = Colours[Index % 3];
    Bubble.Size = Random.FRandRange(0.07f, 0.15f) * CmPerMetre;
    Bubble.Life = Random.FRandRange(0.45f, 0.90f);
    Bubble.Hdr = 1.9f;
    Bubble.Gravity = -1.1f * CmPerMetre;
    Bubble.Drag = 1.4f;
  }
  Fx.Sparks().Emit(Specs);
}
}  // namespace

const FLinearColor& Spark() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ecffa8")));
  return Colour;
}
const FLinearColor& White() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("f6fbff")));
  return Colour;
}
const FLinearColor& BreakRed() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff3b5c")));
  return Colour;
}

FAim AimOf(const FVector& Along) {
  FAim Aim;
  const FVector2D Ground(Along.X, Along.Y);
  if (Ground.SizeSquared() > UE_SMALL_NUMBER) Aim.U = Ground.GetSafeNormal();
  Aim.N = FVector2D(Aim.U.Y, -Aim.U.X);
  Aim.Yaw = FMath::Atan2(Aim.U.X, Aim.U.Y);
  return Aim;
}

void Sheet(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D Centre, double Radius, float Mode, const FSheetLook& Look) {
  FCyberlaneFxMesh Mesh = Piece(SheetPool, Team, Life, Centre, SheetHeight, Look.HalfWidth.Get(Radius), Radius, Mode, Look.Intensity);
  Mesh.Rot = CyberlaneFxRot(Look.Yaw);
  Mesh.P1 = Look.Flag;
  Mesh.Extra = FVector4f(Look.Ex0, static_cast<float>(Radius), Look.Ex2.Get(static_cast<float>(Look.HalfWidth.Get(0.0))), 0.f);
  Mesh.Tag = Look.Tag;
  Mesh.Delay = Look.Delay;
  Fx.Emit(Mesh);
}

void Bolt(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D From, FVector2D To, double Height, double Width, float Mode,
          const FBoltLook& Look) {
  const FVector2D Span = To - From;
  const double Length = Span.Size();
  if (Length < 0.05) return;
  FCyberlaneFxMesh Mesh = BoltPiece(Team, Life, From, Height, Width, Length, Mode, Look.bTravels, Look.Intensity);
  Mesh.Rot = CyberlaneFxRot(FMath::Atan2(Span.X, Span.Y));
  Mesh.Tag = Look.Tag;
  Mesh.Delay = Look.Delay;
  Fx.Emit(Mesh);
}

void StandingBolt(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D At, double BaseHeight, double Height, double Width,
                  float Mode, bool bTravels, double Delay) {
  FCyberlaneFxMesh Mesh = BoltPiece(Team, Life, At, BaseHeight, Width, Height, Mode, bTravels, StandingBoltIntensity);
  // Pitched so that its length points straight up: its plane then faces along the map's north-south, towards the camera.
  Mesh.Rot = CyberlaneFxRot(0.0, -UE_DOUBLE_HALF_PI);
  Mesh.Delay = Delay;
  Fx.Emit(Mesh);
}

void Mark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D At, double Height, double Size, float Mode, const FMarkLook& Look) {
  FCyberlaneFxMesh Mesh = MarkPiece(Team, Life, At, Height, Size, Mode, Look.Intensity);
  const double End = Size * Look.Grow;
  Mesh.Scale1 = FVector(End, End, 1.0) * CmPerMetre;
  Mesh.Velocity = FVector(Look.Drift.X, Look.Drift.Y, Look.Rise) * CmPerMetre;
  Mesh.Extra.X = Look.Seed;
  Mesh.Delay = Look.Delay;
  Fx.Emit(Mesh);
}

void HeldMark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, FVector2D At, double Height, double Size, float Mode, int32 Tag, float Intensity) {
  FCyberlaneFxMesh Mesh = MarkPiece(Team, HeldMarkLife, At, Height, Size, Mode, Intensity);
  Mesh.P1 = 1.f;
  Mesh.Tag = Tag;
  Fx.Emit(Mesh);
}

void Fizz(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, double Spread, int32 Count, const FLinearColor& Colour, float Rise, double Delay) {
  if (Delay <= 0.0) {
    EmitFizz(Fx, At, Height, Spread, Count, Colour, Rise);
    return;
  }
  // The spark pool has no delay of its own.
  Fx.Schedule(Fx.Clock() + Delay, [=](FCyberlaneFxRuntime& Later) { EmitFizz(Later, At, Height, Spread, Count, Colour, Rise); });
}

void Zap(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, FVector2D U, int32 Count, const FLinearColor& Colour, float Speed) {
  const FVector Along(U.X, U.Y, 0.3);
  Fx.SparkBurst(World(At, Height), Colour, Spark(), Fx.ScaledCount(Count), Speed * CmPerMetre, &Along, 0.9f, 1.3f, 1.8f);
}

void Flare(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, double Size, float Life, float Hdr) {
  Fx.StarFlare(World(At, Height), White(), static_cast<float>(Size * CmPerMetre), Life, Hdr);
}

void Light(FCyberlaneFxRuntime& Fx, const FLinearColor& Colour, FVector2D At, double Height, double Radius, float Peak, float Life, float Attack,
           int32 Priority, double Delay) {
  Fx.LightBurst(Fx.Clock() + Delay, World(At, Height), Colour, static_cast<float>(Radius * CmPerMetre), Peak, Life, Attack, Priority);
}

void HeldLight(FCyberlaneFxRuntime& Fx, int32 Tag, FVector2D At, double Height, double Radius, float Intensity, float Ttl, int32 Priority) {
  Fx.LightHold(Tag, World(At, Height), Spark(), static_cast<float>(Radius * CmPerMetre), Intensity, Ttl, Priority);
}

void Knock(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FVector2D U, const FKnock& Motion) {
  FCyberlaneBodyPush Push;
  Push.Dir = U;
  Push.Slide = static_cast<float>(Motion.Slide * CmPerMetre);
  Push.Lift = static_cast<float>(Motion.Lift * CmPerMetre);
  Push.Tilt = Motion.Tilt;
  Push.Life = Motion.Life;
  Push.Attack = 0.2f;
  Fx.Push(Unit, Fx.Clock(), Push);
  Fx.HitStop(Unit, Fx.Clock(), Motion.HitStop);
}

void Kick(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Along, float Pixels, float Milliseconds) {
  if (Beat.bOwn) Fx.Kick(Beat.Source, Along, Pixels, Milliseconds);
}

}  // namespace VoltyFizz
