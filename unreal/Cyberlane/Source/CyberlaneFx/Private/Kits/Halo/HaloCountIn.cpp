// HALO cast count-in and release muzzle helpers, from docs/unreal/modules/fx/halo.md,
// section HaloCountIn.cpp. Browser reference: game/haloFx/countInFx.ts:17-40.
#include "HaloCountIn.h"

#include "CyberlaneCoords.h"
#include "HaloDraw.h"
#include "HaloMic.h"

namespace {
constexpr int32 ClosingRingMode = 4;

struct FCountInGesture {
  FName Kind;
  float AfterRelease;
  float RibbonWidth;
};

const FCountInGesture* CountInGesture(FName Kind, bool bUltimate) {
  static const FName Self(TEXT("self"));
  static const FCountInGesture Gestures[] = {
      {TEXT("line"), 0.10f, 0.30f},   {TEXT("cone"), 0.20f, 0.42f}, {TEXT("circle"), 0.06f, 0.30f},
      {TEXT("target"), 0.10f, 0.26f}, {Self, 0.40f, 0.36f},
  };
  const FName GestureKind = bUltimate ? Self : Kind;
  for (const FCountInGesture& Gesture : Gestures) {
    if (Gesture.Kind == GestureKind) {
      return &Gesture;
    }
  }
  return nullptr;  // Move has no count-in gesture of its own.
}
}  // namespace

void HaloCountIn(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Cast, FName Kind, bool bUltimate) {
  const FCountInGesture* Gesture = CountInGesture(Kind, bUltimate);
  if (!Gesture) {
    return;
  }

  const float Windup = Cast.Windup;
  SwingRibbon(Cast.Source, Cast.Now, Windup + Gesture->AfterRelease, Gesture->RibbonWidth);

  static const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));
  const float MuzzleLife = Windup + 0.04f;
  const FVector2D Muzzle = CyberlaneCoords::WorldToMap(Cast.At);
  const double RoadZ = CyberlaneCoords::MapToWorld(Muzzle.X, Muzzle.Y).Z;
  const double CmPerMetre = CyberlaneCoords::MapToWorld(Muzzle.X, Muzzle.Y, 1.0).Z - RoadZ;
  Fx.StarFlare(Cast.At, Silver, 0.75f * CmPerMetre, MuzzleLife, 2.4f);

  const float MuzzleHeight = (Cast.At.Z - RoadZ) / CmPerMetre;
  const FVector2D Origin = CyberlaneCoords::WorldToMap(Cast.Origin);
  const FVector2D AimDir = CyberlaneCoords::WorldToMap(Cast.Dir);
  const float Yaw = HaloDraw::AimOf(AimDir.X, AimDir.Y).Yaw;
  HaloDraw::FRingOpts Standing;
  Standing.Mode = ClosingRingMode;
  Standing.Count = 3;
  Standing.Weight = 1.3f;
  Standing.Hdr = 1.5f;
  HaloDraw::StandingRings(Fx, MuzzleLife, Muzzle, MuzzleHeight, Yaw, 0.85f, Cast.Team, Standing);

  HaloDraw::FRingOpts Ground;
  Ground.Mode = ClosingRingMode;
  Ground.Count = 2;
  Ground.Weight = 1.2f;
  Ground.Hdr = 1.35f;
  Ground.GapAt = Yaw;
  HaloDraw::GroundRings(Fx, Windup + 0.06f, Origin, 1.45f, Cast.Team, Ground);

  Fx.LightBurst(Cast.Now, Cast.At, Cast.Accent, 2.6f * CmPerMetre, 1.5f, Windup + 0.1f, 0.6f * Windup, 3);
}

FCyberlaneFxBeat HaloAtMic(const FCyberlaneFxBeat& Cast, double Now) {
  FCyberlaneFxBeat Result = Cast;
  if (const TOptional<FVector> Head = MicHeadOf(Cast.Source, Now)) {
    Result.At = Head.GetValue();
  }
  return Result;
}
