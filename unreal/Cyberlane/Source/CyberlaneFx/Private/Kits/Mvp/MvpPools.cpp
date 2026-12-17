// MVP pool registrations and unit meshes from fx/mvp.md, “Pools”, and Fx.md §5.
// Browser counterparts: mvpFx/mvpKit.ts, geometries.ts, shaders.ts and palette.ts.
// Each Mvp shader supplies its own enamel, silhouette, age fade and figure mask.
// The material builder supplies premultiplied blending, two-sided faces and no depth write.
#include "CyberlaneFxPoolRegistry.h"

namespace {
// Shape coordinates are unitless. Unreal X is side, Y is forward and Z is up.
// Unit mesh winding follows Runtime/Shapes.cpp.
enum class EMvpQuad { Quad2x2, Strip };

void BuildQuad(FCyberlaneFxShape& Shape, EMvpQuad Kind) {
  const bool bStrip = Kind == EMvpQuad::Strip;
  const float HalfWidth = bStrip ? 0.5f : 1.f;
  const float Rear = bStrip ? 0.f : -1.f;
  Shape.Positions = {{-HalfWidth, 1, 0}, {HalfWidth, 1, 0}, {HalfWidth, Rear, 0}, {-HalfWidth, Rear, 0}};
  Shape.UVs.Reset(4);
  for (const FVector3f& Vertex : Shape.Positions) {
    if (bStrip) {
      Shape.UVs.Emplace(Vertex.Y, Vertex.X + 0.5f);
    } else {
      Shape.UVs.Emplace((Vertex.X + 1.f) / 2.f, (1.f - Vertex.Y) / 2.f);
    }
  }
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}

void BuildQuad2x2(FCyberlaneFxShape& Shape) {
  BuildQuad(Shape, EMvpQuad::Quad2x2);
}

void BuildRing(FCyberlaneFxShape& Shape) {
  constexpr int32 Segments = 96;
  constexpr int32 Columns = 97;
  static_assert(Columns == Segments + 1);
  constexpr float InnerRadius = 0.55f;
  constexpr float OuterRadius = 1.f;
  Shape.Positions.Reset(2 * Columns);
  Shape.UVs.Reset(2 * Columns);
  Shape.Triangles.Reset(6 * Segments);
  for (int32 Column = 0; Column < Columns; ++Column) {
    const float U = static_cast<float>(Column) / Segments;
    const float Angle = (U - 0.5f) * (2.f * UE_PI);
    float Side, Forward;
    FMath::SinCos(&Side, &Forward, Angle);
    // Both ends of the UV seam lie exactly on the rear axis.
    if (Column == 0 || Column == Segments) {
      Side = 0.f;
      Forward = -1.f;
    }
    const FVector3f Radial(Side, Forward, 0.f);
    Shape.Positions.Add(Radial * InnerRadius);
    Shape.Positions.Add(Radial * OuterRadius);
    Shape.UVs.Emplace(U, 0.f);
    Shape.UVs.Emplace(U, 1.f);
    if (Column < Segments) {
      const int32 Inner = 2 * Column;
      Shape.Triangles.Append({Inner, Inner + 1, Inner + 3, Inner, Inner + 3, Inner + 2});
    }
  }
}

void BuildStrip(FCyberlaneFxShape& Shape) {
  BuildQuad(Shape, EMvpQuad::Strip);
}

struct FMvpPool {
  const TCHAR* Id;
  const TCHAR* Shader;
  int32 Count;
  float Order;
  void (*Build)(FCyberlaneFxShape&);
};

constexpr FMvpPool Pools[] = {
    {TEXT("mvp:seals"), TEXT("Mvp/Seals"), 14, 6.5f, BuildQuad2x2},
    {TEXT("mvp:rings"), TEXT("Mvp/Rings"), 16, 8.7f, BuildRing},
    {TEXT("mvp:racks"), TEXT("Mvp/Racks"), 40, 8.85f, BuildStrip},
    {TEXT("mvp:gears"), TEXT("Mvp/Gears"), 28, 9.0f, BuildQuad2x2},
};
static_assert(Pools[0].Count + Pools[1].Count + Pools[2].Count + Pools[3].Count == 98);
}  // namespace

CYBERLANE_REGISTER(FxPool, MvpPools) {
  constexpr bool bGroundFade = false;  // Each MVP shader applies its own fade.
  for (const FMvpPool& Pool : Pools) {
    Registry.Add(FName(Pool.Id), {Pool.Count, Pool.Order, bGroundFade, Pool.Shader, Pool.Build});
  }
}
