// LUX pool registrations and unit shapes from fx/lux.md, “Pools”, and Fx.md §5.
// Browser references: luxFxManager.ts, geometries.ts, glyphShader.ts, ribbonShader.ts,
// groundShader.ts and lightShader.ts. Material formulas belong to the corresponding
// Shaders/Lux files. MeshPools applies the budget to the instance intensity.
// SocketTrails.cpp samples the figure and draws with Lux/Ribbons.
// Ghosts resolves the separate lux:afterimage look to M_LuxAfterimage.

#include "CyberlaneFxPoolRegistry.h"

namespace {
// Positions are in instance-local shape units, with side, forward and height on X, Y and Z.
// Every surface has two V edges. U advances along the strip or around the open cone wall.
template <typename PositionAt>
void AppendSurface(FCyberlaneFxShape& Shape, int32 Segments, PositionAt Position) {
  for (int32 I = 0; I <= Segments; ++I) {
    const float U = static_cast<float>(I) / Segments;
    const int32 A = Shape.Positions.Num();
    for (int32 Edge = 0; Edge <= 1; ++Edge) {
      const float V = static_cast<float>(Edge);
      Shape.Positions.Add(Position(U, V));
      Shape.UVs.Emplace(U, V);
    }
    if (I > 0) {
      Shape.Triangles.Append({A - 2, A, A - 1, A - 1, A, A + 1});
    }
  }
}

float SignedEdge(float UV) {
  return UV * 2.f - 1.f;
}

void BuildRoadQuad(FCyberlaneFxShape& Shape) {
  Shape = {};
  AppendSurface(Shape, 1, [](float U, float V) { return FVector3f(SignedEdge(U), SignedEdge(V), 0.f); });
}

void BuildUprightQuad(FCyberlaneFxShape& Shape) {
  Shape = {};
  AppendSurface(Shape, 1, [](float U, float V) { return FVector3f(SignedEdge(U), 0.f, SignedEdge(V)); });
}

float RibbonOffset(float T) {
  const float Arch = FMath::Max(0.f, FMath::Sin(UE_PI * T));
  return 0.2f * FMath::Sin(2.f * UE_PI * T) * FMath::Pow(Arch, 0.6f);
}

void BuildSCurve(FCyberlaneFxShape& Shape) {
  Shape = {};
  AppendSurface(Shape, 48, [](float T, float V) {
    constexpr float TangentStep = 0.001f;
    constexpr float RibbonHalfWidth = 0.034f;
    const float SideDelta = RibbonOffset(T + TangentStep) - RibbonOffset(T - TangentStep);
    const FVector3f Tangent = FVector3f(SideDelta, 2.f * TangentStep, 0.f).GetSafeNormal();
    const FVector3f Across(Tangent.Y * RibbonHalfWidth, -Tangent.X * RibbonHalfWidth, 0.02f);
    const FVector3f Centre(RibbonOffset(T), T, 0.07f * FMath::Sin(UE_PI * T));
    return Centre + SignedEdge(V) * Across;
  });
}

void BuildHazeCone(FCyberlaneFxShape& Shape) {
  Shape = {};
  AppendSurface(Shape, 32, [](float U, float Height) {
    const float Radius = FMath::Lerp(1.f, 0.1f, Height);
    // Close the seam at precisely the first position while retaining both UV endpoints.
    const float Angle = U == 1.f ? 0.f : U * 2.f * UE_PI;
    return FVector3f(Radius * FMath::Sin(Angle), Radius * FMath::Cos(Angle), Height);
  });
}

void BuildLightBlade(FCyberlaneFxShape& Shape) {
  Shape = {};
  AppendSurface(Shape, 1, [](float U, float Height) {
    const float HalfWidth = FMath::Lerp(0.5f, 0.06f, Height);
    return FVector3f(SignedEdge(U) * HalfWidth, 1.f - Height, Height);
  });
}

void BuildCrossedBands(FCyberlaneFxShape& Shape) {
  Shape = {};
  for (const FVector3f& Across : {FVector3f(1.f, 0.f, 0.f), FVector3f(0.f, 0.f, 1.f)}) {
    AppendSurface(Shape, 1, [&Across](float U, float V) { return FVector3f(0.f, U, 0.f) + SignedEdge(V) * Across; });
  }
}
}  // namespace

CYBERLANE_REGISTER(FxPool, LuxPools) {
  Registry.Add(TEXT("lux:ground"), {10, 6.45f, true, TEXT("Lux/Ground"), &BuildRoadQuad});
  Registry.Add(TEXT("lux:flatGlyphs"), {18, 6.5f, false, TEXT("Lux/FlatGlyphs"), &BuildRoadQuad});
  Registry.Add(TEXT("lux:cones"), {10, 8.4f, false, TEXT("Lux/Cones"), &BuildHazeCone});
  Registry.Add(TEXT("lux:blades"), {10, 8.45f, false, TEXT("Lux/Blades"), &BuildLightBlade});
  Registry.Add(TEXT("lux:ribbons"), {10, 8.75f, false, TEXT("Lux/Ribbons"), &BuildSCurve});
  Registry.Add(TEXT("lux:beams"), {8, 8.95f, false, TEXT("Lux/Beams"), &BuildCrossedBands});
  Registry.Add(TEXT("lux:glyphs"), {30, 9.0f, false, TEXT("Lux/Glyphs"), &BuildUprightQuad});
}
