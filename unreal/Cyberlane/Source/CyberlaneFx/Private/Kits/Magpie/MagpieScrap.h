/**
 * MAGPIE's shared scrap effects (docs/unreal/modules/fx/magpie.md, MagpieScrap.cpp).
 * packages/client/src/game/magpieFx/scrap.ts (1-143)
 * packages/client/src/game/magpieFx/castFx.ts (10-24)
 * packages/client/src/game/magpieFx/palette.ts (5-13)
 */
#pragma once

#include "CoreMinimal.h"

class FCyberlaneFxRuntime;

/** At is (ground x, ground y) and H is height. All lengths are in metres, times in seconds,
 *  angles in radians and speeds in metres per second. Direction is (ground x, up, ground y).
 *  MagpieScrap.cpp converts sheet coordinates and lengths through CyberlaneCoords at the runtime boundary. */
namespace CyberlaneMagpie {

extern const FLinearColor Rust;         // Plate accent, #f0692a.
extern const FLinearColor Verdigris;    // Paint chips, #4fb891.
extern const FLinearColor WeldWhite;    // Welding arc, #fff1cf.
extern const FLinearColor SparkYellow;  // Falling sparks, #ffc23a.
extern const FLinearColor Steel;        // Bare metal, #cfd6dc.

/** A saw-toothed swing. Dir is +1 or -1 and Carry is how far the arc turns during Life. */
void Swing(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, const FLinearColor& Team, float Yaw, float Pitch, float Roll, int32 Dir,
           float Radius, float Carry, float Hdr = 1.3f);

/** A gear growing from R0 to R1. A flat gear turns at Spin radians per second. */
void GearFlash(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, float H, const FLinearColor& Team, float R0, float R1, float Yaw = 0.f,
               float Pitch = 0.f, float Spin = 3.f);

/** Road mark with half extents across and along its heading.
 *  Kinds 0-6 are crater, fissure, gouge, gear clock, nut, wreck and warn. */
void Mark(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, const FLinearColor& Team, int32 Kind, float HalfX, float HalfZ, float Yaw = 0.f,
          float E0 = 0.f, float E1 = 0.f, float E2 = 0.f, int32 Tag = 0);

/** A scrap plate driven up out of the road, leaning toward Yaw. */
void Plate(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, const FLinearColor& Team, float Yaw, float Height, float Width, float Lean);

/** Fast-falling welding streaks scattered about Direction at base Speed. */
void WeldSparks(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector& Direction, int32 Count, float Speed, float Spread = 0.7f);

/** Diamond paint chips cycling through team colour, rust and verdigris, with base Speed. */
void Chips(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, const FVector& Direction, int32 Count, float Speed, const FLinearColor& Team,
           float Spread = 0.9f);

/** A weld-white star flare and rust light burst at the same point. */
void WeldGlare(FCyberlaneFxRuntime& Fx, const FVector2D& At, float H, float Size, float Life = 0.12f);

}  // namespace CyberlaneMagpie
