// HUSH pool registrations and unit geometry, from fx/hush.md "Pools" and Fx.md §5.
// Browser references under game/hushFx: pools.ts, shaderCommon.ts, slabShader.ts,
// groundShader.ts, flameShader.ts and palette.ts. The shaders under Shaders/Hush
// own the metre-based masks, palette, animation and figure attenuation. Panels,
// Leaves and Chips delegate to Slabs there. Instance transforms supply the sizes.
#include "CyberlaneFxPoolRegistry.h"

namespace {
// Positions use Unreal local axes (right, forward, up). The origin of a face is
// its UV (0,0) corner. Separate vertices keep both the UV seam and the hard normal.
void AddHushFace(FCyberlaneFxShape& Shape, FVector3f Origin, FVector3f U, FVector3f V, bool bReverse = false) {
  const int32 Base = Shape.Positions.Num();
  Shape.Positions.Append({Origin, Origin + U, Origin + U + V, Origin + V});
  Shape.UVs.Append({FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1)});
  const int32 First = Base + (bReverse ? 3 : 1);
  const int32 Last = Base + (bReverse ? 1 : 3);
  Shape.Triangles.Append({Base, First, Base + 2, Base, Base + 2, Last});
}

void BuildHushSlab(FCyberlaneFxShape& Shape) {
  Shape = {};
  const FVector3f Right(1, 0, 0), Forward(0, 1, 0), Up(0, 0, 1);
  for (const float Side : {-0.5f, 0.5f}) {
    AddHushFace(Shape, FVector3f(-0.5f, Side, 0), Right, Up, Side < 0);
    AddHushFace(Shape, FVector3f(Side, -0.5f, 0), Forward, Up, Side > 0);
  }
  // On lying faces Slabs.ush negates centred V, so V runs back from the forward edge.
  AddHushFace(Shape, FVector3f(-0.5f, 0.5f, 0), Right, -Forward, true);
  AddHushFace(Shape, FVector3f(-0.5f, 0.5f, 1), Right, -Forward);
}

auto HushUpright(float Left, float Bottom) {
  return [Left, Bottom](FCyberlaneFxShape& Shape) {
    Shape = {};
    AddHushFace(Shape, FVector3f(Left, 0, Bottom), FVector3f(1, 0, 0), FVector3f(0, 0, 1));
  };
}

void BuildHushPlate(FCyberlaneFxShape& Shape) {
  Shape = {};
  // Plates.ush measures forward distance from 0.5 - V. Put V=0 at the far edge.
  AddHushFace(Shape, FVector3f(-0.5f, 0.5f, 0), FVector3f(1, 0, 0), FVector3f(0, -1, 0));
}
}  // namespace

CYBERLANE_REGISTER(FxPool, HushPools) {
  const auto Panel = HushUpright(-0.5f, 0.f);
  Registry.Add(TEXT("hush:slabs"), {44, 8.8f, false, TEXT("Hush/Slabs"), &BuildHushSlab});
  Registry.Add(TEXT("hush:panels"), {44, 8.9f, false, TEXT("Hush/Panels"), Panel});
  Registry.Add(TEXT("hush:leaves"), {8, 8.85f, false, TEXT("Hush/Leaves"), HushUpright(0.f, 0.f)});
  Registry.Add(TEXT("hush:chips"), {140, 9.0f, false, TEXT("Hush/Chips"), HushUpright(-0.5f, -0.5f)});
  Registry.Add(TEXT("hush:plates"), {20, 6.45f, true, TEXT("Hush/Plates"), &BuildHushPlate});
  Registry.Add(TEXT("hush:flames"), {44, 9.02f, false, TEXT("Hush/Flames"), Panel});
}
