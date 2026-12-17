// HUSH line cast and projectile effects from docs/unreal/modules/fx/hush.md, section HushLine.cpp.
// Browser reference: packages/client/src/game/hushFx/lineFx.ts, lines 10-69.
#include "HushLayout.h"
#include "HushSelfCast.h"
#include "HushShapes.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
namespace HushLine {
constexpr float Cm = 100.f;
constexpr double RiseStep = 0.022;
constexpr double GateInterval = 0.15;
constexpr float Frame = 1.f;
constexpr float Steps = 4.f;
constexpr float LanePattern = 4.f;
const FLinearColor Candle(FColor::FromHex(TEXT("ffb85c")));

FVector2D Ground(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

struct FCastLine {
  explicit FCastLine(const FCyberlaneFxBeat& Beat)
      : Aim(CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y)),
        Origin(Ground(Beat.Origin)),
        Muzzle(Ground(Beat.At)),
        Height(Beat.At.Z / Cm),
        Length(FMath::Max(1.5f, Beat.Length / Cm)),
        Width(FMath::Max(0.5f, Beat.Width / Cm)) {}

  CyberlaneHushLayout::FCyberlaneHushAim Aim;
  FVector2D Origin;
  FVector2D Muzzle;
  float Height;
  float Length;
  float Width;
};

void EmitPattern(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FName Pool, float Pattern, FVector2D Point, float Base,
                 FVector WorldAxesMetres, double Yaw, float Life, float Intensity, float ExtraX) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.P1 = Pattern;
  Mesh.At = FVector(Point.X, Point.Y, Base) * Cm;
  Mesh.Scale0 = WorldAxesMetres * Cm;
  Mesh.Rot.Yaw = -FMath::RadiansToDegrees(Yaw);
  Mesh.Life = Life;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Beat.Accent;
  Mesh.Intensity = Intensity;
  Mesh.Extra.X = ExtraX;
  Fx.Emit(Mesh);
}

void Lane(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FCastLine& Cast, float Life, float Intensity) {
  static const FName Pool(TEXT("hush:plates"));
  EmitPattern(Fx, Beat, Pool, LanePattern, Cast.Origin + 0.5 * Cast.Length * Cast.Aim.U, 0.088f, FVector(Cast.Width, Cast.Length, 1), Cast.Aim.Yaw,
              Life, Intensity, 5.f);
}

void Push(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Direction, float Slide, float Tilt, float Life, float Attack) {
  Fx.Push(Beat.Source, Beat.Now, FCyberlaneBodyPush{Direction, Slide * Cm, 0.f, Tilt, Life, Attack});
}

void EmitterBrace(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FCastLine& Cast, float Life, float Forward, float BaseOffset,
                  float Width, float Height, float Grow, float Rim, float Ease, bool bFlash) {
  HushShapes::Standing(Fx, Life, Cast.Muzzle + Forward * Cast.Aim.U, Cast.Height + BaseOffset, Width, Height, Cast.Aim.Yaw, Beat.Team, Grow,
                       [Rim, Ease, bFlash](FCyberlaneFxMesh& Mesh) {
                         Mesh.P1 = Frame;
                         Mesh.Extra.X = Rim;
                         Mesh.Ease = Ease;
                         if (bFlash) {
                           Mesh.Extra.W = HushShapes::FlashShare(Mesh.Life);
                         }
                       });
}

void CastLineAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastAnticipation(Fx, Beat);
    return;
  }
  const FCastLine Cast(Beat);
  const float Windup = Beat.Windup;
  Lane(Fx, Beat, Cast, Windup + 0.1f, 0.9f);
  EmitterBrace(Fx, Beat, Cast, Windup + 0.04f, 0.f, -0.45f, 1.1f, 0.9f, 0.62f, 0.08f, 2.f, false);
  HushShapes::CandleLight(Fx, Cast.Muzzle, Cast.Height, 2.2f, 0.9f, Windup + 0.1f, 0.8f * Windup, 2);
  Push(Fx, Beat, -Cast.Aim.U, 0.04f, 0.025f, Windup + 0.08f, 0.85f);
}

void CastLineRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastRelease(Fx, Beat);
    return;
  }
  const FCastLine Cast(Beat);
  const FVector2D U = Cast.Aim.U;
  Push(Fx, Beat, -U, 0.07f, 0.04f, 0.4f, 0.14f);
  Fx.Kick(Beat.Source, -U, 3.6f, 110.f);
  Lane(Fx, Beat, Cast, 0.7f, 1.25f);
  EmitterBrace(Fx, Beat, Cast, 0.34f, 0.3f, -0.95f, 0.8f, 1.9f, 1.12f, 0.1f, 3.5f, true);
  static const FName PanelPool(TEXT("hush:panels"));
  EmitPattern(Fx, Beat, PanelPool, Steps, Cast.Muzzle - 0.7 * U, Cast.Height - 0.25f, FVector(1.7, 1, 0.8), CyberlaneHushLayout::YawAlong(U.X, U.Y),
              0.36f, 1.2f, 5.f);

  const TArray<double> Distances = CyberlaneHushLayout::Procession(Cast.Length);
  for (int32 I = 0; I < Distances.Num(); ++I) {
    const float Tall = I % 2 == 0 ? 1.15f : 0.8f;
    HushShapes::Slab(Fx, 0.42f, Cast.Origin + Distances[I] * U, 0.02f, 0.92f * Cast.Width, Tall, 0.5f, Cast.Aim.Yaw, Beat.Team,
                     [I](FCyberlaneFxMesh& Mesh) {
                       Mesh.Delay = RiseStep * I;
                       Mesh.Scale1 = Mesh.Scale0;
                       Mesh.Scale0.Z = 0.06f * Cm;
                       Mesh.Ease = 4.f;
                       Mesh.Extra.W = HushShapes::FlashShare(Mesh.Life);
                       Mesh.Intensity = 1.2f;
                     });
  }
  HushShapes::CandleLight(Fx, Cast.Muzzle, Cast.Height, 3.0f, 1.8f, 0.36f, 0.012f, 4);
  Fx.Schedule(Beat.Now + 0.08, [Point = Cast.Origin + 0.6 * Cast.Length * U](FCyberlaneFxRuntime& Runtime) {
    HushShapes::CandleLight(Runtime, Point, 0.7f, 3.2f, 1.2f, 0.4f, 0.05f, 2);
  });
  HushShapes::Chips(Fx, Cast.Muzzle, Cast.Height, U, 8, Beat.Team, 5.f, 0.8f);
  Fx.Schedule(Beat.Now + 0.1, [Point = Cast.Origin + 0.5 * Cast.Length * U, Radius = 0.4f * Cast.Length,
                               Team = Beat.Team](FCyberlaneFxRuntime& Runtime) { HushShapes::Embers(Runtime, Point, Radius, 6, Team, 1.0f, 0.2f); });
}

void Projectile(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const auto Aim = CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const FVector2D Head = Ground(Beat.At);
  const float Height = Beat.At.Z / Cm;
  const int32 Tag = 5000 + Beat.Id;
  HushShapes::Slab(Fx, 0.09f, Head - 0.55 * Aim.U, Height - 0.32f, 0.5f, 0.64f, 1.1f, Aim.Yaw, Beat.Team, [Tag](FCyberlaneFxMesh& Mesh) {
    Mesh.Mode = 1.f;  // Held monolith.
    Mesh.Tag = Tag;
    Mesh.Intensity = 1.3f;
  });
  Fx.LightHold(Tag, Beat.At, Candle, 2.4f * Cm, 1.3f, 0.09f, 3);
  if (Beat.bShed && FMath::FloorToDouble(Beat.Now / GateInterval) != FMath::FloorToDouble((Beat.Now - 0.03) / GateInterval)) {
    HushShapes::Standing(Fx, 0.36f, Head - 0.5 * Aim.U, Height - 0.75f, 0.9f, 1.5f, Aim.Yaw, Beat.Team, 0.85f, [](FCyberlaneFxMesh& Mesh) {
      Mesh.P1 = Frame;
      Mesh.Extra.X = 0.08f;
      Mesh.Intensity = 0.95f;
    });
  }
}
}  // namespace HushLine
}  // namespace

CYBERLANE_REGISTER(Ability, HushLine) {
  Registry.Add(TEXT("hush.castLineAnticipation"), FCyberlaneAbilityEntry{TEXT("hush"), &HushLine::CastLineAnticipation});
  Registry.Add(TEXT("hush.castLineRelease"), FCyberlaneAbilityEntry{TEXT("hush"), &HushLine::CastLineRelease});
  Registry.Add(TEXT("hush.projectile"), FCyberlaneAbilityEntry{TEXT("hush"), &HushLine::Projectile});
}
