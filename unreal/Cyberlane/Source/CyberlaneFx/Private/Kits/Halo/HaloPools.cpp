// HALO unit meshes and pool registrations, from fx/halo.md, "Pools", and Fx.md §5.
// Browser references: haloFx/draw.ts, geometries.ts, shaders.ts and stageShaders.ts.
// Positions use Unreal local (right, forward, up). Instance scale sets the size in metres.
// The Halo/*.ush materials own the pixel formulas and figure fades. BarRow delegates to
// Bars and Cable to Arc. Runtime/SharedPools.cpp supplies the noise-sampling corner brackets.
#include "CyberlaneFxPoolRegistry.h"

namespace {
using FShape = FCyberlaneFxShape;

// A surface sampled along U, with one pair of vertices across V at every sample.
template <typename SampleEdges>
void BuildBand(FShape& Shape, int32 Segments, SampleEdges Sample) {
  Shape.Positions.Reset(2 * (Segments + 1));
  Shape.UVs.Reset(2 * (Segments + 1));
  Shape.Triangles.Reset(6 * Segments);
  for (int32 I = 0; I <= Segments; ++I) {
    const float U = float(I) / Segments;
    FVector3f First, Second;
    Sample(U, First, Second);
    const int32 Base = Shape.Positions.Num();
    Shape.Positions.Append({First, Second});
    Shape.UVs.Append({FVector2f(U, 0.f), FVector2f(U, 1.f)});
    if (I > 0) {
      Shape.Triangles.Append({Base - 2, Base, Base + 1, Base - 2, Base + 1, Base - 1});
    }
  }
}

void Strip(FShape& Shape) {
  BuildBand(Shape, 1, [](float Along, FVector3f& Left, FVector3f& Right) {
    Left = FVector3f(-0.5f, Along, 0.f);
    Right = FVector3f(0.5f, Along, 0.f);
  });
}

void Rings(FShape& Shape) {
  BuildBand(Shape, 1, [](float U, FVector3f& Back, FVector3f& Front) {
    const float X = 2.f * U - 1.f;
    Back = FVector3f(X, -1.f, 0.f);
    Front = FVector3f(X, 1.f, 0.f);
  });
}

FVector3f OnCircle(float Angle) {
  float X, Y;
  FMath::SinCos(&X, &Y, Angle);
  return FVector3f(X, Y, 0.f);
}

template <typename BarEnds>
void BuildBars(FShape& Shape, int32 Count, BarEnds Ends) {
  Shape.Positions.Reset(4 * Count);
  Shape.UVs.Reset(4 * Count);
  Shape.Triangles.Reset(6 * Count);
  for (int32 I = 0; I < Count; ++I) {
    FVector3f Left, Right;
    Ends(I, Left, Right);
    const FVector3f Up(0.f, 0.f, 1.f);
    const int32 Base = Shape.Positions.Num();
    Shape.Positions.Append({Left, Right, Right + Up, Left + Up});
    const float U = float(I);
    const float EndU = U + 0.999f;  // Keep floor(U) on this bar at its right edge.
    Shape.UVs.Append({FVector2f(U, 0.f), FVector2f(EndU, 0.f), FVector2f(EndU, 1.f), FVector2f(U, 1.f)});
    Shape.Triangles.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
  }
}

void Bars(FShape& Shape) {
  constexpr int32 Count = 28;
  BuildBars(Shape, Count, [](int32 I, FVector3f& Left, FVector3f& Right) {
    constexpr float Half = UE_PI / Count;
    const float Angle = I * 2.f * Half;
    Left = OnCircle(Angle - Half);
    Right = OnCircle(Angle + Half);
  });
}

void BarRow(FShape& Shape) {
  constexpr int32 Count = 17;
  BuildBars(Shape, Count, [](int32 I, FVector3f& Left, FVector3f& Right) {
    constexpr float Width = 2.f / Count;
    Left = FVector3f(-1.f + I * Width, 0.f, 0.f);
    Right = FVector3f(-1.f + (I + 1) * Width, 0.f, 0.f);
  });
}

void Spot(FShape& Shape) {
  BuildBand(Shape, 28, [](float U, FVector3f& Base, FVector3f& Lamp) {
    Base = OnCircle(U == 1.f ? 0.f : U * 2.f * UE_PI);
    Lamp = Base * 0.12f + FVector3f(0.f, 0.f, 1.f);
  });
}

FVector2f AutographPoint(float T) {
  static const FVector2f Points[] = {{-0.94f, 0.76f},  {-0.74f, 0.52f},  {-0.76f, 0.10f}, {-0.60f, -0.38f}, {-0.24f, -0.76f},
                                     {-0.12f, -0.58f}, {-0.26f, -0.14f}, {-0.52f, 0.30f}, {-0.88f, 0.36f},  {-0.98f, 0.29f},
                                     {-0.48f, 0.10f},  {0.32f, -0.18f},  {1.00f, -0.42f}};
  constexpr int32 Last = UE_ARRAY_COUNT(Points) - 1;
  const float F = FMath::Clamp(T, 0.f, 1.f) * Last;
  const int32 I = FMath::Min(FMath::FloorToInt(F), Last - 1);
  const float S = F - I;
  const FVector2f P0 = Points[FMath::Max(0, I - 1)];
  const FVector2f P1 = Points[I];
  const FVector2f P2 = Points[I + 1];
  const FVector2f P3 = Points[FMath::Min(Last, I + 2)];
  const FVector2f Quadratic = P0 * 2.f - P1 * 5.f + P2 * 4.f - P3;
  const FVector2f Cubic = P1 * 3.f - P0 - P2 * 3.f + P3;
  return (P1 * 2.f + ((Cubic * S + Quadratic) * S + P2 - P0) * S) * 0.5f;
}

void Sign(FShape& Shape) {
  constexpr int32 Segments = 150;
  BuildBand(Shape, Segments, [](float U, FVector3f& Left, FVector3f& Right) {
    constexpr float Step = 1.f / Segments;
    const FVector2f Center = AutographPoint(U);
    const FVector2f Tangent = (AutographPoint(U + Step) - AutographPoint(U - Step)).GetSafeNormal();
    const float Swell = FMath::Max(0.f, FMath::Sin(UE_PI * FMath::Min(1.f, 1.15f * U)));
    const float HalfWidth = 0.5f * 0.07f * (0.45f + 0.55f * FMath::Pow(Swell, 0.6f));
    const FVector2f Offset = FVector2f(-Tangent.Y, Tangent.X) * HalfWidth;
    Left = FVector3f(Center - Offset, 0.f);
    Right = FVector3f(Center + Offset, 0.f);
  });
}

void Arc(FShape& Shape) {
  BuildBand(Shape, 56, [](float U, FVector3f& Inner, FVector3f& Outer) {
    Outer = OnCircle((U - 0.5f) * 0.9f * UE_PI);
    Inner = Outer * 0.8f;
  });
}
}  // namespace

CYBERLANE_REGISTER(FxPool, HaloPools) {
  Registry.Add(TEXT("halo:wave"), {64, 8.9f, false, TEXT("Halo/Wave"), &Strip});
  Registry.Add(TEXT("halo:rings"), {30, 8.6f, false, TEXT("Halo/Rings"), &Rings});
  Registry.Add(TEXT("halo:bars"), {8, 8.8f, false, TEXT("Halo/Bars"), &Bars});
  Registry.Add(TEXT("halo:barRow"), {6, 8.8f, false, TEXT("Halo/BarRow"), &BarRow});
  Registry.Add(TEXT("halo:spot"), {12, 8.4f, false, TEXT("Halo/Spot"), &Spot});
  Registry.Add(TEXT("halo:sign"), {4, 6.5f, false, TEXT("Halo/Sign"), &Sign});
  Registry.Add(TEXT("halo:arc"), {12, 8.85f, false, TEXT("Halo/Arc"), &Arc});
  Registry.Add(TEXT("halo:cable"), {24, 8.87f, false, TEXT("Halo/Cable"), &Strip});
  Registry.Add(TEXT("halo:code"), {4, 6.4f, false, TEXT("Halo/Code"), &Strip});
}
