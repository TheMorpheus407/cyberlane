// The basic shot in flight: one camera-facing ribbon per projectile, with the silhouette of the shooting figure or
// the default bolt of Drones, structures, neutrals and turrets; a structure's bolt drags a tracer; the shot of a
// BITE holder burns. docs/unreal/modules/fx/shared.md, "ShotBolt.cpp"; Fx.md 7.1 (`shared.basicShot`).
// Browser reference: figureFx/boltShader.ts, vfxBolt.ts, attackPredict.ts:9-82, units.ts:369-418, 777-789,
// vfx.ts:226-253 (the tracer).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Shared/FigureFx.h"
#include "Shared/Particles.h"

namespace CyberlaneFxShotBolt {
namespace view = cl::view;
using CyberlaneFxRead::Metres;

const FName Pool(TEXT("shared:shotBolt"));
// Simultaneous basic shots: the browser had no bound; 64 holds a ten-player fight over two waves (the sheet).
constexpr int32 Capacity = 64;
// Under the ground seals and the shared particles, as the browser drew its predicted bolts (attackPredict.ts:25).
constexpr float Order = 6.f;
constexpr float DefaultStyle = -1.f;

using CyberlaneFxFigureFx::FSilhouette;

// A figure's bolt from the figures' one table (Shared/FigureFx.h); the default bolt for every other shooter.
const FSilhouette& SilhouetteOf(FName Figure) {
  static const FSilhouette Default{NAME_None, DefaultStyle, 1.60, 0.33, FLinearColor::White};
  const FSilhouette* Own = CyberlaneFxFigureFx::SilhouetteOf(Figure);
  return Own ? *Own : Default;
}

// The ribbon: its head at the instance's place (UV.x 1), its tail one unit behind along the shape's side axis,
// one unit wide. As a ribbon-billboard (FCyberlaneFxMesh::Axis) its width always faces the camera.
void Ribbon(FCyberlaneFxShape& Shape) {
  Shape.Positions = {FVector3f(-1.f, 0.f, -0.5f), FVector3f(0.f, 0.f, -0.5f), FVector3f(0.f, 0.f, 0.5f), FVector3f(-1.f, 0.f, 0.5f)};
  Shape.UVs = {FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f)};
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}

// A held piece is redrawn every frame and must outlive the frame in between, and not stay long once its shot is gone.
float HeldLife(const view::Frame& Frame) {
  return static_cast<float>(FMath::Clamp(2.5 * Frame.delta, 0.04, 0.15));
}

// A tag of a piece that belongs to one shot (0 means "no tag" to the pools).
int32 ShotTag(int32 Shot, int32 Piece) {
  const int32 Tag = static_cast<int32>(HashCombineFast(GetTypeHash(Shot), GetTypeHash(Piece)));
  return Tag != 0 ? Tag : 1;
}

void SharedBasicShot(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const view::Frame& Frame = CyberlaneFxFrame();
  const view::Entity* Shot = Frame.find(Beat.Id);
  if (!Shot || Shot->kind != view::EntityKind::Projectile) return;
  const view::Entity* Shooter = Frame.find(Shot->sourceId);
  const bool bFromStructure = !Shooter && CyberlaneFxRead::FindStructure(Frame, Shot->sourceId);
  const bool bFigure = Shooter && Shooter->kind == view::EntityKind::Operative;
  const FSilhouette& Look = SilhouetteOf(bFigure ? CyberlaneFxRead::Name(Shooter->subtype) : NAME_None);
  const bool bBite = Shooter && CyberlaneFxRead::HasBuff(*Shooter, "BITE");
  const bool bPredicted = Shot->predicted && Beat.bOwn;

  // The target: its place, and whether the own Operative's shot will take 15 % of it ("amplified").
  const view::Entity* Target = Frame.find(Shot->targetId);
  const view::Structure* TargetStructure = Target ? nullptr : CyberlaneFxRead::FindStructure(Frame, Shot->targetId);
  const float TargetIntegrity = Target ? Target->maxIntegrity : TargetStructure ? TargetStructure->maxIntegrity : 0.f;
  const bool bAmplified = Beat.bOwn && TargetIntegrity > 0.f && Frame.self.attackDamage >= 0.15f * TargetIntegrity;

  // The long axis: an own predicted shot flies flat along its direction; a shot entity looks at its target at
  // 0.65 m (a structure's bolt at 0.9 m).
  FVector Axis = Beat.Dir.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
  if (!bPredicted && (Target || TargetStructure)) {
    const FVector Aim = CyberlaneFxRead::Point(Target ? Target->pos : TargetStructure->pos, bFromStructure ? 0.9 : 0.65);
    Axis = (Aim - Beat.At).GetSafeNormal(UE_SMALL_NUMBER, Axis);
  }

  // Its length grows over the first moments of the flight.
  double Grown = 1.0;
  if (bPredicted) {
    Grown = FMath::Min(1.0, (0.12 + FVector::Dist(Beat.At, Beat.Origin) / Metres(1.0)) / Look.Length) * (bAmplified ? 1.2 : 1.0);
  } else if (!bFromStructure) {
    Grown = FMath::Min(1.0, 0.12 + Beat.Since * 14.0);
  }

  FCyberlaneFxMesh Bolt;
  Bolt.Pool = Pool;
  Bolt.Tag = ShotTag(Beat.Id, 0);
  Bolt.Life = HeldLife(Frame);
  Bolt.At = Beat.At;
  Bolt.bBillboard = true;
  Bolt.Axis = Axis;
  Bolt.Scale0 = FVector(Metres(Look.Length * Grown), 100.0, Metres(Look.Width * (bAmplified ? 1.65 : 1.0)));
  Bolt.Team = Beat.Team;
  Bolt.Accent = Look.Accent;
  Bolt.Mode = Look.Style;
  Bolt.P1 = bPredicted && bBite ? 1.f : 0.f;
  Bolt.Extra = FVector4f(0.f, 0.f, Shot->presence, 0.f);
  Bolt.Intensity = 1.4f;
  Fx.Emit(Bolt);

  using CyberlaneFxParticles::FPiece;
  if (bBite && !bPredicted) {
    // The burn of a BITE holder's shot (units.ts:265-267, 411-417: a ball of 0.30 m at the head and a cone of
    // radius 0.16 m and length 0.70 m pointing back, centred 0.45 m behind it, #ff6a2a at 0.6): as a glow and a
    // flame that narrows to the back, whose light the engine blooms.
    static const FLinearColor Fire = CyberlaneFxRead::Hex(TEXT("ff6a2a"));
    static const FName Glow(TEXT("shared:particleGlow")), Flame(TEXT("shared:particleStreak"));
    FPiece Ball;
    Ball.Pool = Glow;
    Ball.At = Beat.At;
    Ball.Size = 0.30;
    Ball.Colour = Fire;
    Ball.Alpha = 0.6f;
    Ball.Life = Bolt.Life;
    Ball.Tag = ShotTag(Beat.Id, 1);
    CyberlaneFxParticles::Billboard(Fx, Ball);
    FPiece Cone = Ball;
    Cone.Pool = Flame;
    Cone.At = Beat.At - Axis * Metres(0.45);
    Cone.Size = 0.35;
    Cone.Tall = 0.16;
    Cone.Tag = ShotTag(Beat.Id, 2);
    CyberlaneFxParticles::Along(Fx, Cone, Axis);
  }
  if (!bFromStructure) return;

  // A structure's bolt drags a tracer along the way it came: 1.5 m long, centred 0.75 m behind the head.
  const FVector Came = (Beat.At - Beat.Origin).GetSafeNormal(UE_SMALL_NUMBER, Axis);
  static const FName Streak(TEXT("shared:particleStreak"));
  FPiece Tracer;
  Tracer.Pool = Streak;
  Tracer.At = Beat.At - Came * Metres(0.75);
  Tracer.Size = 0.75;
  Tracer.Tall = bBite ? 0.16 : 0.11;
  Tracer.Colour = Beat.Team;
  Tracer.Alpha = 0.95f;
  Tracer.Life = Bolt.Life;
  Tracer.Tag = ShotTag(Beat.Id, 3);
  CyberlaneFxParticles::Along(Fx, Tracer, Came);
}
}  // namespace CyberlaneFxShotBolt

CYBERLANE_REGISTER(FxPool, SharedShotBolt) {
  using namespace CyberlaneFxShotBolt;
  Registry.Add(Pool, {Capacity, Order, false, TEXT("Shared/ShotBolt"), &Ribbon});
}

CYBERLANE_REGISTER(Ability, SharedShotBolt) {
  Registry.Add(TEXT("shared.basicShot"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxShotBolt::SharedBasicShot});
}
