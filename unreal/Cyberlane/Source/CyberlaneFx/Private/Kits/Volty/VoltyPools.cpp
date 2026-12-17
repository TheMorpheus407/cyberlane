// VOLTY's three pools: docs/unreal/modules/fx/volty.md, "Pools" (counts, draw orders, unit shapes, shader files).
// Browser reference: voltyFx/fizz.ts:21-43.
// Sheets and marks are the flat quad from -1 to 1 on its side and its forward; a bolt is the quad half a unit to
// each side that runs from 0 to 1 forward. Both are shapes the run time builds; the shaders read their UVs
// (Shaders/Volty/*.ush say how).
#include "CyberlaneFxPoolRegistry.h"
#include "Runtime/Shapes.h"

namespace VoltyPools {
void SheetShape(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Plane(Shape, 2.f, 2.f);
}
void BoltShape(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Strip(Shape, 1.f, 1.f);
}
}  // namespace VoltyPools

CYBERLANE_REGISTER(FxPool, VoltyPools) {
  Registry.Add(TEXT("volty:sheets"), {14, 6.5f, false, TEXT("Volty/Sheets"), &VoltyPools::SheetShape});
  Registry.Add(TEXT("volty:bolts"), {22, 8.9f, false, TEXT("Volty/Bolts"), &VoltyPools::BoltShape});
  Registry.Add(TEXT("volty:marks"), {26, 9.05f, false, TEXT("Volty/Marks"), &VoltyPools::SheetShape});
}
