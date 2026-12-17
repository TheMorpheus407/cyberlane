// Flat ground rings, arcs and filled polygons from docs/unreal/modules/World.md,
// section 3. This shared geometry has no browser source file.
#include "CyberlaneRingMesh.h"

#include "CyberlaneCoords.h"

FCyberlaneRingMesh::FGeometry FCyberlaneRingMesh::Make(float Inner, float Outer, int32 Sides, float StartAngle, float EndAngle) {
  FGeometry Mesh;
  const bool bFilled = Inner == 0.f;
  // A filled sector has one triangle (three indices), a ring sector two (six indices).
  const int32 IndicesPerSide = bFilled ? 3 : 6;
  if (Sides < 1 || Sides > MAX_int32 / IndicesPerSide || !FMath::IsFinite(Inner) || !FMath::IsFinite(Outer) || Inner < 0.f || Outer <= Inner ||
      !FMath::IsFinite(StartAngle) || !FMath::IsFinite(EndAngle) || StartAngle == EndAngle) {
    return Mesh;
  }

  const int32 VertexCount = 2 * Sides + (bFilled ? 1 : 2);
  Mesh.Vertices.Reserve(VertexCount);
  Mesh.UVs.Reserve(VertexCount);
  Mesh.Triangles.Reserve(IndicesPerSide * Sides);

  const double Sweep = static_cast<double>(EndAngle) - StartAngle;
  // Unreal front faces wind clockwise from above, including on a reversed arc.
  auto AddTriangle = [&](int32 A, int32 B, int32 C) {
    Mesh.Triangles.Add(A);
    Mesh.Triangles.Add(Sweep > 0.0 ? B : C);
    Mesh.Triangles.Add(Sweep > 0.0 ? C : B);
  };

  for (int32 Side = 0; Side <= Sides; ++Side) {
    const double U = static_cast<double>(Side) / Sides;
    const double Angle = StartAngle + U * Sweep;
    // Map north is -Y. Increasing angles run clockwise towards east.
    const double X = FMath::Sin(Angle);
    const double Y = -FMath::Cos(Angle);
    const int32 OuterVertex = Mesh.Vertices.Add(CyberlaneCoords::MapToWorld(Outer * X, Outer * Y));
    Mesh.UVs.Emplace(U, 1.0);

    if (Side > 0) {
      AddTriangle(OuterVertex - 2, OuterVertex - 1, OuterVertex);
    }
    if (bFilled && Side == Sides) {
      break;
    }

    // Angle is undefined at the centre. Give each fan triangle its own
    // centre UV halfway between its rim UVs so interpolation stays local.
    const double InnerU = bFilled ? (Side + 0.5) / Sides : U;
    const int32 InnerVertex = Mesh.Vertices.Add(CyberlaneCoords::MapToWorld(Inner * X, Inner * Y));
    Mesh.UVs.Emplace(InnerU, 0.0);
    if (!bFilled && Side > 0) {
      AddTriangle(OuterVertex, OuterVertex - 1, InnerVertex);
    }
  }
  return Mesh;
}
