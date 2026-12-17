// Ground mesh sections for GroundLayer and FogOfWarLayer.
// Design: docs/unreal/modules/World.md, section 3 (line 117). Browser files: none.
#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

/** Destination component for the ground mesh section. */
class UProceduralMeshComponent;

/** Ground mesh shared by GroundLayer and FogOfWarLayer. */
struct FCyberlaneGroundMesh {
  /**
     * Builds one section at SectionIndex, merging each row run of selected cells into a quad.
     * CellMask contains WidthCells by HeightCells bytes in row-major order, with nonzero cells selected.
     * CellSizeMetres is the side length of a cell and HeightMetres is the elevation above the map floor.
     * UV coordinates are the map position in metres.
     */
  static void BuildSection(UProceduralMeshComponent& Component, int32 SectionIndex, TConstArrayView<uint8> CellMask, int32 WidthCells,
                           int32 HeightCells, double CellSizeMetres, double HeightMetres);
};
