/**
 * OMA drafting helpers from docs/unreal/modules/fx/oma.md, section OmaDraft.cpp (225-249),
 * and docs/unreal/modules/Fx.md (355).
 * Browser reference: packages/client/src/game/omaFx/draft.ts (7-15, 41-117).
 */
#pragma once

#include "CoreMinimal.h"
#include "Misc/Optional.h"

class FCyberlaneFxRuntime;

/** Blueprint line work drawn with OMA's cane. Ground points are world XY in centimetres. */
namespace CyberlaneOma {
/** Sky blue accent of the drafting lines, from sRGB #6fc0ff. */
extern const FLinearColor Sky;
/** Cream of the star flares, sparks and embers, from sRGB #f3e6c8. */
extern const FLinearColor Cream;
/** Brass of the cane ferrule's sparks, from sRGB #ffcf8a. */
extern const FLinearColor Brass;

/** Prep level and light tag base, plus the unit id. */
inline constexpr int32 PrepTagBase = 7000;
/** Glide light tag base, plus the unit id. */
inline constexpr int32 GlideTagBase = 7200;
/** Shot rule and light tag base, plus the projectile id modulo 100. */
inline constexpr int32 ShotTagBase = 7300;
/** Uplink sheet, level and light tag base, plus the unit id. */
inline constexpr int32 UplinkTagBase = 7400;

/** Orientation, shader inputs and refresh tag of a ground sheet. */
struct FCyberlaneOmaSheetOptions {
  /** Yaw of the forward axis in map radians. */
  float Yaw = 0;
  /** Mode-specific shader flag carried by P1. */
  float Flag = 0;
  /** First extra shader input, such as the compass half angle in radians or Uplink progress. */
  float Ex0 = 0;
  /** Third extra shader input, defaulting to the half width in metres when given, else zero. */
  TOptional<float> Ex2;
  /** Sheet intensity multiplier. */
  float Intensity = 1.1f;
  /** Half width in metres, defaulting to the radius. */
  TOptional<float> HalfWidth;
  /** A nonzero tag refreshes the live sheet. */
  int32 Tag = 0;
};

/** Emits one oma:sheets instance at Centre, 0.094 m above the road. Radius is in metres,
 *  Life and Delay are in seconds, and Mode selects the sheet pattern. */
void Sheet(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& Centre, float Radius, float Mode,
           const FCyberlaneOmaSheetOptions& Options = {}, double Delay = 0);

/** Draws one oma:lines span between ground points at least 0.05 m apart.
 *  Height above the road and Width are in metres. Life and Delay are in seconds. */
void Line(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& From, const FVector2D& To, float Height, float Width,
          float Mode, float Intensity = 1.15f, double Delay = 0);

/** Draws one oma:lines span pointing up. BaseHeight above the road, Height and Width
 *  are in metres. Life is in seconds. */
void StandingLine(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& At, float BaseHeight, float Height, float Width,
                  float Mode, float Intensity = 1.2f);

/** Emits one oma:marks sign pitched 0.3 pi radians toward the camera. Height above the road
 *  and Size (half extent) are in metres. Life and Delay are in seconds. */
void Mark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, const FVector2D& At, float Height, float Size, float Mode,
          float Intensity = 1.2f, double Delay = 0);

/** Refreshes the tagged oma:marks sign every frame with a life of 0.09 s and P1 set to 1.
 *  Height above the road and Size (half extent) are in metres. Level drives the spirit level's bubble. */
void HeldMark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, const FVector2D& At, float Height, float Size, float Mode, int32 Tag,
              float Level = 0, float Intensity = 1.1f);
}  // namespace CyberlaneOma
