// Flat procedural rings, arcs and polygons for ground markings.
// docs/unreal/modules/World.md, section 3. Browser source files: none.
#pragma once

#include "CoreMinimal.h"

/** Builds flat ground geometry for markings, objectives and pickups. */
struct FCyberlaneRingMesh {
  struct FGeometry {
    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    TArray<FVector2D> UVs;
  };

  /**
     * Makes a flat ring, arc or filled polygon (Inner = 0).
     * Inner and Outer are radii in map metres. Sides is the number of angular segments.
     * StartAngle and EndAngle are in radians. UV.x runs from 0 to 1 across the angle,
     * and UV.y runs from 0 at the inner radius to 1 at the outer radius.
     */
  static FGeometry Make(float Inner, float Outer, int32 Sides, float StartAngle, float EndAngle);
};
