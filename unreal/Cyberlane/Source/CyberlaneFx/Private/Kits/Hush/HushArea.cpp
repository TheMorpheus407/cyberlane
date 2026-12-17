// HUSH circle anticipation and release, from docs/unreal/modules/fx/hush.md, section HushArea.cpp.
// Browser reference: packages/client/src/game/hushFx/areaFx.ts, lines 10-49.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HushLayout.h"
#include "HushSelfCast.h"
#include "HushShapes.h"

namespace {
constexpr float Cm = 100.f;
constexpr float Hang = 2.7f;
constexpr float Fall = 0.09f;
constexpr float FallSpeed = (Hang - 0.12f) / Fall;
// Keep the exact landing height and verify the sheet's speed rounded to hundredths of a metre per second.
static_assert(static_cast<int32>(FallSpeed* Cm + 0.5f) == static_cast<int32>(28.67f * Cm + 0.5f));
constexpr float CrackWidthInRadii = 1.7f;  // Impact crack plate width from hush.md, line 481.
constexpr float GrilleWidthInRadii = 1.25f;
constexpr float CirclePicture = 2.f;
constexpr float CrackPicture = 1.f;
constexpr float GrillePicture = 2.f;

struct FCircle {
  FVector2D Aim;
  float Radius;
  FLinearColor Team;
  FLinearColor Bone;

  explicit FCircle(const FCyberlaneFxBeat& Beat)
      : Aim(FVector2D(Beat.Aim) / Cm), Radius(FMath::Max(0.8f, Beat.Radius / Cm)), Team(Beat.Team), Bone(Beat.Accent) {}

  void Grille(FCyberlaneFxRuntime& Fx, float Life, float VerticalSpeed, float Lit, bool bHeld) const {
    const float Size = GrilleWidthInRadii * Radius;
    FCyberlaneFxMesh Mesh;
    Mesh.Pool = TEXT("hush:panels");
    Mesh.Life = Life;
    // The upright panel pivots on its foot. Its top lies toward map -Y after the turn.
    Mesh.At = FVector(Aim.X, Aim.Y + Size / 2, Hang) * Cm;
    Mesh.Scale0 = FVector(Size, 1, Size) * Cm;
    Mesh.Rot = CyberlaneFxRot(0.0, -UE_DOUBLE_HALF_PI);  // the sheet's rx -pi/2: laid flat, its top towards map -y
    Mesh.Velocity.Z = VerticalSpeed * Cm;
    Mesh.Team = Team;
    Mesh.Accent = Bone;
    Mesh.P1 = GrillePicture;
    Mesh.Intensity = 1.1f;
    Mesh.Mode = bHeld ? 1.f : 0.f;
    Mesh.Extra = FVector4f(Size / 7, Lit, 0.8f, bHeld ? 0.f : HushShapes::FlashShare(Life));
    Fx.Emit(Mesh);
  }

  void Plate(FCyberlaneFxRuntime& Fx, float Height, float Life, float Width, float Picture, float Intensity, float ExtraX, float ExtraY = 0.f) const {
    FCyberlaneFxMesh Mesh;
    Mesh.Pool = TEXT("hush:plates");
    Mesh.At = FVector(Aim, Height) * Cm;
    Mesh.Life = Life;
    Mesh.Scale0 = FVector(Width, Width, 1) * Cm;
    Mesh.Team = Team;
    Mesh.Accent = Bone;
    Mesh.P1 = Picture;
    Mesh.Intensity = Intensity;
    Mesh.Extra = FVector4f(ExtraX, ExtraY, 0, 0);
    Fx.Emit(Mesh);
  }
};

void CastCircleAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastAnticipation(Fx, Beat);
    return;
  }
  const FCircle Circle(Beat);
  const float W = Beat.Windup;
  Circle.Plate(Fx, 0.088f, W + 0.08f, 2 * Circle.Radius, CirclePicture, 0.95f, 0.f);
  Circle.Grille(Fx, W + 0.01f, 0.f, 0.25f, true);
  HushShapes::CandleLight(Fx, Circle.Aim, 1.6f, Circle.Radius + 1.2f, 0.8f, W + 0.12f, 0.8f * W, 2);

  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(Beat.Dir);
  Push.Lift = 0.05f * Cm;
  Push.Life = W + 0.06f;
  Push.Attack = 0.85f;
  Fx.Push(Beat.Source, Beat.Now, Push);
}

void CastCircleRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastRelease(Fx, Beat);
    return;
  }
  const FCircle Circle(Beat);
  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(Beat.Dir);
  Push.Tilt = 0.07f;
  Push.Slide = 0.04f * Cm;
  Push.Life = 0.45f;
  Push.Attack = 0.18f;
  Fx.Push(Beat.Source, Beat.Now, Push);
  Fx.Kick(Beat.Source, FVector2D(0, 1), 5.2f, 130.f);

  Circle.Grille(Fx, Fall, -FallSpeed, 1.f, false);
  Fx.Schedule(Beat.Now + Fall, [Circle](FCyberlaneFxRuntime& Runtime) {
    const float R = Circle.Radius;
    Circle.Plate(Runtime, 0.09f, 1.4f, 2 * R, CirclePicture, 1.3f, 1.f);
    Circle.Plate(Runtime, 0.092f, 1.1f, CrackWidthInRadii * R, CrackPicture, 1.0f, 0.22f * R, 0.35f);

    for (int32 Sy : {-1, 1}) {
      const float Height = Sy < 0 ? 1.5f : 0.5f;
      for (int32 Sx : {-1, 1}) {
        const FVector2D Corner = Circle.Aim + FVector2D(Sx, Sy) * (0.66f * R);
        HushShapes::Slab(Runtime, 0.6f, Corner, 0.02f, 0.3f, Height, 0.3f, 0.f, Circle.Team, [](FCyberlaneFxMesh& Post) {
          Post.Scale1 = Post.Scale0;
          Post.Scale0.Z = 0.08f * Cm;
          Post.Ease = 4.f;
          Post.Extra.W = HushShapes::FlashShare(Post.Life);
          Post.Intensity = 1.2f;
        });
      }
    }

    HushShapes::FFlameRowLook Flames;
    Flames.Height = 0.95f;
    Flames.Base = 0.05f;
    Flames.Life = 1.25f;
    Flames.LightOver = 0.16f;
    Flames.OutFrom = 0.62f;
    Flames.OutOver = 0.22f;
    const auto Rim = CyberlaneHushLayout::RimPoints(Circle.Aim, R, 5);
    HushShapes::Flames(Runtime, Rim, Circle.Team, Flames);

    HushShapes::Dust(Runtime, Circle.Aim, 1.1f * R, 14);
    const double ImpactTime = Runtime.Clock();
    Runtime.Schedule(ImpactTime + 0.1, [Circle](FCyberlaneFxRuntime& EmberRuntime) {
      HushShapes::Embers(EmberRuntime, Circle.Aim, Circle.Radius, 9, Circle.Team, 1.3f, 0.25f);
    });
    HushShapes::CandleLight(Runtime, Circle.Aim, 1.0f, R + 1.8f, 2.1f, 0.55f, 0.012f, 4);
    Runtime.LightBurst(ImpactTime, FVector(Circle.Aim, 0.5f) * Cm, Circle.Team, (R + 0.8f) * Cm, 1.0f, 0.4f, 0.02f, 2);
  });
}
}  // namespace

CYBERLANE_REGISTER(Ability, HushArea) {
  Registry.Add(TEXT("hush.castCircleAnticipation"), {TEXT("hush"), &CastCircleAnticipation});
  Registry.Add(TEXT("hush.castCircleRelease"), {TEXT("hush"), &CastCircleRelease});
}
