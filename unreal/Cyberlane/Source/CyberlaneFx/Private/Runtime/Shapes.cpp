// Shared unit-shape builders for pools, from Fx.md §5 and fx/shared.md, “Shapes.{h,cpp}”.
// Browser reference: game/sudoFx/geometries.ts. Pool registrations supply dimensions and
// tessellation, and own their bespoke meshes. Instance scale supplies the world size.

#include "Runtime/Shapes.h"

namespace CyberlaneFxShapes {
// Adjacent cells share indices so the mesh consumer can calculate smooth vertex normals.
// U runs along the surface and V runs across it. Closed shells duplicate their UV seam.
template <typename PositionAt>
void BuildGrid(FCyberlaneFxShape& Shape, int32 Along, int32 Across, bool bReverseWinding, PositionAt GetPosition) {
  Shape.Positions.Reset();
  Shape.UVs.Reset();
  Shape.Triangles.Reset();
  if (Along <= 0 || Across <= 0) {
    return;
  }

  const int64 VertexCount = (int64(Along) + 1) * (int64(Across) + 1);
  const int64 Cells = int64(Along) * Across;
  if (VertexCount > MAX_int32 || Cells > MAX_int32 / 6) {
    return;
  }
  Shape.Positions.Reserve(static_cast<int32>(VertexCount));
  Shape.UVs.Reserve(static_cast<int32>(VertexCount));
  Shape.Triangles.Reserve(static_cast<int32>(Cells * 6));

  const int32 Stride = Across + 1;
  for (int32 I = 0; I <= Along; ++I) {
    const float U = static_cast<float>(I) / Along;
    for (int32 J = 0; J <= Across; ++J) {
      const float V = static_cast<float>(J) / Across;
      const FVector3f Position = GetPosition(U, V);
      Shape.Positions.Add(Position);
      Shape.UVs.Emplace(U, V);
      if (I < Along && J < Across) {
        const int32 A = I * Stride + J;
        const int32 B = A + Stride;
        const int32 C = B + 1;
        const int32 D = A + 1;
        const int32 First = bReverseWinding ? D : B;
        const int32 Last = bReverseWinding ? B : D;
        Shape.Triangles.Append({A, First, C, A, C, Last});
      }
    }
  }
}

// Local side, forward and height correspond to Unreal X, Y and Z.
FVector3f AroundVertical(float Angle, float Radius, float Height) {
  float SinAngle, CosAngle;
  FMath::SinCos(&SinAngle, &CosAngle, Angle);
  return FVector3f(SinAngle * Radius, CosAngle * Radius, Height);
}
}  // namespace CyberlaneFxShapes (the builders' helpers)

namespace CyberlaneFxShapes {
void Crescent(FCyberlaneFxShape& Shape, float Arc, float InnerR, float OuterR, int32 Segs, int32 Rings) {
  BuildGrid(Shape, Segs, Rings, true, [=](float U, float V) {
    const float Angle = (U - 0.5f) * Arc;
    // The fractional power needs an exact zero at the tip.
    const float Arch = U == 1.f ? 0.f : FMath::Sin(UE_PI * U);
    const float Belly = FMath::Pow(Arch, 0.52f) * (0.42f + 0.68f * FMath::Pow(U, 0.72f));
    const float Outer = OuterR * (0.84f + 0.16f * FMath::Sin(0.92f * UE_PI * U));
    const float Inner = Outer - (Outer - InnerR) * FMath::Clamp(Belly, 0.05f, 1.f);
    const float Camber = V == 1.f ? 0.f : FMath::Sin(UE_PI * V) * 0.18f * Belly;
    return AroundVertical(Angle, FMath::Lerp(Inner, Outer, V), (U - 0.35f) * 0.26f + Camber);
  });
}

void Cylinder(FCyberlaneFxShape& Shape, float Top, int32 RadialSegments, int32 HeightSegments) {
  BuildGrid(Shape, RadialSegments, HeightSegments, false, [=](float U, float V) {
    const float Angle = U == 1.f ? 0.f : U * 2.f * UE_PI;
    return AroundVertical(Angle, FMath::Lerp(1.f, Top, V), V);
  });
}

void Plane(FCyberlaneFxShape& Shape, float Width, float Depth) {
  BuildGrid(Shape, 1, 1, false, [=](float U, float V) { return FVector3f((U - 0.5f) * Width, (0.5f - V) * Depth, 0.f); });
}

void Quad(FCyberlaneFxShape& Shape, float MinSide, float MaxSide, float MinHeight, float MaxHeight) {
  BuildGrid(Shape, 1, 1, false,
            [=](float U, float V) { return FVector3f(FMath::Lerp(MinSide, MaxSide, U), 0.f, FMath::Lerp(MinHeight, MaxHeight, V)); });
}

void Strip(FCyberlaneFxShape& Shape, float Width, float Length) {
  BuildGrid(Shape, 1, 1, false, [=](float U, float V) { return FVector3f((V - 0.5f) * Width, U * Length, 0.f); });
}

void Annulus(FCyberlaneFxShape& Shape, float Arc, float InnerR, float OuterR, int32 Segs) {
  BuildGrid(Shape, Segs, 1, true, [=](float U, float V) { return AroundVertical((U - 0.5f) * Arc, FMath::Lerp(InnerR, OuterR, V), 0.f); });
}
}  // namespace CyberlaneFxShapes
