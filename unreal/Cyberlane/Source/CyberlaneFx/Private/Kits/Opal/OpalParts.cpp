// Opal's mist and upright oval helpers, from fx/opal.md (Notation and OpalParts.cpp)
// and Fx.md section 9. Browser reference: packages/client/src/game/opalFx/pools.ts, lines 10–34 and 63–109.
#include "OpalParts.h"

#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
const FLinearColor Ice(FColor::FromHex(TEXT("bfe4ff")));
const FLinearColor Blush(FColor::FromHex(TEXT("ffd0e8")));
const FLinearColor Pearl(FColor::FromHex(TEXT("f3eeff")));
const FLinearColor Lilac(FColor::FromHex(TEXT("c7b2ff")));
const FLinearColor MistColours[3] = {Ice, Blush, Pearl};
}  // namespace

namespace CyberlaneOpal {
void Mist(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector2D& Velocity, int32 Count, float Spread, float Life) {
  const int32 DotCount = Fx.ScaledCount(Count);
  ACyberlaneFxSparks& Sparks = Fx.Sparks();
  for (int32 I = 0; I < DotCount; ++I) {
    const float OffsetX = (FMath::FRand() - 0.5f) * Spread;
    const float OffsetUp = (FMath::FRand() - 0.5f) * 0.6f * Spread;
    const float OffsetY = (FMath::FRand() - 0.5f) * Spread;
    const float DriftX = 0.5f + 0.7f * FMath::FRand();
    const float JitterX = (FMath::FRand() - 0.5f) * 0.5f;
    const float Rise = 0.1f + 0.35f * FMath::FRand();
    const float DriftY = 0.5f + 0.7f * FMath::FRand();
    const float JitterY = (FMath::FRand() - 0.5f) * 0.5f;

    FCyberlaneSparkSpec Dot;
    Dot.Kind = ECyberlaneSpark::Ember;
    Dot.Origin = FVector(At, 0.0) + CyberlaneCoords::MapToWorld(OffsetX, OffsetY, H + OffsetUp);
    Dot.Velocity = CyberlaneCoords::MapToWorld(Velocity.X * DriftX + JitterX, Velocity.Y * DriftY + JitterY, Rise);
    Dot.Colour = MistColours[I % UE_ARRAY_COUNT(MistColours)];
    Dot.Size = CyberlaneCoords::MapToWorld(0.08f + 0.06f * FMath::FRand(), 0.0).X;
    Dot.Life = Life * (0.7f + 0.6f * FMath::FRand());
    Dot.Hdr = 1.5f;
    Dot.Gravity = CyberlaneCoords::MapToWorld(0.0, 0.0, -0.25f).Z;
    Dot.Drag = 2.6f;
    Sparks.Emit(Dot);
  }
}

void OvalFrame(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, float Yaw, float From, float To, const FLinearColor& Team,
               const TFunction<void(FCyberlaneFxMesh&)>& Overrides) {
  static const FName FramePool(TEXT("opal:frame"));
  FCyberlaneFxMesh Frame;
  Frame.Pool = FramePool;
  Frame.Life = Life;
  Frame.At = FVector(At, 0.0) + CyberlaneCoords::MapToWorld(0.0, 0.0, H);
  // The pool geometry supplies the 0.64 width ratio. Both in-plane axes grow together (Fx.md section 9).
  Frame.Scale0 = CyberlaneCoords::ThreeToWorld(From, From, From);
  Frame.Scale1 = CyberlaneCoords::ThreeToWorld(To, To, From);
  Frame.Rot = CyberlaneCoords::YawToRotator(Yaw);
  Frame.Team = Team;
  Frame.Accent = Lilac;
  Frame.Mode = 0.3f;
  Frame.Intensity = 1.6f;
  Frame.P1 = 0.f;
  Frame.Extra = FVector4f(0.3f, 0.f, 0.8f, 0.f);
  Frame.Ease = 3.2f;
  if (Overrides) {
    Overrides(Frame);
  }
  Fx.Emit(Frame);
}
}  // namespace CyberlaneOpal
