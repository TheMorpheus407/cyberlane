// OMA's drafting palette and pooled drawing helpers, from fx/oma.md, "OmaDraft.cpp".
// Browser reference: omaFx/draft.ts (7-15, 41-117).
#include "OmaDraft.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"

namespace CyberlaneOma {
const FLinearColor Sky = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#6fc0ff")));
const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#f3e6c8")));
const FLinearColor Brass = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ffcf8a")));

namespace {
constexpr float SheetHeight = 0.094f;
constexpr double MinLineLength = 0.05;
constexpr double MarkTilt = 0.3 * UE_DOUBLE_PI;

const FName SheetsPool(TEXT("oma:sheets"));
const FName LinesPool(TEXT("oma:lines"));
const FName MarksPool(TEXT("oma:marks"));

// Ground points arrive in world centimetres. The pool shapes span local X and Y,
// while the shader keeps the drafting dimensions in metres.
FCyberlaneFxMesh DraftMesh(FName Pool, const FLinearColor& Team, float Life, const FVector2D& Point, float Height, float Width, float Length,
                           float Mode, float Intensity, double Delay) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.At = FVector(Point, 0) + CyberlaneCoords::MapToWorld(0, 0, Height);
  Mesh.Scale0 = CyberlaneCoords::ThreeToWorld(Width, 1, Length);
  Mesh.Team = Team;
  Mesh.Accent = Sky;
  Mesh.Life = Life;
  Mesh.Delay = Delay;
  Mesh.Mode = Mode;
  Mesh.Intensity = Intensity;
  return Mesh;
}

void EmitLine(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& At, float BaseHeight, float Width, float Length,
              const FRotator& Rotation, float Mode, float Intensity, double Delay) {
  FCyberlaneFxMesh Mesh = DraftMesh(LinesPool, Team, Life, At, BaseHeight, Width, Length, Mode, Intensity, Delay);
  Mesh.Rot = Rotation;
  Mesh.Extra = FVector4f(Width, Length, 0, 0);
  Fx.Emit(Mesh);
}

FCyberlaneFxMesh MarkMesh(const FLinearColor& Team, float Life, const FVector2D& At, float Height, float Size, float Mode, float Intensity,
                          double Delay, float Level) {
  FCyberlaneFxMesh Mesh = DraftMesh(MarksPool, Team, Life, At, Height, Size, Size, Mode, Intensity, Delay);
  // MeshPools turns about local X (width) by Rot.Pitch via CyberlaneFxRot.
  Mesh.Rot = CyberlaneFxRot(0.0, MarkTilt);
  Mesh.Extra = FVector4f(Level, Size, 0, 0);
  return Mesh;
}
}  // namespace

void Sheet(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& Centre, float Radius, float Mode,
           const FCyberlaneOmaSheetOptions& Options, double Delay) {
  const float Width = Options.HalfWidth.Get(Radius);
  FCyberlaneFxMesh Mesh = DraftMesh(SheetsPool, Team, Life, Centre, SheetHeight, Width, Radius, Mode, Options.Intensity, Delay);
  Mesh.Rot = CyberlaneCoords::YawToRotator(Options.Yaw);
  Mesh.P1 = Options.Flag;
  Mesh.Extra = FVector4f(Options.Ex0, Radius, Options.Ex2.Get(Options.HalfWidth.Get(0.f)), 0);
  Mesh.Tag = Options.Tag;
  Fx.Emit(Mesh);
}

void Line(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& From, const FVector2D& To, float Height, float Width,
          float Mode, float Intensity, double Delay) {
  const FVector2D Span = CyberlaneCoords::WorldToMap(FVector(To - From, 0));
  const double Length = Span.Size();
  if (Length < MinLineLength) {
    return;
  }
  const FRotator Rotation = CyberlaneCoords::YawToRotator(FMath::Atan2(Span.X, Span.Y));
  EmitLine(Fx, Team, Life, From, Height, Width, Length, Rotation, Mode, Intensity, Delay);
}

void StandingLine(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& At, float BaseHeight, float Height, float Width,
                  float Mode, float Intensity) {
  // Turn the strip's local +Y toward world +Z about its width (X) via sheet pitch -pi/2.
  const FRotator Upright = CyberlaneFxRot(0.0, -UE_DOUBLE_HALF_PI);
  EmitLine(Fx, Team, Life, At, BaseHeight, Width, Height, Upright, Mode, Intensity, 0);
}

void Mark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& At, float Height, float Size, float Mode, float Intensity,
          double Delay) {
  const FCyberlaneFxMesh Mesh = MarkMesh(Team, Life, At, Height, Size, Mode, Intensity, Delay, 0);
  Fx.Emit(Mesh);
}

void HeldMark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, const FVector2D& At, float Height, float Size, float Mode, int32 Tag, float Level,
              float Intensity) {
  FCyberlaneFxMesh Mesh = MarkMesh(Team, 0.09f, At, Height, Size, Mode, Intensity, 0, Level);
  Mesh.P1 = 1;
  Mesh.Tag = Tag;
  Fx.Emit(Mesh);
}
}  // namespace CyberlaneOma
