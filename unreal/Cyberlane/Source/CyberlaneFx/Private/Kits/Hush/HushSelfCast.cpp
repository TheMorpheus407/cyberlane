// HUSH self casts and ultimates, from docs/unreal/modules/fx/hush.md, section HushSelfCast.cpp.
// Browser reference: packages/client/src/game/hushFx/selfCastFx.ts.
#include "HushSelfCast.h"
#include "HushShapes.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr float Cm = 100.f;
// The final candle burst in the release recipe has its own ultimate lifetime.
constexpr float UltimateCandleLife = 0.875f;
constexpr float CrownHeight = 2.62f;
constexpr float Frame = 1.f;
constexpr float Circle = 2.f;
constexpr float Crack = 1.f;
const FVector2D RowAxis(1, 0);
const FLinearColor Candle(FColor::FromHex(TEXT("ffb85c")));
const FLinearColor Bone(FColor::FromHex(TEXT("ede6d8")));

FVector2D GroundPoint(const FCyberlaneFxBeat& Beat) {
  return FVector2D(Beat.Origin.X, Beat.Origin.Y) / Cm;
}

void CastFrame(FCyberlaneFxRuntime& Fx, const FVector2D& Origin, const FLinearColor& Team, float Life, float Width, float Grow, float Ease,
               bool bFlash) {
  HushShapes::Standing(Fx, Life, Origin, 0.02f, Width, 2.9f, 0.f, Team, Grow, [=](FCyberlaneFxMesh& Mesh) {
    Mesh.P1 = Frame;
    Mesh.Ease = Ease;
    Mesh.Extra.X = 0.12f;
    Mesh.Extra.W = bFlash ? HushShapes::FlashShare(Life) : 0.f;
  });
}

void Crown(FCyberlaneFxRuntime& Fx, const FVector2D& Origin, const FLinearColor& Team, float Spacing, const HushShapes::FFlameRowLook& Look) {
  const auto Row = CyberlaneHushLayout::FlameRow(Origin, RowAxis, Spacing);
  HushShapes::Flames(Fx, MakeArrayView(Row.GetData(), Row.Num()), Team, Look);
}

void Plate(FCyberlaneFxRuntime& Fx, const FVector2D& Origin, const FLinearColor& Team, float Height, float Life, float Span, float Pattern,
           float Intensity, FVector4f Extra, float Delay = 0.f) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = TEXT("hush:plates");
  Mesh.At = FVector(Origin, Height) * Cm;
  Mesh.Team = Team;
  Mesh.Accent = Bone;
  Mesh.Life = Life;
  Mesh.Delay = Delay;
  Mesh.Scale0 = FVector(Span, Span, 1.f) * Cm;
  Mesh.P1 = Pattern;
  Mesh.Intensity = Intensity;
  Mesh.Extra = Extra;
  Fx.Emit(Mesh);
}

void Monolith(FCyberlaneFxRuntime& Fx, const FVector2D& Point, const FLinearColor& Team, int32 Index, float Height, float Hold, bool bUltimate) {
  HushShapes::Slab(Fx, Hold, Point, 0.02f, bUltimate ? 0.9f : 0.6f, Height, 0.5f, 0.f, Team, [=](FCyberlaneFxMesh& Mesh) {
    Mesh.Scale1 = Mesh.Scale0;
    Mesh.Scale0.Z = 0.1f * Cm;
    Mesh.Ease = 5.f;
    Mesh.Extra.W = HushShapes::FlashShare(Hold);
    Mesh.Intensity = 1.2f;
  });

  FCyberlaneFxMesh Flame;
  Flame.Pool = TEXT("hush:flames");
  Flame.At = FVector(Point, Height + 0.02f) * Cm;
  Flame.Team = Team;
  Flame.Accent = Candle;
  Flame.Delay = 0.06f;
  Flame.Life = Hold - 0.06f;
  Flame.Scale0 = FVector(bUltimate ? 0.792f : 0.504f, 1.f, bUltimate ? 1.1f : 0.7f) * Cm;
  Flame.Rot = CyberlaneFxRot(0.0, -0.38);  // the sheet's rx: the top leans away from the camera
  Flame.Intensity = 1.35f;
  Flame.Extra = FVector4f(0.37f * Index, 0.08f, 0.8f + 0.03f * Index, 0.f);
  Fx.Emit(Flame);
  HushShapes::CandleLight(Fx, Point + FVector2D(0, 0.5), 0.6f * Height, 3.0f, bUltimate ? 1.5f : 1.0f, Hold, 0.03f, 2);
}
}  // namespace

void CyberlaneHushSelfCastAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Origin = GroundPoint(Beat);
  const float Windup = Beat.Windup;
  const bool bUltimate = Beat.bUltimate;
  CastFrame(Fx, Origin, Beat.Team, Windup + 0.05f, bUltimate ? 2.6f : 2.1f, bUltimate ? 0.5f : 0.6f, 2.2f, false);

  HushShapes::FFlameRowLook Look{};
  Look.Height = 0.4f;
  Look.Base = CrownHeight;
  Look.Life = Windup + 0.14f;
  Look.LightOver = 0.95f * Windup / Look.Life;
  Look.LightOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder::InOrder;
  Crown(Fx, Origin, Beat.Team, 0.34f, Look);

  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(0, -1);
  Push.Tilt = 0.03f;
  Push.Life = Windup + 0.1f;
  Push.Attack = 0.9f;
  Fx.Push(Beat.Source, Beat.Now, Push);
  HushShapes::CandleLight(Fx, Origin, 1.6f, bUltimate ? 3.4f : 2.8f, bUltimate ? 1.2f : 0.9f, Windup + 0.2f, 0.8f * Windup, 3);
}

void CyberlaneHushSelfCastRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Origin = GroundPoint(Beat);
  const bool bUltimate = Beat.bUltimate;
  const FLinearColor Team = Beat.Team;
  const float R = FMath::Max(2.6f, Beat.Radius == 0.f ? 2.8f : Beat.Radius / Cm);
  const float Hold = bUltimate ? 1.25f : 0.8f;

  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(0, 1);
  Push.Tilt = 0.04f;
  Push.Lift = 0.03f * Cm;
  Push.Life = 0.5f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Source, Beat.Now, Push);
  Fx.Kick(Beat.Source, Push.Dir, bUltimate ? 6.5f : 4.2f, bUltimate ? 160.f : 120.f);
  CastFrame(Fx, Origin, Team, 0.3f, 1.3f, 1.9f, 3.5f, true);
  Plate(Fx, Origin, Team, 0.09f, Hold + 0.5f, 2.f * R, Circle, 1.3f, FVector4f(1, 0, 0, 0));

  const float Spacing = FMath::Min(1.5f, 1.7f * R / 4.f);
  const FVector2D Behind = Origin - FVector2D(0, FMath::Min(0.72f * R, 2.6f));
  const auto Row = CyberlaneHushLayout::FlameRow(Behind, RowAxis, Spacing);
  for (int32 I = 0; I < Row.Num(); ++I) {
    const int32 StepsFromCentre = FMath::Abs(I - 2);
    const float Mid = 1.f - StepsFromCentre / 2.f;
    const float Height = (bUltimate ? 2.3f : 1.3f) + (bUltimate ? 1.2f : 0.6f) * Mid;
    const float Delay = 0.045f * StepsFromCentre;
    Fx.Schedule(Beat.Now + Delay, [Point = Row[I], Team, I, Height, Hold, bUltimate](FCyberlaneFxRuntime& Runtime) {
      Monolith(Runtime, Point, Team, I, Height, Hold, bUltimate);
    });
  }

  HushShapes::FFlameRowLook Look{};
  Look.Height = 0.56f;
  Look.Base = CrownHeight;
  Look.Life = 0.7f;
  Look.OutFrom = 0.45f;
  Look.OutOver = 0.3f;
  Look.OutOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder::OutsideIn;
  Look.Intensity = 1.5f;
  Crown(Fx, Origin, Team, 0.38f, Look);

  if (bUltimate) {
    Plate(Fx, Origin, Team, 0.092f, 1.2f, 1.8f * R, Crack, 1.0f, FVector4f(0.25f * R, 0.3f, 0, 0), 0.05f);
    HushShapes::Chips(Fx, Origin, 1.2f, FVector2D::ZeroVector, 16, Team, 6.5f, 2.0f);
  }
  HushShapes::Dust(Fx, Origin, R, bUltimate ? 18 : 10);
  Fx.Schedule(Beat.Now + 0.15f, [Origin, R, bUltimate, Team](FCyberlaneFxRuntime& Runtime) {
    HushShapes::Embers(Runtime, Origin, 0.9f * R, bUltimate ? 22 : 10, Team, bUltimate ? 1.8f : 1.2f, 0.3f);
  });
  HushShapes::CandleLight(Fx, Origin, 1.4f, R + 2.2f, bUltimate ? 2.6f : 1.8f, bUltimate ? UltimateCandleLife : 0.56f, 0.012f, 5);
  Fx.LightBurst(Beat.Now, FVector(Origin, 0.5f) * Cm, Team, (R + 0.8f) * Cm, 1.1f, 0.5f, 0.02f, 3);
}

// Register the exported recipes directly so every ultimate shape shares these same functions.
CYBERLANE_REGISTER(Ability, HushSelfCast) {
  Registry.Add(TEXT("hush.castSelfAnticipation"), FCyberlaneAbilityEntry{TEXT("hush"), CyberlaneHushSelfCastAnticipation});
  Registry.Add(TEXT("hush.castSelfRelease"), FCyberlaneAbilityEntry{TEXT("hush"), CyberlaneHushSelfCastRelease});
}
