// HUSH's target lock and release, from docs/unreal/modules/fx/hush.md, section HushTarget.cpp.
// Browser reference: packages/client/src/game/hushFx/targetFx.ts:9-39.
#include "HushLayout.h"
#include "HushSelfCast.h"
#include "HushShapes.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace HushTarget {
namespace {
constexpr double Cm = 100.0;
constexpr float Frame = 1.f;
constexpr float Grille = 2.f;
constexpr float Stamp = 0.f;
constexpr float Lane = 4.f;

FVector2D Ground(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

void PushCaster(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Dir, float Slide, float Tilt, float Life, float Attack) {
  FCyberlaneBodyPush Push;
  Push.Dir = Dir;
  Push.Slide = Slide * Cm;
  Push.Tilt = Tilt;
  Push.Life = Life;
  Push.Attack = Attack;
  Fx.Push(Beat.Source, Beat.Now, Push);
}

void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastAnticipation(Fx, Beat);
    return;
  }

  const FVector2D Target = Ground(Beat.Aim);
  const auto Aim = CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const float Windup = Beat.Windup;
  const float FrameLife = Windup + 0.03f;
  constexpr float OpenHeight = 2.5f;
  constexpr float CloseScale = 0.625f;
  static_assert(OpenHeight * CloseScale == 1.5625f);
  HushShapes::Standing(Fx, FrameLife, Target, 0.05f, 2.0f, OpenHeight, Aim.Yaw, Beat.Team, CloseScale, [](FCyberlaneFxMesh& Mesh) {
    Mesh.P1 = Frame;
    Mesh.Extra.X = 0.1f;
    Mesh.Ease = 2.4f;
  });

  const auto Row = CyberlaneHushLayout::FlameRow(Target, FVector2D(1, 0), 0.3);
  HushShapes::FFlameRowLook Look{};
  Look.Height = 0.36f;
  Look.Base = 2.42f;
  Look.Life = Windup + 0.3f;
  Look.LightOver = 0.95f * Windup / Look.Life;
  Look.LightOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder::InOrder;
  Look.OutFrom = 0.9f;
  HushShapes::Flames(Fx, MakeArrayView(Row.GetData(), Row.Num()), Beat.Team, Look);

  PushCaster(Fx, Beat, Aim.U, 0.f, 0.1f, Windup + 0.16f, 0.6f);
  HushShapes::CandleLight(Fx, Target, 1.4f, 2.4f, 0.9f, Windup + 0.1f, 0.9f * Windup, 2);

  FCyberlaneFxMesh Panel;
  Panel.Pool = TEXT("hush:panels");
  Panel.At = Beat.At;
  Panel.At.Z -= 0.25 * Cm;
  Panel.Life = FrameLife;
  Panel.Scale0 = FVector(0.5, 1, 0.5) * Cm;
  Panel.Scale1 = FVector(0.32, 1, 0.32) * Cm;
  Panel.Team = Beat.Team;
  Panel.Accent = Beat.Accent;
  Panel.P1 = Frame;
  Panel.Extra.X = 0.06f;
  Panel.Intensity = 1.1f;
  Fx.Emit(Panel);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastRelease(Fx, Beat);
    return;
  }

  const FVector2D Target = Ground(Beat.Aim);
  const FVector2D Origin = Ground(Beat.Origin);
  const double Distance = (Target - Origin).Size();
  const auto Aim = CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
  Fx.Kick(Beat.Source, Aim.U, 3.6f, 100.f);
  PushCaster(Fx, Beat, -Aim.U, 0.05f, 0.03f, 0.34f, 0.15f);

  auto StandingFlash = [&](float Life, float Base, float Width, float Height, float Grow, float Picture, float Detail) {
    HushShapes::Standing(Fx, Life, Target, Base, Width, Height, Aim.Yaw, Beat.Team, Grow, [Picture, Detail](FCyberlaneFxMesh& Mesh) {
      Mesh.P1 = Picture;
      Mesh.Extra.X = Detail;  // Frame border width or grille pitch in metres.
      Mesh.Extra.W = HushShapes::FlashShare(Mesh.Life);
      if (Picture == Frame) {
        Mesh.Intensity = 1.3f;
        Mesh.Ease = 3.f;
      } else {
        Mesh.Extra.Y = 1.f;  // Every grille opening is lit.
      }
    });
  };
  StandingFlash(0.4f, 0.05f, 1.25f, 2.0f, 1.05f, Frame, 0.1f);
  StandingFlash(0.32f, 0.3f, 1.0f, 1.44f, 1.0f, Grille, 0.2f);

  auto EmitPlate = [&](const FVector2D& Centre, double Height, double Width, double Length, float Life, float Picture, float Intensity, float Detail,
                       float Heat) {
    FCyberlaneFxMesh Mesh;
    Mesh.Pool = TEXT("hush:plates");
    Mesh.At = FVector(Centre.X, Centre.Y, Height) * Cm;
    Mesh.Scale0 = FVector(Width, Length, 1) * Cm;
    Mesh.Rot.Yaw = -FMath::RadiansToDegrees(Aim.Yaw);
    Mesh.Team = Beat.Team;
    Mesh.Accent = Beat.Accent;
    Mesh.Life = Life;
    Mesh.P1 = Picture;
    Mesh.Intensity = Intensity;
    Mesh.Extra.X = Detail;  // Stamp lattice pitch or number of lane divisions.
    Mesh.Extra.W = Heat;
    Fx.Emit(Mesh);
  };
  EmitPlate(Target, 0.09, 1.9, 1.9, 0.9f, Stamp, 1.25f, 0.27f, 1.f);
  if (Distance > 1.6) {
    EmitPlate((Origin + Target) / 2.0, 0.088, 0.34, Distance - 1.4, 0.4f, Lane, 1.1f, 9.f, 0.f);
  }

  HushShapes::Chips(Fx, Target, 1.1f, Aim.U, 9, Beat.Team, 4.5f);
  Fx.Schedule(Beat.Now + 0.08,
              [Target, Team = Beat.Team](FCyberlaneFxRuntime& Runtime) { HushShapes::Embers(Runtime, Target, 0.9f, 6, Team, 1.0f, 0.5f); });
  HushShapes::CandleLight(Fx, Target, 1.2f, 3.0f, 2.0f, 0.4f, 0.012f, 4);
  HushShapes::CandleLight(Fx, Ground(Beat.At), Beat.At.Z / Cm, 2.2f, 1.2f, 0.26f, 0.012f, 2);
}
}  // namespace
}  // namespace HushTarget

CYBERLANE_REGISTER(Ability, HushTarget) {
  Registry.Add(TEXT("hush.castTargetAnticipation"), FCyberlaneAbilityEntry{TEXT("hush"), &HushTarget::Anticipation});
  Registry.Add(TEXT("hush.castTargetRelease"), FCyberlaneAbilityEntry{TEXT("hush"), &HushTarget::Release});
}
