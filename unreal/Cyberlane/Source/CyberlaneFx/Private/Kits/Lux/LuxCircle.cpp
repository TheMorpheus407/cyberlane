// LUX's circle cast, from "LuxCircle.cpp" in docs/unreal/modules/fx/lux.md and the kit table in Fx.md.
// Browser counterpart: luxFx/spotlightFx.ts, lines 1-79.
#include "LuxMarks.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"

namespace {
constexpr float Cm = 100.f;
const FLinearColor Pearl(FColor::FromHex(TEXT("fff4e4")));
const FLinearColor Champagne(FColor::FromHex(TEXT("f2d39b")));
// Quad half-sizes relative to the cast radius (LuxCircle.cpp, iris and landing ring).
constexpr float IrisRadiusScale = 1.08f;
constexpr float LandingRingScale = 1.09f;

const FName Applicator(TEXT("applicator"));

float CircleRadius(const FCyberlaneFxBeat& Beat) {
  return FMath::Max(1.2f, Beat.Radius / Cm);  // the beat gives centimetres
}

FVector AtHeight(const FVector& Aim, float Height) {
  return FVector(Aim.X, Aim.Y, Height * Cm);
}

FVector CircleScale(float Radius, float Height = 1.f) {
  return FVector(Radius, Radius, Height) * Cm;
}

FCyberlaneFxMesh CircleMesh(const FCyberlaneFxBeat& Beat, FName Pool, float Life, float Height, FVector Scale, float Intensity) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.Life = Life;
  Mesh.At = AtHeight(Beat.Aim, Height);
  Mesh.Scale0 = Scale;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Champagne;
  Mesh.Intensity = Intensity;
  return Mesh;
}

void CircleAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAbilityRegistry().Find(TEXT("lux.castSelfAnticipation"))->Play(Fx, Beat);
    return;
  }
  const float Radius = CircleRadius(Beat);
  const float Windup = Beat.Windup;
  FCyberlaneFxMesh Ground = CircleMesh(Beat, TEXT("lux:ground"), Windup + 0.06f, 0.09f, CircleScale(Radius), 1.2f);
  Ground.Extra.X = 1.f;  // Hairlines only during wind-up.
  Fx.Emit(Ground);

  FCyberlaneFxMesh Iris = CircleMesh(Beat, TEXT("lux:flatGlyphs"), Windup + 0.04f, 0.1f, CircleScale(IrisRadiusScale * Radius), 1.1f);
  Iris.Spin = CyberlaneFxRot(1.2);  // the sheet's spin yaw 1.2 rad/s
  Iris.Mode = 1.f;
  Iris.P1 = 1.f;
  Iris.Extra = FVector4f(-1, 0.6f, 1, 0);
  Fx.Emit(Iris);

  // LuxMarks.cpp resolves the applicator socket for both the socket trail and the flare point.
  FCyberlaneFxTrail Trail;
  Trail.Mode = 0.f;
  Trail.HalfWidth = 0.08f * Cm;
  Trail.Record = Windup + 0.12f;
  Trail.Fade = 0.26f;
  Trail.Window = 0.4f;
  Trail.Team = Beat.Team;
  Trail.Accent = Champagne;
  Trail.Intensity = 1.25f;
  CyberlaneLuxStartTrail(Fx, Beat.Source, Applicator, Trail);

  FVector Muzzle;
  CyberlaneLuxSocketPoint(Fx, Beat.Source, Applicator, Beat.Origin, Muzzle);
  Fx.StarFlare(Muzzle, Pearl, 0.4f * Cm, Windup + 0.04f, 2.0f);
  CyberlaneLuxPipShutterAhead(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, Windup);
}

void CircleRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneAbilityRegistry().Find(TEXT("lux.castSelfRelease"))->Play(Fx, Beat);
    return;
  }
  const float Radius = CircleRadius(Beat);
  const FCyberlaneLuxAim Heading = CyberlaneLuxAimOf(Beat.Dir);
  Fx.Kick(Beat.Source, Heading.U, 3.6f, 100.f);

  const FCyberlaneFxMesh Cone = CircleMesh(Beat, TEXT("lux:cones"), 0.75f, 0.02f, CircleScale(0.97f * Radius, 6.5f), 1.6f);
  Fx.Emit(Cone);
  const FCyberlaneFxMesh Ground = CircleMesh(Beat, TEXT("lux:ground"), 1.0f, 0.09f, CircleScale(Radius), 1.35f);
  Fx.Emit(Ground);

  FCyberlaneFxMesh Ring = CircleMesh(Beat, TEXT("lux:flatGlyphs"), 0.42f, 0.11f, CircleScale(0.45f * Radius), 1.6f);
  Ring.Scale1 = CircleScale(LandingRingScale * Radius);
  Ring.Extra = FVector4f(0, 0.8f, 1, 0);
  Ring.Ease = 4.f;
  Fx.Emit(Ring);

  CyberlaneLuxSparkle(Fx, AtHeight(Beat.Aim, 0.4f), FMath::Min(1.6f, 0.5f * Radius), 0.16f);
  CyberlaneLuxPipFlash(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, true);
  CyberlaneLuxGlitter(Fx, AtHeight(Beat.Aim, 0.2f), FVector::UpVector, 10, 4.5f, 1.0f);

  const int32 EmberCount = Fx.ScaledCount(12);
  Fx.Schedule(Beat.Now + 0.1, [Centre = AtHeight(Beat.Aim, 0.f), Radius, EmberCount](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(Centre, 0.8f * Radius * Cm, Pearl, Champagne, EmberCount, 1.3f, 0.2f * Cm);
  });

  Fx.LightBurst(Beat.Now, AtHeight(Beat.Aim, 1.3f), Pearl, 1.3f * Radius * Cm, 1.38f, 0.6f, 0.02f, 4);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Aim, 0.5f), Pearl, 0.9f * Radius * Cm, 0.72f, 0.9f, 0.05f, 3);
}
}  // namespace

CYBERLANE_REGISTER(Ability, LuxCircle) {
  Registry.Add(TEXT("lux.castCircleAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &CircleAnticipation});
  Registry.Add(TEXT("lux.castCircleRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &CircleRelease});
}
