// Ground mesh sections for GroundLayer and FogOfWarLayer, from World.md section 3 (line 117).
// Browser files: none.
#include "CyberlaneGroundMesh.h"

#include "CyberlaneCoords.h"
#include "ProceduralMeshComponent.h"

void FCyberlaneGroundMesh::BuildSection(UProceduralMeshComponent& Component, int32 SectionIndex, TConstArrayView<uint8> CellMask, int32 WidthCells,
                                        int32 HeightCells, double CellSizeMetres, double HeightMetres) {
  if (SectionIndex < 0 || WidthCells < 0 || HeightCells < 0 || int64(WidthCells) * HeightCells != CellMask.Num() ||
      !FMath::IsFinite(CellSizeMetres) || CellSizeMetres <= 0.0 || !FMath::IsFinite(HeightMetres)) {
    return;
  }
  if (CellMask.IsEmpty()) {
    Component.ClearMeshSection(SectionIndex);
    return;
  }

  TArray<FVector> Vertices;
  TArray<FVector> Normals;
  TArray<FVector2D> UVs;
  TArray<int32> Triangles;
  const auto AddCorner = [&](double XMetres, double YMetres) {
    const int32 Index = Vertices.Add(CyberlaneCoords::MapToWorld(XMetres, YMetres, HeightMetres));
    UVs.Emplace(XMetres, YMetres);
    Normals.Add(FVector::UpVector);
    return Index;
  };

  for (int32 Row = 0; Row < HeightCells; ++Row) {
    const int32 Offset = Row * WidthCells;
    const double North = Row * CellSizeMetres;
    const double South = (Row + 1) * CellSizeMetres;
    int32 Column = 0;
    while (Column < WidthCells) {
      if (CellMask[Offset + Column] == 0) {
        ++Column;
        continue;
      }
      const double West = Column * CellSizeMetres;
      do {
        ++Column;
      } while (Column < WidthCells && CellMask[Offset + Column] != 0);
      const double East = Column * CellSizeMetres;

      const int32 NW = AddCorner(West, North);
      const int32 NE = AddCorner(East, North);
      const int32 SE = AddCorner(East, South);
      const int32 SW = AddCorner(West, South);
      // Unreal's front face winds clockwise when viewed from above.
      Triangles.Append({NW, SE, NE, NW, SW, SE});
    }
  }

  Component.CreateMeshSection_LinearColor(SectionIndex, Vertices, Triangles, Normals, UVs, {}, {}, false);
}
