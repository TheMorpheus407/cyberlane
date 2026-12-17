/**
 * HUSH shape helpers from docs/unreal/modules/fx/hush.md, section HushShapes.cpp
 * (258-309), and docs/unreal/modules/Fx.md (349). Browser reference:
 * packages/client/src/game/hushFx/shapes.ts (9-168).
 * Ground points are in map metres and heights are measured above the road.
 */
#pragma once

#include "HushLayout.h"
#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "Misc/Optional.h"
#include "Templates/Function.h"

class FCyberlaneFxRuntime;
struct FCyberlaneFxMesh;

namespace HushShapes {
/** The height, timing and appearance of a row of five candle flames. */
struct FFlameRowLook {
  /** Height of each flame in metres. */
  float Height;
  /** Height of the flames' feet above the road in metres. */
  float Base;
  /** Lifetime in seconds. */
  float Life;
  /** Share of life over which the row lights. Zero lights all five at birth. */
  float LightOver = 0.f;
  /** Order in which the flames light. */
  CyberlaneHushLayout::ECyberlaneHushFlameOrder LightOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder::InOrder;
  /** Share of life at which the first flame goes out, if given. */
  TOptional<float> OutFrom;
  /** Share of life over which the remaining flames go out. */
  float OutOver = 0.f;
  /** Order in which the flames go out. */
  CyberlaneHushLayout::ECyberlaneHushFlameOrder OutOrder = CyberlaneHushLayout::ECyberlaneHushFlameOrder::InOrder;
  /** Draw each flame in a box. */
  bool bBoxed = false;
  /** Relative intensity of the flames. */
  float Intensity = 1.25f;
};

/** Share of Life (seconds) spent flashing at birth. Strength scales the 0.07 s flash. */
float FlashShare(float Life, float Strength = 1.f);

/** Stone monolith with base, width, height and depth in metres, yaw in radians and life
 * in seconds. Overrides adjusts the configured mesh before emission. */
void Slab(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float Base, float W, float Hgt, float Depth, float Yaw, const FLinearColor& Team,
          const TFunction<void(FCyberlaneFxMesh&)>& Overrides = {});

/** Two panels crossed on one axis. Base, width and height are in metres, yaw in radians
 * and life in seconds. Grow multiplies the final dimensions. Overrides applies to each panel. */
void Standing(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float Base, float W, float Hgt, float Yaw, const FLinearColor& Team,
              float Grow, const TFunction<void(FCyberlaneFxMesh&)>& Overrides = {});

/** Five candle flames at ground points in map metres. Each lights and goes out at its turn. */
void Flames(FCyberlaneFxRuntime& Fx, TConstArrayView<FVector2D> Points, const FLinearColor& Team, const FFlameRowLook& Look);

/** One tagged flame held from frame to frame, lit or in outline. Base and Height are in metres. */
void HeldFlame(FCyberlaneFxRuntime& Fx, int32 Tag, const FVector2D& At, float Base, float Height, bool bLit, const FLinearColor& Team,
               bool bBoxed = false);

/** Square stone chips thrown along the ground direction from height H in metres. Speed is in m/s,
 * Spread scales directional scatter and Count is the number of pieces before budget scaling. */
void Chips(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector2D& Dir, int32 Count, const FLinearColor& Team, float Speed = 4.2f,
           float Spread = 0.9f);

/** Bone-coloured square dust spreading from At. Radius is in metres and Count precedes budget scaling. */
void Dust(FCyberlaneFxRuntime& Fx, const FVector2D& At, float Radius, int32 Count);

/** Square candle embers rising over a disc. Radius and BaseY are in metres, Life in seconds.
 * Count is the number of pieces before budget scaling. */
void Embers(FCyberlaneFxRuntime& Fx, const FVector2D& At, float Radius, int32 Count, const FLinearColor& Team, float Life = 1.2f, float BaseY = 0.3f);

/** A candle-white square and its light at the impact. Height H and Size are in metres. */
void ImpactFlash(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Size);

/** Candle light on the road and nearby figures. H and Radius are in metres, Peak is relative
 * strength, Life and Attack are in seconds, and Priority ranks the light among active lights. */
void CandleLight(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Radius, float Peak, float Life, float Attack = 0.02f,
                 int32 Priority = 3);
}  // namespace HushShapes
