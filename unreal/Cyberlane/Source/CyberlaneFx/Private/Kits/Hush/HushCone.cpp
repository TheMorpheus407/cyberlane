// HUSH cone anticipation and release, from docs/unreal/modules/fx/hush.md, section HushCone.cpp.
// Browser reference: packages/client/src/game/hushFx/coneFx.ts, lines 11–69.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HushLayout.h"
#include "HushSelfCast.h"
#include "HushShapes.h"

namespace {
constexpr double Cm = 100.0;
constexpr float Swing = 0.15f;
constexpr double Overshoot = 0.1;
constexpr float Settle = 0.09f;
constexpr float StandOpen = 0.36f;
constexpr double LeafHeight = 1.9;
constexpr double HingeOffset = 0.35;  // Both leaves hinge this far forward of the caster, as specified by Leaf.
constexpr float SectorPattern = 3.f;
constexpr float DoorPattern = 3.f;

struct FCone {
  explicit FCone(const FCyberlaneFxBeat& Beat)
      : Origin(Beat.Origin.X / Cm, Beat.Origin.Y / Cm),
        Aim(CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y)),
        Reach(FMath::Max(1.5, Beat.Radius / Cm)),
        Half(Beat.AngleDegrees * UE_DOUBLE_PI / 360.0) {}

  FVector2D Origin;
  CyberlaneHushLayout::FCyberlaneHushAim Aim;
  double Reach;
  double Half;
};

FCyberlaneFxMesh ConeMesh(const FCyberlaneFxBeat& Beat, const FVector2D& At, double Height, double Yaw, float Life, float Intensity) {
  FCyberlaneFxMesh Mesh;
  Mesh.At = FVector(At, Height) * Cm;
  Mesh.Rot.Yaw = -FMath::RadiansToDegrees(Yaw);
  Mesh.Team = Beat.Team;
  Mesh.Accent = Beat.Accent;
  Mesh.Life = Life;
  Mesh.Intensity = Intensity;
  return Mesh;
}

void Sector(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FCone& Cone, float Life, float Intensity) {
  auto Mesh = ConeMesh(Beat, Cone.Origin, 0.088, Cone.Aim.Yaw, Life, Intensity);
  Mesh.Pool = TEXT("hush:plates");
  const double Diameter = 2.0 * Cone.Reach;
  Mesh.Scale0 = FVector(Diameter, Diameter, 1.0) * Cm;
  Mesh.P1 = SectorPattern;
  Mesh.Extra.X = Cone.Half;
  Fx.Emit(Mesh);
}

void Leaf(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FVector2D& Hinge, double Length, float Delay, float Life, double Yaw,
          double Turn) {
  if (Life <= 0.f) return;
  auto Mesh = ConeMesh(Beat, Hinge, 0.02, Yaw, Life, 1.2f);
  Mesh.Pool = TEXT("hush:leaves");
  Mesh.Delay = Delay;
  Mesh.Scale0 = FVector(Length, 1.0, LeafHeight) * Cm;
  Mesh.Spin.Yaw = -FMath::RadiansToDegrees(Turn / Life);
  Mesh.P1 = DoorPattern;
  Fx.Emit(Mesh);
}

void CastConeAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastAnticipation(Fx, Beat);
    return;
  }
  const FCone Cone(Beat);
  const float Windup = Beat.Windup;
  const float SectorLife = Windup + 0.1f;
  Sector(Fx, Beat, Cone, SectorLife, 0.85f);

  const FVector2D Hinge = Cone.Origin + HingeOffset * Cone.Aim.U;
  const double Length = 0.94 * Cone.Reach;
  const float SwingFor = FMath::Min(Swing, Windup);
  const float CrossedFor = Windup - SwingFor;
  for (const int32 Side : {1, -1}) {
    const auto Angles = CyberlaneHushLayout::LeafSwing(Cone.Aim.Yaw, Cone.Half, Side);
    const double Past = Angles.To + Overshoot * Side;
    if (CrossedFor > 0.02f) {
      Leaf(Fx, Beat, Hinge, Length, 0.f, CrossedFor, Angles.From, 0.0);
    }
    Leaf(Fx, Beat, Hinge, Length, CrossedFor, SwingFor, Angles.From, Past - Angles.From);
    Leaf(Fx, Beat, Hinge, Length, Windup, Settle, Past, Angles.To - Past);
    Leaf(Fx, Beat, Hinge, Length, Windup + Settle, StandOpen, Angles.To, 0.0);
  }
  HushShapes::CandleLight(Fx, Cone.Origin + 0.6 * Cone.Aim.U, 1.2f, 2.2f, 0.8f, SectorLife, 0.8f * Windup, 2);
}

void CastConeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastRelease(Fx, Beat);
    return;
  }
  const FCone Cone(Beat);
  const FVector2D& U = Cone.Aim.U;
  FCyberlaneBodyPush Push;
  Push.Dir = U;
  Push.Slide = 0.08 * Cm;
  Push.Tilt = 0.05f;
  Push.Life = 0.42f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Source, Beat.Now, Push);
  Fx.Kick(Beat.Source, U, 4.0f, 110.f);
  Sector(Fx, Beat, Cone, 0.75f, 1.25f);

  for (const int32 Side : {1, -1}) {
    const double EdgeYaw = Cone.Aim.Yaw + Side * Cone.Half;
    const FVector2D Edge(FMath::Sin(EdgeYaw), FMath::Cos(EdgeYaw));
    HushShapes::CandleLight(Fx, Cone.Origin + 0.6 * Cone.Reach * Edge, 1.0f, 2.6f, 1.4f, 0.45f, 0.02f, 2);
    HushShapes::Chips(Fx, Cone.Origin + 0.8 * Cone.Reach * Edge, 1.2f, Edge, 4, Beat.Team, 3.5f, 0.8f);
  }
  HushShapes::Chips(Fx, Cone.Origin + 0.5 * Cone.Reach * U, 1.0f, U, 8, Beat.Team, 5.5f, 1.6f);
  const FVector2D DebrisCentre = Cone.Origin + 0.6 * Cone.Reach * U;
  HushShapes::Dust(Fx, DebrisCentre, 0.5 * Cone.Reach, 8);
  HushShapes::Embers(Fx, DebrisCentre, 0.45 * Cone.Reach, 10, Beat.Team, 1.4f, 0.3f);
  HushShapes::CandleLight(Fx, Cone.Origin + 0.8 * U, 1.2f, 3.2f, 1.8f, 0.36f, 0.012f, 4);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HushCone) {
  Registry.Add(TEXT("hush.castConeAnticipation"), FCyberlaneAbilityEntry{TEXT("hush"), &CastConeAnticipation});
  Registry.Add(TEXT("hush.castConeRelease"), FCyberlaneAbilityEntry{TEXT("hush"), &CastConeRelease});
}
