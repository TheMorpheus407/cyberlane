// Opal's unit meshes and pool registrations, from fx/opal.md, “Pools”, and Fx.md §5.
// Browser references: opalFx/pools.ts, geometries.ts and shaders.ts. The Opal .ush files
// own the pixel formulas, including mode, figure attenuation and glint timing. Blade
// delegates to Plane there, and Seam and Frame delegate to Ribbon.
#include "CyberlaneFxPoolRegistry.h"

namespace {
constexpr float OvalHalfWidth = 0.64f;

// Mesh positions are unit coordinates (side, forward, up). Instance scale supplies cm.
FVector2f Circle(float Turns) {
  const float Angle = Turns == 1.f ? 0.f : Turns * 2.f * UE_PI;
  float Sin, Cos;
  FMath::SinCos(&Sin, &Cos, Angle);
  return {Cos, Sin};
}

void ReserveMesh(FCyberlaneFxShape& Shape, int32 Vertices, int32 Indices) {
  Shape = {};
  Shape.Positions.Reserve(Vertices);
  Shape.UVs.Reserve(Vertices);
  Shape.Triangles.Reserve(Indices);
}

void BuildDisc(FCyberlaneFxShape& Shape, int32 RimPoints, int32 Segments, bool bGround) {
  ReserveMesh(Shape, 1 + RimPoints, 3 * Segments);
  Shape.Positions.Emplace(0.f, 0.f, 0.f);
  Shape.UVs.Emplace(0.5f, 0.5f);
  for (int32 I = 0; I < RimPoints; ++I) {
    const FVector2f Rim = Circle(float(I) / Segments);
    Shape.Positions.Add(bGround ? FVector3f(Rim.X, Rim.Y, 0.f) : FVector3f(OvalHalfWidth * Rim.X, 0.f, Rim.Y));
    Shape.UVs.Emplace(0.5f + 0.5f * Rim.X, 0.5f + 0.5f * Rim.Y);
    if (I > 0) {
      Shape.Triangles.Append({0, bGround ? I + 1 : I, bGround ? I : I + 1});
    }
  }
}

struct FOpalPair {
  FVector3f First;
  FVector3f Second;
};

template <typename PairAt>
void BuildStrip(FCyberlaneFxShape& Shape, int32 PairCount, int32 Segments, PairAt GetPair) {
  ReserveMesh(Shape, 2 * PairCount, 6 * Segments);
  for (int32 I = 0; I < PairCount; ++I) {
    const float U = float(I) / Segments;
    const FOpalPair Pair = GetPair(U, I);
    Shape.Positions.Append({Pair.First, Pair.Second});
    Shape.UVs.Append({FVector2f(U, 0.f), FVector2f(U, 1.f)});
    if (I > 0) {
      const int32 A = 2 * (I - 1);
      Shape.Triangles.Append({A, A + 1, A + 2, A + 1, A + 3, A + 2});
    }
  }
}

void BuildGround(FCyberlaneFxShape& Shape) {
  BuildDisc(Shape, 57, 56, true);
}

void BuildCase(FCyberlaneFxShape& Shape) {
  BuildStrip(Shape, 41, 40, [](float U, int32) -> FOpalPair {
    const FVector2f Rim = Circle(U);
    return {{Rim.X, Rim.Y, 0.f}, {Rim.X, Rim.Y, 1.f}};
  });
}

void BuildMirror(FCyberlaneFxShape& Shape) {
  BuildDisc(Shape, 49, 48, false);
}

void BuildSector(FCyberlaneFxShape& Shape, float HalfAngle, float Inner, int32 Segments) {
  BuildStrip(Shape, Segments + 1, Segments, [HalfAngle, Inner](float U, int32) -> FOpalPair {
    const float Angle = -HalfAngle + U * 2.f * HalfAngle;
    float Sin, Cos;
    FMath::SinCos(&Sin, &Cos, Angle);
    const FVector3f Outer(Sin, Cos, 0.f);
    return {Outer * Inner, Outer};
  });
}

FOpalPair AcrossWidth(float Centre, float Forward, float Up) {
  return {{Centre - 0.5f, Forward, Up}, {Centre + 0.5f, Forward, Up}};
}

void BuildRibbon(FCyberlaneFxShape& Shape) {
  BuildStrip(Shape, 33, 32, [](float U, int32) {
    const float Centre = FMath::Sin(2.f * UE_PI * U) * U * (1.f - U);
    return AcrossWidth(Centre, U, 0.f);
  });
}

void BuildSeam(FCyberlaneFxShape& Shape) {
  static constexpr float Kinks[] = {0.f, 0.9f, -0.6f, 0.7f, -1.0f, 0.4f, -0.3f, 0.f};
  BuildStrip(Shape, UE_ARRAY_COUNT(Kinks), 7, [](float U, int32 I) {
    constexpr float KinkWidth = 2.5f;  // Lateral offset in strip widths.
    return AcrossWidth(KinkWidth * Kinks[I], 0.f, U);
  });
}

void BuildFrame(FCyberlaneFxShape& Shape) {
  BuildStrip(Shape, 73, 72, [](float U, int32) -> FOpalPair {
    // Rotate the unit circle a quarter turn so the UV seam meets at the foot.
    const FVector2f Rim = Circle(U);
    return {{0.52f * Rim.Y, 0.f, -0.88f * Rim.X}, {OvalHalfWidth * Rim.Y, 0.f, -Rim.X}};
  });
}

void BuildSpear(FCyberlaneFxShape& Shape) {
  constexpr int32 Sides = 6;
  constexpr int32 FacetVertices = 36;
  ReserveMesh(Shape, FacetVertices, FacetVertices);
  const auto Corner = [](float Around) {
    const FVector2f Rim = Circle(Around);
    return FVector3f(0.5f * Rim.X, 0.34f, 0.5f * Rim.Y);
  };
  for (int32 I = 0; I < Sides; ++I) {
    const float Facet = float(I) / Sides;
    const FVector3f C0 = Corner(Facet);
    const FVector3f C1 = Corner(float(I + 1) / Sides);
    // Keep every triangle's vertices separate so normals are flat on each crystal face.
    for (const FVector3f& Vertex : {FVector3f(0.f, 0.f, 0.f), C1, C0, C0, C1, FVector3f(0.f, 1.f, 0.f)}) {
      const int32 Index = Shape.Positions.Add(Vertex);
      Shape.UVs.Emplace(Vertex.Y, Facet);
      Shape.Triangles.Add(Index);
    }
  }
}
}  // namespace

CYBERLANE_REGISTER(FxPool, OpalPools) {
  using FBuilder = void (*)(FCyberlaneFxShape&);
  static constexpr struct {
    const TCHAR* Id;
    int32 Count;
    float Order;
    bool bGroundFade;
    const TCHAR* Shader;
    FBuilder Build;
  } Pools[] = {
      {TEXT("opal:ground"), 10, 6.4f, true, TEXT("Opal/Ground"), BuildGround},
      {TEXT("opal:case"), 6, 8.4f, false, TEXT("Opal/Case"), BuildCase},
      {TEXT("opal:mirror"), 8, 8.6f, false, TEXT("Opal/Mirror"), BuildMirror},
      {TEXT("opal:plane"), 8, 8.7f, false, TEXT("Opal/Plane"), [](FCyberlaneFxShape& Shape) { BuildSector(Shape, 1.15f, 0.22f, 40); }},
      {TEXT("opal:blade"), 8, 8.7f, false, TEXT("Opal/Blade"), [](FCyberlaneFxShape& Shape) { BuildSector(Shape, 0.16f, 0.12f, 12); }},
      {TEXT("opal:ribbon"), 16, 8.8f, false, TEXT("Opal/Ribbon"), BuildRibbon},
      {TEXT("opal:seam"), 14, 8.85f, false, TEXT("Opal/Seam"), BuildSeam},
      {TEXT("opal:frame"), 22, 8.9f, false, TEXT("Opal/Frame"), BuildFrame},
      {TEXT("opal:spear"), 14, 8.95f, false, TEXT("Opal/Spear"), BuildSpear},
  };
  static_assert([] {
    int32 Total = 0;
    for (const auto& Pool : Pools) {
      Total += Pool.Count;
    }
    return Total;
  }() == 106);

  for (const auto& Pool : Pools) {
    Registry.Add(Pool.Id, {Pool.Count, Pool.Order, Pool.bGroundFade, Pool.Shader, Pool.Build});
  }
}
