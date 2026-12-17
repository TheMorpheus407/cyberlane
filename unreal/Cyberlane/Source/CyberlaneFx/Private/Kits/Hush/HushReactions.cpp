// HUSH contact reactions and memorials, from docs/unreal/modules/fx/hush.md, section HushReactions.cpp.
// Browser reference: packages/client/src/game/hushFx/reactionFx.ts (lines 9-72).
#include "HushLayout.h"
#include "HushShapes.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr float Cm = 100.f;
constexpr float SecondsPerMillisecond = 0.001f;
constexpr float FrameStyle = 1.f;
constexpr float BareFlame = 0.f;
constexpr float CrackStyle = 1.f;
constexpr float PlaqueStyle = 5.f;
const FLinearColor Bone(FColor::FromHex(TEXT("ede6d8")));
const FLinearColor Candle(FColor::FromHex(TEXT("ffb85c")));
using EFlameOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder;

FVector2D GroundPoint(const FVector& At) {
  return FVector2D(At.X, At.Y) / Cm;
}

void Plate(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, FVector2D At, float Life, double Width, double Length, double Yaw, float Style,
           float Intensity, FVector4f Extra) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = TEXT("hush:plates");
  Mesh.At = FVector(At, 0.09) * Cm;
  Mesh.Scale0 = FVector(Width, Length, 1) * Cm;
  Mesh.Rot.Yaw = -FMath::RadiansToDegrees(Yaw);
  Mesh.Life = Life;
  Mesh.Team = Team;
  Mesh.Accent = Bone;
  Mesh.P1 = Style;
  Mesh.Intensity = Intensity;
  Mesh.Extra = Extra;
  Fx.Emit(Mesh);
}

// Slab supplies the final dimensions. Only the vertical axis grows.
void RiseFrom(FCyberlaneFxMesh& Mesh, double Height, float Ease) {
  Mesh.Scale1 = Mesh.Scale0;
  Mesh.Scale0.Z = Height * Cm;
  Mesh.Ease = Ease;
}

void ProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const auto Aim = CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const bool Down = Beat.Shape == TEXT("circle") || Beat.Shape == TEXT("nova");
  const float Width = Down ? 1.3f : 1.0f;
  const float Height = Down ? 0.8f : 1.25f;
  const FVector2D Target = GroundPoint(Beat.At);
  const FVector2D Stamp = Target - 0.25 * Aim.U;
  const float Contact = Beat.At.Z / Cm;
  HushShapes::Standing(Fx, 0.3f, Stamp, Contact - 0.5f * Height, 1.25f * Width, 1.25f * Height, Aim.Yaw, Beat.Team, 0.8f, [](FCyberlaneFxMesh& Mesh) {
    Mesh.P1 = FrameStyle;
    Mesh.Extra.X = 0.09f;
    Mesh.Extra.W = HushShapes::FlashShare(Mesh.Life);
    Mesh.Ease = 4.f;
  });
  if (Beat.bUltimate) {
    FCyberlaneFxMesh Flame;
    Flame.Pool = TEXT("hush:flames");
    Flame.At = Beat.At + FVector::UpVector * (0.95 * Cm);
    Flame.Life = 0.6f;
    Flame.Team = Beat.Team;
    Flame.Accent = Candle;
    Flame.Scale0 = FVector(0.4, 1, 0.55) * Cm;
    Flame.Rot = CyberlaneFxRot(0.0, -0.38);  // the sheet's rx: the top leans away from the camera
    Flame.P1 = BareFlame;
    Flame.Intensity = 1.3f;
    Flame.Extra = FVector4f(0.61f * Beat.Target, 0, 0.7f, 0);
    Fx.Emit(Flame);
  }
  HushShapes::ImpactFlash(Fx, Stamp, Contact, Beat.bUltimate ? 0.95f : 0.7f);
  HushShapes::Chips(Fx, Target, Contact, Down ? FVector2D::ZeroVector : Aim.U, Beat.bUltimate ? 9 : 6, Beat.Team, 4.2f, Down ? 2.f : 0.9f);
  HushShapes::Embers(Fx, Target, 0.8f, Beat.bUltimate ? 8 : 5, Beat.Team, 1.3f, 0.5f);
  HushShapes::CandleLight(Fx, Stamp, Contact, 2.6f, Beat.bUltimate ? 1.9f : 1.5f, 0.32f, 0.012f, 4);
  Fx.Push(Beat.Target, Beat.Now, {Aim.U, (Down ? 0.06f : 0.16f) * Cm, 0.f, 0.1f, 0.26f, 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, (Beat.bUltimate ? 55.f : 40.f) * SecondsPerMillisecond);
}

void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const auto Aim = CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const FVector2D Guard = GroundPoint(Beat.At) - 0.72 * Aim.U;
  const float Contact = Beat.At.Z / Cm;
  const FLinearColor& Attacker = Beat.Team;
  const bool Heavy = Beat.bHeavy;
  const float Height = Heavy ? 1.9f : 1.45f;
  HushShapes::Slab(Fx, Heavy ? 0.42f : 0.32f, Guard, 0.12f, Heavy ? 1.25f : 1.0f, Height, 0.16f, Aim.Yaw, Attacker, [Height](FCyberlaneFxMesh& Mesh) {
    RiseFrom(Mesh, 0.85f * Height, 4.f);
    Mesh.Extra.Z = 0.75f;
    Mesh.Extra.W = HushShapes::FlashShare(Mesh.Life);
    Mesh.Intensity = 1.15f;
  });
  if (Heavy) {
    Plate(Fx, Attacker, Guard, 0.7f, 1.5, 0.9, Aim.Yaw, CrackStyle, 1.0f, FVector4f(0.22f, 0.5f, 0, 0));
    HushShapes::Dust(Fx, Guard, 0.8f, 5);
  }
  HushShapes::ImpactFlash(Fx, Guard, Contact, Heavy ? 0.8f : 0.55f);
  HushShapes::Chips(Fx, Guard, Contact, -Aim.U, Heavy ? 7 : 4, Attacker, 3.2f, 1.3f);
  HushShapes::Embers(Fx, Guard, 0.6f, Heavy ? 5 : 3, Attacker, 1.1f, 0.6f);
  HushShapes::CandleLight(Fx, Guard, Contact, 2.2f, Heavy ? 1.4f : 1.0f, 0.28f, 0.012f, 2);
  Fx.Push(Beat.Target, Beat.Now, {Aim.U, (Heavy ? 0.05f : 0.025f) * Cm, 0.f, Heavy ? 0.03f : 0.015f, 0.3f, 0.18f});
}

void MemorialFlames(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, FVector2D Centre, double Spacing, float Height, float Base, float Life,
                    float OutFrom, float OutOver, EFlameOrder Order) {
  const auto Row = CyberlaneHushLayout::FlameRow(Centre, FVector2D(1, 0), Spacing);
  HushShapes::FFlameRowLook Look{};
  Look.Height = Height;
  Look.Base = Base;
  Look.Life = Life;
  Look.LightOver = 0.f;
  Look.OutFrom = OutFrom;
  Look.OutOver = OutOver;
  Look.OutOrder = Order;
  HushShapes::Flames(Fx, MakeArrayView(Row.GetData(), Row.Num()), Team, Look);
}

void DelayedEmbers(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, double Delay, FVector2D At, float Radius, int32 Count, float Life,
                   float Base) {
  Fx.Schedule(Beat.Now + Delay, [At, Radius, Count, Life, Base, Team = Beat.Team](FCyberlaneFxRuntime& Runtime) {
    HushShapes::Embers(Runtime, At, Radius, Count, Team, Life, Base);
  });
}

void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Victim = GroundPoint(Beat.At);
  constexpr float Life = 1.9f;
  Plate(Fx, Beat.Team, Victim + FVector2D(0, 0.2), Life, 3.2, 1.15, 0, PlaqueStyle, 1.2f, FVector4f(5, 0, 0, 0));
  MemorialFlames(Fx, Beat.Team, Victim + FVector2D(0, -0.75), 0.56, 0.62f, 0.08f, Life, 0.2f, 0.55f, EFlameOrder::InOrder);
  DelayedEmbers(Fx, Beat, 0.4, Victim + FVector2D(0, -0.6), 1.3f, 8, 1.8f, 0.5f);
  HushShapes::CandleLight(Fx, Victim + FVector2D(0, -0.3), 0.9f, 3.2f, 1.3f, 1.52f, 0.08f, 3);
}

void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Fallen = GroundPoint(Beat.At);
  constexpr float Life = 2.2f;
  HushShapes::Slab(Fx, Life, Fallen + FVector2D(0, -1.35), 0.02f, 1.5f, 1.7f, 0.3f, 0, Beat.Team, [](FCyberlaneFxMesh& Mesh) {
    RiseFrom(Mesh, 0.1, 3.f);
    Mesh.Intensity = 1.0f;
  });
  MemorialFlames(Fx, Beat.Team, Fallen + FVector2D(0, -1.3), 0.3, 0.42f, 1.76f, Life, 0.3f, 0.4f, EFlameOrder::OutsideIn);
  Plate(Fx, Beat.Team, Fallen + FVector2D(0, 1.25), Life, 3.0, 1.0, 0, PlaqueStyle, 1.0f, FVector4f(5, 0, 0, 0));
  DelayedEmbers(Fx, Beat, 0.3, Fallen + FVector2D(0, -1.2), 1.0f, 9, 2.0f, 1.2f);
  HushShapes::CandleLight(Fx, Fallen + FVector2D(0, -0.8), 1.2f, 3.4f, 1.2f, 1.54f, 0.1f, 3);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HushReactions) {
  Registry.Add(TEXT("hush.programHit"), FCyberlaneAbilityEntry{TEXT("hush"), &ProgramHit});
  Registry.Add(TEXT("hush.takeHit"), FCyberlaneAbilityEntry{TEXT("hush"), &TakeHit});
  Registry.Add(TEXT("hush.kill"), FCyberlaneAbilityEntry{TEXT("hush"), &Kill});
  Registry.Add(TEXT("hush.death"), FCyberlaneAbilityEntry{TEXT("hush"), &Death});
}
